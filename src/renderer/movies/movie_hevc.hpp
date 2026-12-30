#pragma once

#include "movie_d3d.hpp"
#include <d3d9.h>
#include <dxva2api.h>
#include <cmath>
#include <string>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext_dxva2.h>
}

namespace movie_hevc {

using movie_pass::Com;
using movie_pass::Require;

class DecoderApi {
public:
#define MOVIE_FFMPEG_SYMBOLS(X) \
    X(utility, avutil_version) \
    X(utility, av_hwdevice_ctx_alloc) \
    X(utility, av_hwdevice_ctx_init) \
    X(utility, av_buffer_unref) \
    X(utility, av_frame_alloc) \
    X(utility, av_frame_free) \
    X(utility, av_frame_unref) \
    X(utility, av_frame_move_ref) \
    X(utility, av_dict_set) \
    X(utility, av_dict_free) \
    X(codec, avcodec_version) \
    X(codec, avcodec_find_decoder) \
    X(codec, avcodec_get_hw_config) \
    X(codec, avcodec_alloc_context3) \
    X(codec, avcodec_parameters_to_context) \
    X(codec, avcodec_open2) \
    X(codec, avcodec_receive_frame) \
    X(codec, avcodec_send_packet) \
    X(codec, avcodec_free_context) \
    X(codec, av_packet_alloc) \
    X(codec, av_packet_free) \
    X(codec, av_packet_unref) \
    X(format, avformat_version) \
    X(format, avformat_alloc_context) \
    X(format, av_find_input_format) \
    X(format, avformat_open_input) \
    X(format, avformat_close_input) \
    X(format, av_read_frame)

    explicit DecoderApi(const std::wstring& directory) {
        try {
            utility = Load(directory, L"avutil-60.dll");
            codec = Load(directory, L"avcodec-62.dll");
            format = Load(directory, L"avformat-62.dll");
#define MOVIE_LOAD(library, name) Bind(library, name, #name);
            MOVIE_FFMPEG_SYMBOLS(MOVIE_LOAD)
#undef MOVIE_LOAD
            if (avutil_version() != LIBAVUTIL_VERSION_INT ||
                avcodec_version() != LIBAVCODEC_VERSION_INT ||
                avformat_version() != LIBAVFORMAT_VERSION_INT) {
                throw std::runtime_error("Movie decoder libraries and headers differ");
            }
        } catch (...) {
            Unload();
            throw;
        }
    }

    ~DecoderApi() { Unload(); }
    DecoderApi(const DecoderApi&) = delete;
    DecoderApi& operator=(const DecoderApi&) = delete;

#define MOVIE_DECLARE(library, name) decltype(&::name) name{};
    MOVIE_FFMPEG_SYMBOLS(MOVIE_DECLARE)
#undef MOVIE_DECLARE
#undef MOVIE_FFMPEG_SYMBOLS

private:
    static HMODULE Load(const std::wstring& directory, const wchar_t* name) {
        const auto path = directory + L"\\" + name;
        const auto module = LoadLibraryExW(path.c_str(), nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) throw std::runtime_error("Missing x86 FFmpeg movie libraries");
        return module;
    }

    template<typename F>
    static void Bind(HMODULE library, F& function, const char* name) {
        function = reinterpret_cast<F>(GetProcAddress(library, name));
        if (!function) throw std::runtime_error(name);
    }

    void Unload() {
        if (format) FreeLibrary(format);
        if (codec) FreeLibrary(codec);
        if (utility) FreeLibrary(utility);
    }

    HMODULE utility = nullptr;
    HMODULE codec = nullptr;
    HMODULE format = nullptr;
};

inline std::string Utf8Path(const std::wstring& path) {
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path.c_str(),
                                        -1, nullptr, 0, nullptr, nullptr);
    if (size < 2) throw std::runtime_error("Invalid movie path");
    std::string result(static_cast<std::size_t>(size), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path.c_str(),
                             -1, result.data(), size, nullptr, nullptr))
        throw std::runtime_error("Could not encode movie path");
    result.pop_back();
    return result;
}

inline void CheckCodec(int result, const char* operation) {
    if (result >= 0) return;
    char message[192]{};
    std::snprintf(message, sizeof(message), "%s (%d)", operation, result);
    throw std::runtime_error(message);
}

class Movie {
public:
    explicit Movie(DecoderApi& api) : api(api) {}
    ~Movie() {
        api.av_frame_free(&frame);
        api.av_frame_free(&selected);
        api.av_packet_free(&packet);
        api.avcodec_free_context(&decoder);
        api.avformat_close_input(&input);
        if (dxva) FreeLibrary(dxva);
    }

    Movie(const Movie&) = delete;
    Movie& operator=(const Movie&) = delete;

    void Open(const std::wstring& path, IDirect3DDevice9* device, double expectedDuration) {
        const auto filename = Utf8Path(path);
        input = api.avformat_alloc_context();
        if (!input) throw std::bad_alloc();
        input->max_streams = 8;
        input->max_index_size = 8 * 1024 * 1024;
        AVDictionary* options = nullptr;
        const int option = api.av_dict_set(&options, "protocol_whitelist", "file", 0);
        int open = option;
        if (open >= 0) {
            open = api.avformat_open_input(&input, filename.c_str(),
                                          api.av_find_input_format("mov"), &options);
        }
        api.av_dict_free(&options);
        CheckCodec(open, "Open MP4");
        FindVideo(expectedDuration);
        const auto* codec = api.avcodec_find_decoder(AV_CODEC_ID_HEVC);
        if (!codec) throw std::runtime_error("HEVC decoder unavailable");
        decoder = api.avcodec_alloc_context3(codec);
        frame = api.av_frame_alloc();
        selected = api.av_frame_alloc();
        packet = api.av_packet_alloc();
        if (!decoder || !frame || !selected || !packet) throw std::bad_alloc();
        CheckCodec(api.avcodec_parameters_to_context(decoder, video->codecpar), "Read HEVC stream");
        bool supported = false;
        for (int i = 0; const auto* configuration = api.avcodec_get_hw_config(codec, i); ++i) {
            if (configuration->pix_fmt == AV_PIX_FMT_DXVA2_VLD &&
                (configuration->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)) {
                supported = true;
                break;
            }
        }
        if (!supported) throw std::runtime_error("FFmpeg has no HEVC DXVA2 path");
        decoder->get_format = &HardwareOnly;
        decoder->thread_count = 1;
        decoder->pkt_timebase = video->time_base;
        ConnectDevice(device);
        CheckCodec(api.avcodec_open2(decoder, codec, nullptr), "Initialize HEVC");
        Require(device->CreateTexture(video->codecpar->width, video->codecpar->height, 1,
                D3DUSAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, texture.Put(), nullptr),
                "Create HEVC frame texture");
        Require(texture->GetSurfaceLevel(0, surface.Put()), "Get HEVC frame surface");
        width = static_cast<unsigned>(video->codecpar->width);
        height = static_cast<unsigned>(video->codecpar->height);
    }

    void Advance(IDirect3DDevice9* device, double position) {
        // Cap per-draw catch-up to keep the legacy render thread responsive.
        // The texture retains the last due frame from this batch.
        bool due = false;
        for (unsigned i = 0; i < 8; ++i) {
            if (!pending) {
                if (!ReadFrame()) break;
                const auto pts = frame->best_effort_timestamp;
                if (pts == AV_NOPTS_VALUE) throw std::runtime_error("Missing HEVC frame timestamp");
                timestamp = (pts - firstPts) * av_q2d(video->time_base);
                if (timestamp < 0 || timestamp < previousPts)
                    throw std::runtime_error("Unordered HEVC frame timestamps");
                previousPts = timestamp;
                pending = true;
            }
            if (timestamp > position + 0.001) break;
            auto* image = reinterpret_cast<IDirect3DSurface9*>(frame->data[3]);
            if (!image || frame->format != AV_PIX_FMT_DXVA2_VLD ||
                frame->width != static_cast<int>(width) || frame->height != static_cast<int>(height))
                throw std::runtime_error("Unexpected DXVA2 frame type or size");
            api.av_frame_unref(selected);
            api.av_frame_move_ref(selected, frame);
            pending = false;
            due = true;
            ++decodedFrames;
        }
        if (due) {
            const RECT picture{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
            auto* image = reinterpret_cast<IDirect3DSurface9*>(selected->data[3]);
            Require(device->StretchRect(image, &picture, surface.Get(), &picture, D3DTEXF_NONE),
                    "Convert DXVA2 frame for D3D9");
            api.av_frame_unref(selected);
            ++presentedFrames;
        }
    }

    IDirect3DTexture9* Texture() const { return presentedFrames ? texture.Get() : nullptr; }
    unsigned Width() const { return width; }
    unsigned Height() const { return height; }
    unsigned DecodedFrames() const { return decodedFrames; }
    unsigned PresentedFrames() const { return presentedFrames; }

private:
    static AVPixelFormat HardwareOnly(AVCodecContext*, const AVPixelFormat* formats) {
        for (auto* format = formats; *format != AV_PIX_FMT_NONE; ++format) {
            if (*format == AV_PIX_FMT_DXVA2_VLD) return *format;
        }
        return AV_PIX_FMT_NONE;
    }

    void FindVideo(double expectedDuration) {
        for (unsigned i = 0; i < input->nb_streams; ++i) {
            auto* stream = input->streams[i];
            if (stream->codecpar->codec_type != AVMEDIA_TYPE_VIDEO) continue;
            if (video || stream->codecpar->codec_id != AV_CODEC_ID_HEVC ||
                (stream->disposition & AV_DISPOSITION_ATTACHED_PIC))
                throw std::runtime_error("Expected one HEVC video track");
            video = stream;
            videoIndex = static_cast<int>(i);
        }
        if (!video) throw std::runtime_error("No video stream");
        const auto* format = video->codecpar;
        const double fps = av_q2d(video->avg_frame_rate);
        const double duration = video->duration * av_q2d(video->time_base);
        if (format->width <= 0 || format->height <= 0 || format->width > 3840 ||
            format->height > 2160 || (format->width % 2) || (format->height % 2) ||
            video->time_base.num <= 0 || video->time_base.den <= 0 ||
            !(fps >= 24 && fps <= 120.01) || !(duration > 0 && duration <= 3600))
            throw std::runtime_error("Invalid cinema dimensions, duration or frame rate");
        if (expectedDuration > 0 && std::fabs(duration - expectedDuration) > 0.15)
            throw std::runtime_error("HEVC duration differs from localized movie");
        firstPts = video->start_time == AV_NOPTS_VALUE ? 0 : video->start_time;
    }

    void ConnectDevice(IDirect3DDevice9* device) {
        dxva = LoadLibraryExW(L"dxva2.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dxva) throw std::runtime_error("DXVA2 unavailable");
        using Create = HRESULT (WINAPI*)(UINT*, IDirect3DDeviceManager9**);
        const auto create = reinterpret_cast<Create>(GetProcAddress(dxva, "DXVA2CreateDirect3DDeviceManager9"));
        if (!create) throw std::runtime_error("DXVA2 device manager unavailable");
        UINT token{};
        Com<IDirect3DDeviceManager9> manager;
        Require(create(&token, manager.Put()), "Create movie device manager");
        Require(manager->ResetDevice(device, token), "Connect game D3D9 device to DXVA2");
        auto* ref = api.av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_DXVA2);
        if (!ref) throw std::bad_alloc();
        auto* context = reinterpret_cast<AVHWDeviceContext*>(ref->data);
        auto* hardware = static_cast<AVDXVA2DeviceContext*>(context->hwctx);
        hardware->devmgr = manager.Get();
        hardware->devmgr->AddRef();
        decoder->hw_device_ctx = ref;
        CheckCodec(api.av_hwdevice_ctx_init(ref), "Initialize DXVA2 device");
    }

    bool ReadFrame() {
        if (ended) return false;
        for (unsigned packets = 0; packets < 64; ++packets) {
            const int receive = api.avcodec_receive_frame(decoder, frame);
            if (!receive) return true;
            if (receive == AVERROR_EOF) {
                ended = true;
                return false;
            }
            if (receive != AVERROR(EAGAIN) || draining) CheckCodec(receive, "Decode HEVC frame");
            const int read = api.av_read_frame(input, packet);
            if (read == AVERROR_EOF) {
                CheckCodec(api.avcodec_send_packet(decoder, nullptr), "Drain HEVC decoder");
                draining = true;
                continue;
            }
            CheckCodec(read, "Read HEVC packet");
            const int sent = packet->stream_index == videoIndex ?
                api.avcodec_send_packet(decoder, packet) : 0;
            api.av_packet_unref(packet);
            CheckCodec(sent, "Submit HEVC packet");
        }
        throw std::runtime_error("HEVC stream failed to produce a frame");
    }

    DecoderApi& api;
    HMODULE dxva = nullptr;
    AVFormatContext* input = nullptr;
    AVCodecContext* decoder = nullptr;
    AVFrame* frame = nullptr;
    AVFrame* selected = nullptr;
    AVPacket* packet = nullptr;
    AVStream* video = nullptr;
    int videoIndex = -1;
    std::int64_t firstPts = 0;
    double timestamp = 0, previousPts = -1;
    bool pending = false, draining = false, ended = false;
    Com<IDirect3DTexture9> texture;
    Com<IDirect3DSurface9> surface;
    unsigned width = 0, height = 0, decodedFrames = 0, presentedFrames = 0;
};

} // namespace movie_hevc


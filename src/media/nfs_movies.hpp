#pragma once
#include "../renderer/scene/scene_movie_d3d12.hpp"
#include "../renderer/movies/movie_reconstruction_d3d9.hpp"
#ifdef UNLIMITED_HEVC
#include "../renderer/movies/movie_hevc.hpp"
#include <chrono>
#endif

namespace {

constexpr std::uintptr_t movieTextureRva = 0x583e58;
constexpr std::uintptr_t movieTextureInfoRva = 0x51cb28;
constexpr std::uintptr_t movieFrameStorageRva = 0x582d18;
constexpr std::uintptr_t movieDrawOriginal = 0x191460;
constexpr std::uintptr_t movieUploadOriginal = 0x2caec0;
constexpr std::uintptr_t movieStreamOpenOriginal = 0x0b2ed0;
constexpr std::uintptr_t movieFileExistsOriginal = 0x25f7a0;
scene_movie::GameMovie& nativeMoviePass = *new scene_movie::GameMovie;
bool nativeMovieInstalled = false;
thread_local const void* nativeFullscreenMovieObject = nullptr;
thread_local bool drawingFullscreenMovie = false;

#ifdef UNLIMITED_HEVC
struct HevcRequest {
    std::wstring path;
    double legacyDuration = 0;
};

std::mutex movieRequestMutex;
HevcRequest nextHevcMovie;
bool nextHevcPending = false;
unsigned hevcDraws = 0;
bool worldMovieMaterial = false;
unsigned hevcNativeDraws = 0;
UINT64 hevcEpoch = 0, hevcCopiesAtStart = 0;
double hevcOpenMs = 0.0;
thread_local float movieUvScaleU = 1.0f, movieUvScaleV = 1.0f;
std::unique_ptr<movie_hevc::DecoderApi> hevcApi;
std::unique_ptr<movie_hevc::Movie> hevcMovie;
using MovieClock = std::chrono::steady_clock;
MovieClock::time_point hevcStart, hevcLastDraw;
HevcRequest currentHevcMovie;

std::wstring HevcDirectory() {
    if (pureConsoleResources) return {};
    wchar_t path[MAX_PATH]{};
    const DWORD size = GetModuleFileNameW(engine, path, MAX_PATH);
    auto* slash = size && size < MAX_PATH ? std::wcsrchr(path, L'\\') : nullptr;
    if (!slash) return {};
    slash[1] = 0;
    return std::wstring(path) + L"MOVIES_HEVC\\";
}

void PrepareGameHevc() {
    if (hevcApi || !nativeMovieInstalled) return;
    const auto directory = HevcDirectory();
    if (directory.empty()) return;
    WIN32_FIND_DATAW candidate{};
    const auto files = FindFirstFileW((directory + L"*.mp4").c_str(), &candidate);
    if (files == INVALID_HANDLE_VALUE) return;
    FindClose(files);
    try {
        const auto start = MovieClock::now();
        hevcApi = std::make_unique<movie_hevc::DecoderApi>(directory + L"codec");
        if (LogFile log; log.file) std::fprintf(log.file,
            "Movie: HEVC codecs initialized before playback (%.1f ms)\n",
            std::chrono::duration<double, std::milli>(MovieClock::now() - start).count());
    } catch (const std::exception& error) {
        if (LogFile log; log.file) std::fprintf(log.file, "Movie: HEVC initialization unavailable: %s\n", error.what());
    }
}

void CloseGameHevc() {
    if (hevcMovie) {
        if (LogFile log; log.file) std::fprintf(log.file,
            "Movie: HEVC released (%u decoded, %u updated, %u drawn, %u GPU draws, %llu GPU copies, opened in %.1f ms)\n",
            hevcMovie->DecodedFrames(), hevcMovie->PresentedFrames(), hevcDraws, hevcNativeDraws,
            nativeMoviePass.GpuCopyCount()>=hevcCopiesAtStart?nativeMoviePass.GpuCopyCount()-hevcCopiesAtStart:0,
            hevcOpenMs);
    }
    hevcMovie.reset();
    currentHevcMovie = {};
}

void ResetGameHevc() {
    {
        std::lock_guard<std::mutex> lock(movieRequestMutex);
        nextHevcMovie = {};
        nextHevcPending = false;
    }
    CloseGameHevc();
}

void ExpireGameHevc() {
    if (hevcMovie && MovieClock::now() - hevcLastDraw > std::chrono::seconds(2))
        CloseGameHevc();
}

void StartGameHevcClock() {
    HevcRequest request;
    {
        std::lock_guard<std::mutex> lock(movieRequestMutex);
        if (!nextHevcPending) return;
        nextHevcPending = false;
        std::swap(request, nextHevcMovie);
    }
    CloseGameHevc();
    currentHevcMovie = std::move(request);
    hevcDraws = 0;
    hevcNativeDraws = 0;
    ++hevcEpoch;
    hevcCopiesAtStart = nativeMoviePass.GpuCopyCount();
    hevcOpenMs = 0.0;
    hevcStart = MovieClock::now();
}

void StepGameHevc(IDirect3DDevice9* device) {
    if (!device || currentHevcMovie.path.empty()) return;
    const auto now = MovieClock::now();
    try {
        if (!hevcMovie) {
            if (!hevcApi) hevcApi = std::make_unique<movie_hevc::DecoderApi>(HevcDirectory() + L"codec");
            auto movie = std::make_unique<movie_hevc::Movie>(*hevcApi);
            movie->Open(currentHevcMovie.path, device, currentHevcMovie.legacyDuration);
            movie->Advance(device, 0);
            if (!movie->Texture()) throw std::runtime_error("First HEVC frame unavailable");
            if (LogFile log; log.file) std::fprintf(log.file,
                "Movie: HEVC DXVA2 %ux%u opened (%ls)\n",
                movie->Width(), movie->Height(), currentHevcMovie.path.c_str());
            hevcMovie = std::move(movie);
            hevcOpenMs = std::chrono::duration<double, std::milli>(MovieClock::now() - now).count();
        } else {
            hevcMovie->Advance(device, std::chrono::duration<double>(now - hevcStart).count());
        }
        hevcLastDraw = now;
    } catch (const std::exception& error) {
        if (LogFile log; log.file) std::fprintf(log.file, "Movie: HEVC fallback: %s\n", error.what());
        CloseGameHevc();
    }
}

bool DrawGameHevc(IDirect3DDevice9* device, IDirect3DTexture9* legacy, D3DPRIMITIVETYPE type,
                  UINT count, const void* vertices, UINT stride, float uScale, float vScale,
                  HRESULT& result, unsigned& drawnApi) {
    if (!hevcMovie || !hevcMovie->Texture() || !legacy || !vertices ||
        type != D3DPT_TRIANGLEFAN || count != 2 || stride != sizeof(scene_movie::Vertex)) return false;
    movie_pass::Com<IDirect3DBaseTexture9> previous;
    if (FAILED(device->GetTexture(0, previous.Put())) || previous.Get() != legacy) return false;

    std::array<scene_movie::Vertex, 4> quad{};
    std::memcpy(quad.data(), vertices, sizeof(quad));
    for (auto& vertex : quad) {
        vertex.uv[0] *= uScale;
        // The retail quad samples bottom-up VP6 rows. DXVA2 supplies top-down rows.
        vertex.uv[1] = 1.0f - vertex.uv[1] * vScale;
    }
    if (nativePassesActive) {
        const auto version = (hevcEpoch << 32) | hevcMovie->PresentedFrames();
        if (nativeMoviePass.DrawGpuTexture(device,legacy,hevcMovie->Texture(),quad.data(),version)) {
            drawnApi = nativePassesAtStartup;
            result = D3D_OK;
            ++hevcDraws;
            if (++hevcNativeDraws == 1)
                if (LogFile log; log.file) std::fprintf(log.file,"Movie: HEVC frame drawn from GPU texture film_api=%u\n",drawnApi);
            return true;
        }
        static bool logged = false;
        if (!logged) {
            logged = true;
            if (LogFile log; log.file) std::fprintf(log.file,"Movie: HEVC film_api=%u deferred (HRESULT=%08lx, %s)\n",
                nativePassesAtStartup,static_cast<unsigned long>(nativeMoviePass.LastError()),nativeMoviePass.LastErrorText());
        }
    }
    result = device->SetTexture(0, hevcMovie->Texture());
    if (SUCCEEDED(result)) {
        result = device->DrawPrimitiveUP(type, count, quad.data(), stride);
        const auto restore = device->SetTexture(0, previous.Get());
        if (FAILED(restore)) {
            result = restore;
            return true;
        }
    }
    if (FAILED(result)) {
        if (LogFile log; log.file) std::fprintf(log.file,
            "Movie: HEVC drawing fallback (HRESULT=%08lx)\n", static_cast<unsigned long>(result));
        CloseGameHevc();
        return false;
    }
    if (++hevcDraws == 1) {
        if (LogFile log; log.file) std::fputs("Movie: HEVC frame drawn by the game\n", log.file);
    }
    return true;
}
#else
void PrepareGameHevc() {}
void ResetGameHevc() {}
void ExpireGameHevc() {}
#endif

void __fastcall RenderMovieObjects(void* object, void*) {
    const bool previous = drawingFullscreenMovie;
    drawingFullscreenMovie = object && object == nativeFullscreenMovieObject;
    const auto submit = GameFunction<void (__thiscall*)(void*)>(0x182c70);
#ifdef UNLIMITED_HEVC
    if (drawingFullscreenMovie && worldMovieMaterial && hevcMovie && hevcMovie->Texture()) {
        // World360 submits its own FE primitives. Its movie material reads the
        // engine texture here, after the quad has been built and before subtitles.
        auto& texture = GameValue<IDirect3DTexture9*>(movieTextureRva);
        auto* original = std::exchange(texture, hevcMovie->Texture());
        drawingFullscreenMovie = false; // The submitted quad already has HEVC UVs.
        submit(object);
        texture = original;
        if (++hevcDraws == 1)
            if (LogFile log; log.file) std::fputs("Movie: HEVC frame submitted by World360 movie material\n", log.file);
    } else
#endif
    {
        submit(object);
    }
    drawingFullscreenMovie = previous;
    nativeFullscreenMovieObject = nullptr;
}

HRESULT WINAPI DrawMovieFan(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, UINT count,
                            const void* vertices, UINT stride) {
    if (drawingFullscreenMovie) {
        auto* texture = GameValue<IDirect3DTexture9*>(movieTextureRva);
#ifdef UNLIMITED_HEVC
        HRESULT hevcResult{};
        unsigned hevcApiUsed=9;
        if (DrawGameHevc(device, texture, type, count, vertices, stride,
                         movieUvScaleU, movieUvScaleV, hevcResult, hevcApiUsed)) {
            lastMovieApi.store(hevcApiUsed);
            return hevcResult;
        }
#endif
        if (nativePassesActive && nativeMoviePass.Draw(device, texture, type, count, vertices, stride)) {
            lastMovieApi.store(nativePassesAtStartup);
            return D3D_OK;
        }
        lastMovieApi.store(9);
        static HRESULT reportedError{};
        static char reportedReason[192]{};
        const char* reason = nativeMoviePass.LastErrorText();
        const HRESULT error = nativeMoviePass.LastError();
        if (nativePassesActive && (error != reportedError || std::strcmp(reportedReason, reason) != 0)) {
            reportedError = error;
            std::snprintf(reportedReason, sizeof(reportedReason), "%s", reason);
            if (LogFile log; log.file)
                std::fprintf(log.file, "Movie: native API %u deferred (HRESULT=%08lx, %s); using D3D9 for this draw\n",
                             nativePassesAtStartup, static_cast<unsigned long>(error), reason);
        }
        HRESULT result{};
        if (movie_reconstruction::Draw(device, texture, type, count, vertices, stride, result)) return result;
    }
    return device->DrawPrimitiveUP(type, count, vertices, stride);
}

bool InstallNativeMoviePass() {
    constexpr std::uintptr_t submit = 0x19a04d, fan = 0x2d18ce;
    constexpr std::uint8_t originalFan[]{0xff, 0x92, 0x4c, 0x01, 0x00, 0x00};
    if (!MatchGameBytes(fan, originalFan, sizeof(originalFan))) return false;
    std::array<std::uint8_t, 5> oldSubmit{};
    std::memcpy(oldSubmit.data(), &GameValue<std::uint8_t>(submit), oldSubmit.size());
    if (!RedirectCall(submit, 0x182c70, reinterpret_cast<std::uintptr_t>(&RenderMovieObjects))) return false;
    if (!InstallInlineCall(fan, originalFan, reinterpret_cast<void(*)()>(&DrawMovieFan))) {
        WriteGameBytes(submit, oldSubmit.data(), oldSubmit.size());
        return false;
    }
    return true;
}

struct MovieFrameSize {
    std::uint16_t width;
    std::uint16_t height;
};

MovieFrameSize ReadMovieFrameSize(const void* textureInfo) {
    MovieFrameSize size{};
    std::memcpy(&size, static_cast<const std::uint8_t*>(textureInfo) + 0x44, sizeof(size));
    return size;
}

struct MovieQuadFit {
    float halfWidth;
    float halfHeight;
};

MovieQuadFit FitMovieQuad(float objectWidth, float objectHeight, float pictureAspect,
                          float boxWidth, float boxHeight) {
    const float width = std::min(boxWidth, boxHeight * pictureAspect);
    return {0.5f * width / objectWidth, 0.5f * width / (objectHeight * pictureAspect)};
}

void __fastcall DrawMovieQuad(const std::uint8_t* object, void*, float x0, float y0,
                               float x1, float y1, float z, float u0, float v0, float u1,
                               float v1, const void* colors, DWORD material, void* package) {
    nativeFullscreenMovieObject = nullptr;
    const auto size = ReadMovieFrameSize(&GameValue<std::uint8_t>(movieTextureInfoRva));
    auto* texture = GameValue<IDirect3DTexture9*>(movieTextureRva);
    D3DSURFACE_DESC allocation{};
    float transform[6];
    std::memcpy(transform, object + 0x30, sizeof(transform));
    const float objectWidth = std::fabs(transform[0]);
    const float objectHeight = std::fabs(transform[5]);
    if (texture && size.width && size.height && objectWidth >= 1.0f && objectHeight >= 1.0f &&
        SUCCEEDED(texture->GetLevelDesc(0, &allocation)) && allocation.Width >= size.width &&
        allocation.Height >= size.height) {
        const bool fullScreen = objectWidth >= 600.0f && objectHeight >= 450.0f;
        const float boxWidth = fullScreen ? 640.0f / activeLayout.hudX : objectWidth;
        const float boxHeight = fullScreen ? 480.0f / activeLayout.hudY : objectHeight;
        // Stock VP6 is anamorphic. Retain the complete authored frame, including
        // any embedded letterbox. Square-pixel HD and FHD replacements use their own ratio.
        const bool stockFrame = size.width == 1024 && size.height == 512;
        float pictureAspect = stockFrame ? (fullScreen ? referenceAspect : objectWidth / objectHeight)
                                                : static_cast<float>(size.width) / size.height;
#ifdef UNLIMITED_HEVC
        if (fullScreen && nativeMovieInstalled) {
            StepGameHevc(GameValue<IDirect3DDevice9*>(0x582bdc));
            if (hevcMovie && hevcMovie->Texture())
                pictureAspect = static_cast<float>(hevcMovie->Width()) / hevcMovie->Height();
            movieUvScaleU = static_cast<float>(allocation.Width) / size.width;
            movieUvScaleV = static_cast<float>(allocation.Height) / size.height;
        }
#endif
        const MovieQuadFit fit = FitMovieQuad(objectWidth, objectHeight, pictureAspect, boxWidth, boxHeight);
        x0 = -fit.halfWidth;
        y0 = -fit.halfHeight;
        x1 = fit.halfWidth;
        y1 = fit.halfHeight;

        // The engine assumes a power-of-two allocation. D3D9 can allocate the exact size.
        u1 = static_cast<float>(size.width) / allocation.Width;
        const float vEnd = static_cast<float>(size.height) / allocation.Height;
        const bool flip = v0 > v1;
        v0 = flip ? vEnd : 0.0f;
        v1 = flip ? 0.0f : vEnd;
#ifdef UNLIMITED_HEVC
        if (fullScreen && worldMovieMaterial && hevcMovie && hevcMovie->Texture()) {
            u0 = 0.0f;
            u1 = 1.0f;
            v0 = flip ? 0.0f : 1.0f;
            v1 = 1.0f - v0;
        }
#endif

        if (fullScreen) {
            if (nativeMovieInstalled) nativeFullscreenMovieObject = object;
            if (auto* device = GameValue<IDirect3DDevice9*>(0x582bdc)) {
                device->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 0), 1.0f, 0);
            }
        }
    }

    using Draw = void (__thiscall*)(const void*, float, float, float, float, float, float, float,
                                    float, float, const void*, DWORD, void*);
    GameFunction<Draw>(movieDrawOriginal)(object, x0, y0, x1, y1, z, u0, v0, u1, v1, colors, material, package);
}

void CopyMovieRows(std::uint8_t* destination, unsigned pitch, const std::uint8_t* source,
                   unsigned rowBytes, unsigned height) {
    if (pitch == rowBytes) {
        std::memcpy(destination, source, static_cast<std::size_t>(rowBytes) * height);
        return;
    }
    for (unsigned row = 0; row < height; ++row) {
        std::memcpy(destination + static_cast<std::size_t>(row) * pitch,
                    source + static_cast<std::size_t>(row) * rowBytes, rowBytes);
    }
}

void __fastcall UploadMovieFrame(void* player, void*, void*, const void* textureInfo, void* frame) {
    if (nativeMovieInstalled && nativePassesActive) nativeMoviePass.Invalidate();
    auto* texture = GameValue<IDirect3DTexture9*>(movieTextureRva);
    auto* storage = GameValue<std::uint8_t*>(movieFrameStorageRva);
    if (!texture || !storage || !textureInfo || !frame) return;

#ifdef UNLIMITED_HEVC
    StartGameHevcClock();
#endif
    const auto size = ReadMovieFrameSize(textureInfo);
    const unsigned rowBytes = size.width * 4u;
    std::uint32_t frameBytes, payload;
    std::memcpy(&frameBytes, static_cast<const std::uint8_t*>(textureInfo) + 0x40, sizeof(frameBytes));
    std::memcpy(&payload, storage + 8, sizeof(payload));
    if (!size.width || !size.height || !payload || frameBytes != std::uint64_t{rowBytes} * size.height) return;

    D3DSURFACE_DESC allocation{};
    if (FAILED(texture->GetLevelDesc(0, &allocation)) || allocation.Width < size.width ||
        allocation.Height < size.height || (allocation.Format != D3DFMT_A8R8G8B8 &&
          allocation.Format != D3DFMT_X8R8G8B8)) return;

    D3DLOCKED_RECT locked{};
    if (FAILED(texture->LockRect(0, &locked, nullptr, 0))) return;
    if (locked.pBits && locked.Pitch >= static_cast<INT>(rowBytes)) {
        using ConvertFrame = void (__thiscall*)(void*, void*, void*, std::uint32_t);
        GameFunction<ConvertFrame>(0x1176d0)(player, frame, storage, GameValue<std::uint32_t>(0x4faf18));
        CopyMovieRows(static_cast<std::uint8_t*>(locked.pBits), static_cast<unsigned>(locked.Pitch),
                      storage + payload, rowBytes, size.height);
        if (nativeMovieInstalled && nativePassesActive)
            nativeMoviePass.Update(texture, storage + payload, size.width, size.height);
    }
    texture->UnlockRect(0);
}

bool ReadMovieContainer(FILE* file, bool pal, bool requireHd, MovieFrameSize& size,
                        double* duration = nullptr) {
    struct Header {
        char magic[4];
        std::uint32_t headerBytes;
        char codec[4];
        MovieFrameSize size;
        std::uint32_t frames;
        std::uint32_t maxVideoPacket;
        std::uint32_t rateNumerator;
        std::uint32_t rateDenominator;
    } header{};
    static_assert(sizeof(Header) == 32);
    if (std::fread(&header, sizeof(header), 1, file) != 1 || std::memcmp(header.magic, "MVhd", 4) != 0 ||
        std::memcmp(header.codec, "06PV", 4) != 0 || header.headerBytes != sizeof(header) ||
        !header.frames || !header.maxVideoPacket || !header.rateDenominator) return false;
    size = header.size;
    const bool hd = (size.width == 1024 && size.height == 576) ||
                    (size.width == 1280 && size.height == 720) ||
                    (size.width == 1920 && (size.height == 1080 || size.height == 1088));
    if (!hd && (requireHd || size.width != 1024 || size.height != 512)) return false;
    const float frameRate = static_cast<float>(header.rateNumerator) / header.rateDenominator;
    const bool atNtscRate = std::fabs(frameRate - 30000.0f / 1001.0f) <= 0.1f;
    const bool atPalRate = pal && std::fabs(frameRate - 25.0f) <= 0.1f;
    // Localized filenames still follow the regional lookup of the installed
    // game. The replacement's own clock drives its video playback.
    if (!(atPalRate || ((requireHd || !pal) && atNtscRate))) return false;

    // The legacy player allocates from the advertised metadata. Verify the
    // whole packet table and check the dimensions of every VP6 keyframe.
    struct Chunk {
        char magic[4];
        std::uint32_t bytes;
    };
    if (_fseeki64(file, 0, SEEK_END) != 0) return false;
    const auto length = _ftelli64(file);
    if (length < header.headerBytes || length > INT32_MAX || header.maxVideoPacket > length) return false;
    const auto alignedPacket = (std::uint64_t(header.maxVideoPacket) + 3) & ~std::uint64_t(3);
    unsigned videoFrames = 0;
    for (std::int64_t position = header.headerBytes; position < length; ) {
        Chunk chunk{};
        if (_fseeki64(file, position, SEEK_SET) != 0 || std::fread(&chunk, sizeof(chunk), 1, file) != 1 ||
            chunk.bytes < sizeof(chunk) || position + chunk.bytes > length) return false;
        const bool keyframe = std::memcmp(chunk.magic, "MV0K", 4) == 0;
        if (keyframe || std::memcmp(chunk.magic, "MV0F", 4) == 0) {
            const auto packetBytes = chunk.bytes - sizeof(chunk);
            if (!packetBytes || packetBytes > alignedPacket || (!videoFrames && !keyframe) ||
                ++videoFrames > header.frames) return false;
        }
        if (keyframe) {
            std::uint8_t frame[8]{};
            if (chunk.bytes <= sizeof(chunk) + sizeof(frame) || std::fread(frame, sizeof(frame), 1, file) != 1 ||
                (frame[0] & 0x80) || (frame[1] >> 3) > 8) return false;
            const unsigned macroblockOffset = ((frame[0] & 1) || !(frame[1] & 6)) ? 4 : 2;
            if (frame[macroblockOffset] != (size.height + 15) / 16 ||
                frame[macroblockOffset + 1] != (size.width + 15) / 16) return false;
        }
        position += chunk.bytes;
    }
    if (videoFrames != header.frames) return false;
    if (duration) *duration = static_cast<double>(header.frames) * header.rateDenominator / header.rateNumerator;
    return true;
}

bool ReadReplacementMovie(const char* path, bool pal, MovieFrameSize& size, double* duration) {
    FILE* file = std::fopen(path, "rb");
    if (!file) return false;
    const bool valid = ReadMovieContainer(file, pal, true, size, duration);
    std::fclose(file);
    return valid;
}

bool FindReplacementMovie(const char* path, HMODULE gameModule, IDirect3DDevice9* device,
                          char (&replacement)[MAX_PATH], MovieFrameSize& size, double* duration = nullptr) {
    if (!path) return false;
    const auto* slash = std::strrchr(path, '\\');
    constexpr char folder[] = "MOVIES\\";
    constexpr auto folderLength = static_cast<std::ptrdiff_t>(sizeof(folder) - 1);
    if (!slash || slash - path < folderLength - 1) return false;
    const auto* folderStart = slash - (folderLength - 1);
    if (_strnicmp(folderStart, folder, folderLength) != 0 ||
        (folderStart != path && folderStart[-1] != '\\')) return false;

    const auto* filename = slash + 1;
    const auto length = std::strlen(filename);
    if (length < 10 || length > 100 || _stricmp(filename + length - 4, ".vp6") != 0) return false;
    const bool pal = _stricmp(filename + length - 8, "_pal.vp6") == 0;
    if (!pal && _stricmp(filename + length - 9, "_ntsc.vp6") != 0) return false;
    if (std::strspn(filename, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_.-") != length) return false;

    char root[MAX_PATH]{};
    const DWORD rootLength = GetModuleFileNameA(gameModule, root, MAX_PATH);
    if (!rootLength || rootLength >= MAX_PATH) return false;
    auto* executable = std::strrchr(root, '\\');
    if (!executable) return false;
    executable[1] = '\0';
    const int written = std::snprintf(replacement, MAX_PATH, "%sMOVIES_HD\\%s", root, filename);
    // The EA stream copies at most 0x103 bytes, including the terminator.
    if (written <= 0 || written >= 0x103 || !ReadReplacementMovie(replacement, pal, size, duration)) return false;
    if (device) {
        D3DCAPS9 caps{};
        if (FAILED(device->GetDeviceCaps(&caps)) || caps.MaxTextureWidth < size.width ||
            caps.MaxTextureHeight < size.height) return false;
    }
    return true;
}


#ifdef UNLIMITED_HEVC
void QueueGameHevc(const char* filename, double duration) {
    HevcRequest request;
    const auto* slash = filename ? std::strrchr(filename, '\\') : nullptr;
    const char* leaf = slash ? slash + 1 : nullptr;
    if (duration > 0 && leaf && std::strlen(leaf) > 4 && std::strlen(leaf) <= 100 &&
        _stricmp(leaf + std::strlen(leaf) - 4, ".vp6") == 0 &&
        std::strspn(leaf, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_.-") == std::strlen(leaf)) {
        const auto folder = HevcDirectory();
        if (!folder.empty()) {
            const std::wstring stem(leaf, leaf + std::strlen(leaf) - 4);
            const auto moviePath = folder + stem + L".mp4";
            const DWORD attrs = GetFileAttributesW(moviePath.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
                request = {moviePath, duration};
            }
        }
    }
    std::lock_guard<std::mutex> lock(movieRequestMutex);
    nextHevcMovie = std::move(request);
    nextHevcPending = true;
}
#endif

int __cdecl MovieFileExists(const char* filename) {
    const int original = GameFunction<int (__cdecl*)(const char*)>(movieFileExistsOriginal)(filename);
    if (original) return original;
    char replacement[MAX_PATH]{};
    MovieFrameSize size{};
    return FindReplacementMovie(filename, engine, GameValue<IDirect3DDevice9*>(0x582bdc), replacement, size) ? 1 : 0;
}

void* __cdecl OpenMovieStream(void* stream, const char* filename, void* options, std::uint32_t flags) {
    using Open = void* (__cdecl*)(void*, const char*, void*, std::uint32_t);
    const auto original = GameFunction<Open>(movieStreamOpenOriginal);
    char replacement[MAX_PATH]{};
    MovieFrameSize size{};
    double duration{};
    if (FindReplacementMovie(filename, engine, GameValue<IDirect3DDevice9*>(0x582bdc), replacement, size, &duration)) {
        // The stream copies this path into its own fixed-size filename field.
        if (auto* opened = original(stream, replacement, options, flags)) {
            if (LogFile log; log.file) {
                std::fprintf(log.file, "Movie: %ux%u replacement %s\n", size.width, size.height, filename);
            }
#ifdef UNLIMITED_HEVC
            QueueGameHevc(filename, duration);
#endif
            return opened;
        }
    }
#ifdef UNLIMITED_HEVC
    // A UHD sidecar is paired with the matching localized VP6 in MOVIES_HD.
    QueueGameHevc(filename, 0);
#endif
    return original(stream, filename, options, flags);
}

bool InstallMovieReplacement() {
    struct MovieHook {
        std::uintptr_t call;
        std::uintptr_t original;
        std::uintptr_t replacement;
    };
    const MovieHook hooks[] = {
        {0x3f7b8b, movieStreamOpenOriginal, reinterpret_cast<std::uintptr_t>(&OpenMovieStream)},
        {0x15970a, movieFileExistsOriginal, reinterpret_cast<std::uintptr_t>(&MovieFileExists)},
        {0x159727, movieFileExistsOriginal, reinterpret_cast<std::uintptr_t>(&MovieFileExists)},
    };
    std::array<std::array<std::uint8_t, 5>, std::size(hooks)> stock{};
    for (std::size_t i = 0; i < std::size(hooks); ++i) {
        std::memcpy(stock[i].data(), &GameValue<std::uint8_t>(hooks[i].call), stock[i].size());
    }
    std::size_t installed = 0;
    for (const auto& hook : hooks) {
        if (!RedirectCall(hook.call, hook.original, hook.replacement)) {
            while (installed) {
                --installed;
                WriteGameBytes(hooks[installed].call, stock[installed].data(), stock[installed].size());
            }
            return false;
        }
        ++installed;
    }
    return true;
}

bool InstallMoviePresentation(std::uintptr_t worldRenderer) {
    constexpr std::uintptr_t drawCall = 0x19a03f, uploadCall = 0x126030;
    const auto base = reinterpret_cast<std::uintptr_t>(engine);
    const auto draw = reinterpret_cast<std::uintptr_t>(&DrawMovieQuad);
    std::array<std::uint8_t, 5> previousDraw{};
    std::memcpy(previousDraw.data(), &GameValue<std::uint8_t>(drawCall), previousDraw.size());

    bool installed = RedirectCall(drawCall, movieDrawOriginal, draw);
    if (!installed && worldRenderer) {
        // World360's film quad fixes the UVs to 0..1, including unused texels
        // in allocations padded by the decoder. Both callers use the same ABI.
        installed = RedirectCall(drawCall, worldRenderer + 0x2dc70 - base, draw);
    }
    if (!installed) return false;
    if (!RedirectCall(uploadCall, movieUploadOriginal, reinterpret_cast<std::uintptr_t>(&UploadMovieFrame))) {
        WriteGameBytes(drawCall, previousDraw.data(), previousDraw.size());
        return false;
    }
    nativeMovieInstalled = InstallNativeMoviePass();
#ifdef UNLIMITED_HEVC
    worldMovieMaterial = worldRenderer != 0 && nativeMovieInstalled;
#endif
    if (!InstallMovieReplacement()) {
        if (LogFile log; log.file) std::fprintf(log.file, "Movie: replacement file hook unavailable\n");
    }
    return true;
}

}

#pragma once

#include <atomic>
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include "../../third-party/discx-codec/codec.hpp"

namespace unlimited_discx {

enum class Placement : unsigned { Off, Menu, Race, Both };
enum class Context { Menu, Race, Preview };

struct Track {
    std::filesystem::path path;
    discx_codec::Metadata metadata;
    discx_codec::TrackPosition number;
    Placement placement = Placement::Both;
    bool available = true;
    bool hasArtwork = false;
};
using Tracks = std::vector<Track>;
constexpr unsigned coverEdge = 128;
using Cover = std::array<std::uint32_t, coverEdge * coverEdge>;

struct AlbumArt {
    unsigned width, height;
    std::vector<std::uint32_t> pixels;
};
using ArtworkSources = std::vector<std::filesystem::path>;
std::shared_ptr<const AlbumArt> BrowseArtwork(const std::shared_ptr<const ArtworkSources>& sources);

struct Catalog {
    std::shared_ptr<const Tracks> tracks;
    unsigned errors = 0;
    bool scanning = false;
    bool codecAvailable = false;
};

struct Playback {
    std::wstring title, artist, album;
    std::filesystem::path path;
    double position = 0, duration = 0;
    bool playing = false, paused = false;
    bool failed = false;
    std::uint64_t sequence = 0;
    std::shared_ptr<const Cover> cover;
};

enum class Repeat { Off, All, One };

struct PlaylistEntry {
    std::filesystem::path relativePath;
    Placement placement = Placement::Both;
};
struct Playlist {
    std::wstring name;
    std::vector<PlaylistEntry> entries;
};
struct Playlists {
    std::vector<Playlist> lists;
    int startup = -1;  // -1 uses the entire library.
};

Playlists ReadPlaylists();
bool WritePlaylists(const Playlists& lists);
std::filesystem::path TrackKey(const Track& track);
std::shared_ptr<const Tracks> ResolvePlaylist(const Playlist& list, const Tracks& library);
bool UsesDiscxAtStartup();
bool SetDiscxAtStartup(bool selected);
void SetContext(Context context);

void StartScan();
Catalog Library();
Playback NowPlaying();
bool MusicActive();
bool Selected();
bool Enabled();
bool PlayingInGameMix();
void SetEnabled(bool enabled);
void SelectStockMusic();
std::uint64_t TrackSequence();
void SetGameMix(unsigned volumePercent, unsigned cutoffHz);
void SetPreviewGain(float gain);
void SetNativeMixer(unsigned rate);
void SetOutputActive(bool active);
bool OutputActive();
std::uint32_t OutputActivation();
void MixNative(std::int16_t* interleaved, std::size_t frames, unsigned channels, unsigned rate);
bool Play(std::shared_ptr<const Tracks> library, std::vector<size_t> order, size_t index);
void RefreshPlayingList(std::shared_ptr<const Tracks> library);
void SetShuffle(bool enabled);
void SetRepeat(Repeat mode);
void Previous();
void Next();
void Pause();
void Stop();
void Seek(double seconds);

}

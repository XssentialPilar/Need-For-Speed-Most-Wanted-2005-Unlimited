#pragma once

#include <windows.h>
#include <array>
#include <cstdint>
#include "../../src/media/nfs_discx.hpp"
#include "../../src/input/nfs_pad_precision.hpp"

namespace unlimited_split_screen {
constexpr std::uint32_t languageIconHash = 0x5c2b0010;
constexpr std::uint32_t discxNoticeCoverHash = 0x5c2b0016;
constexpr std::uint32_t discxNoticeTabHash = 0x5c2b0017;
constexpr std::uint32_t discxNoticeEmptyHash = 0x5c2b0018;
constexpr std::uint32_t discxCoverBase = 0xa56ee487;
constexpr std::uint32_t splashArtworkHashes[]{
    0x531a68c8, // WS_MWSPLASHBACK
    0x8e197c10, // ENDGAME
    0x92526759, // POST_BUSTED_BACKING
};
constexpr std::uint32_t splashBackdropHash = 0x5c2b0019;
constexpr std::uint32_t splashBlendArtworkHash = 0x5c2b001c;
constexpr std::uint32_t splashAlphaSpriteHash = 0x94ec6a18;
void SetDiscCover(std::shared_ptr<const unlimited_discx::Cover> cover);
bool Install(HMODULE executable);
bool RaceActive();
bool DrawingPlayerPane();
unsigned CameraSlot();
void* CameraVehicle();
void SetGameWindow(HWND window);
void ReleaseDisplayResources();
void SetRenderScale(unsigned tenths);
void SetPostPreferences(int filters, int motionBlur);
int FeedbackPad(int controllerPort);
struct PromptPad {
    bool connected;
    std::uint32_t controls;
    bool playStation;
};
void UpdatePads();
int MatchPhysicalPad(std::uint32_t productId);
bool ReadAnalog(unsigned index, pad_precision::Raw& raw, std::uint32_t* buttons = nullptr);
PromptPad ReadPromptPad(unsigned index);
using PadName = std::array<char, 64>;
PadName ReadPadName(unsigned index);

enum class PadLayout { Unknown, Xbox360, Xbox, DualShock3, DualShock4, DualSense };
struct PadElements {
    PadLayout layout = PadLayout::Unknown;
    std::uint32_t buttons = 0;
    std::uint32_t axes = 0;
    std::uint16_t vendor = 0;
    std::uint16_t product = 0;

    bool operator!=(const PadElements& other) const {
        return layout != other.layout || buttons != other.buttons || axes != other.axes ||
               vendor != other.vendor || product != other.product;
    }
};
PadElements ReadPadElements(unsigned index);
}

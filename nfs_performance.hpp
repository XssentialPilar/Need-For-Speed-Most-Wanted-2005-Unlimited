#pragma once
#include <cstdint>

namespace unlimited_performance {

enum class Mode { Automatic, Lightweight, Full };

constexpr Mode ReadMode(int value) {
    return value == 1 ? Mode::Lightweight : value == 2 ? Mode::Full : Mode::Automatic;
}

constexpr bool Lightweight(Mode mode, unsigned threads, std::uint64_t systemBytes,
                           bool gpuKnown, std::uint64_t dedicatedBytes) {
    constexpr std::uint64_t gib = 1024ull * 1024 * 1024;
    if (mode != Mode::Automatic) return mode == Mode::Lightweight;
    return (threads && threads <= 4) || (systemBytes && systemBytes <= 6 * gib) ||
           (gpuKnown && dedicatedBytes < 2 * gib);
}

constexpr unsigned SampleExtent(unsigned pixels, unsigned divisor) {
    return pixels / divisor + (pixels % divisor != 0);
}

} // namespace unlimited_performance

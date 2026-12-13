#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pad_precision {
struct Options {
    float leftStick = .08f, rightStick = .08f;
    float leftTrigger = .02f, rightTrigger = .02f;
    float stickCurve = .18f, triggerCurve = .08f;
    float vibration = .85f;
};
inline Options settings{};

struct Raw { std::int16_t lx, ly, rx, ry, lt, rt; };
struct Axes { float lx, ly, rx, ry, lt, rt; };

inline float Signed(std::int16_t value) {
    return value / (value < 0 ? 32768.f : 32767.f);
}

// Re-expand the entire active travel. The same point always gives the same
// value on press and release. No delayed samples, auto-centering or minimum kick.
inline float Travel(float x, float dead, float curve) {
    if (x <= dead) return 0.f;
    if (x >= 1.f) return 1.f;
    const float t = (x - dead) / (1.f - dead);
    return t * (1.f - curve * (1.f - t*t));
}

inline void Stick(float& x, float& y, float dead, float curve) {
    const float length = std::sqrt(x*x + y*y);
    if (length <= dead) { x = y = 0; return; }
    // Reject small perpendicular noise when holding a cardinal direction.
    // Keep the magnitude radial, including at the corners of a square gate.
    const float band = .035f * length;
    x = std::copysign(std::max(0.f, std::fabs(x)-band), x);
    y = std::copysign(std::max(0.f, std::fabs(y)-band), y);
    const float amount = Travel(length, dead, curve);
    if (x == 0) { y = std::copysign(amount,y); return; }
    if (y == 0) { x = std::copysign(amount,x); return; }
    const float scale = amount / std::sqrt(x*x+y*y);
    x = std::clamp(x * scale, -1.f, 1.f);
    y = std::clamp(y * scale, -1.f, 1.f);
}

inline Axes Filter(const Raw& raw, const Options& o) {
    Axes a{Signed(raw.lx), Signed(raw.ly), Signed(raw.rx), Signed(raw.ry),
           Travel(Signed(raw.lt),o.leftTrigger,o.triggerCurve),
           Travel(Signed(raw.rt),o.rightTrigger,o.triggerCurve)};
    Stick(a.lx,a.ly,o.leftStick,o.stickCurve);
    Stick(a.rx,a.ry,o.rightStick,o.stickCurve);
    return a;
}

inline float Direction(const Axes& a, bool rotation, int index, bool negative) {
    const float v = index == 2 ? (rotation ? a.rt : a.lt) :
                    index == 1 ? (rotation ? a.ry : a.ly) : (rotation ? a.rx : a.lx);
    return std::max(0.f, negative ? -v : v);
}

struct Envelope {
    float low{}, high{};
    std::uint64_t last{};
    bool started{};

    static float Mix(float a, float b) { return a + (1.f-a)*b; }
    static float Follow(float current, float target, float dt, float rise, float fall) {
        float value = target + (current-target)*std::exp(-dt/(target>current ? rise : fall));
        return target == 0 && value < .002f ? 0.f : value;
    }
    void Update(std::uint64_t now, float road, float slip, float skid, float rpm,
                bool nitrous, float hit, float gain) {
        if (started && now-last >= 125) *this = {};
        const float dt = started ? float(now-last) : 12.f;
        last = now;
        started = true;
        const float bass = Mix(Mix(.36f*road,.42f*slip),nitrous ? .24f : 0.f);
        const float detail = Mix(Mix(.16f*road,.54f*skid),Mix(.8f*rpm,nitrous ? .16f : 0.f));
        low = Follow(low,gain*Mix(bass,hit),dt,12.f,52.f);
        high = Follow(high,gain*Mix(detail,.62f*hit),dt,8.f,34.f);
    }
};

struct MotorRate {
    std::uint64_t sent{};
    int previousLow{}, previousHigh{};
    bool Due(std::uint64_t now, int low, int high) {
        const bool on = low || high;
        const bool wasOn = previousLow || previousHigh;
        if (!on && !wasOn) return false;
        if (on && wasOn && now-sent < 60 &&
            (now-sent < 12 || (std::abs(low-previousLow)<256 && std::abs(high-previousHigh)<256)))
            return false;
        sent = now;
        previousLow = low;
        previousHigh = high;
        return true;
    }
};
} // namespace pad_precision

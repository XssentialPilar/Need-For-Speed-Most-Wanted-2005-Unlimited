// WRoadNav supplies the limits of the road at each point on its current
// route. Keep the native racing line and shift it laterally only for a pass.
using RacePosition = std::array<float, 3>;

struct NearbyRacer {
    void* vehicle;
    RacePosition position;
    float speed;
};

struct PassingLine {
    void* vehicle;
    DWORD update;
    DWORD commitUntil;
    float offset;
    float goal;
    bool blocked;
};

struct RaceTraffic {
    unsigned raceNumber = 0;
    unsigned loggedPasses = 0;
    DWORD sampled = 0;
    std::size_t count = 0;
    std::array<NearbyRacer, 16> nearby{};
    std::array<PassingLine, 16> lines{};
};

thread_local RaceTraffic traffic;

static void SampleRaceTraffic(DWORD now) {
    if (traffic.raceNumber != roster.raceNumber) {
        traffic = {};
        traffic.raceNumber = roster.raceNumber;
    }
    if (traffic.sampled && now - traffic.sampled < 100) return;
    traffic.sampled = now;
    traffic.count = 0;
    auto* race = At<uint8_t*>(0x91E000);
    const int entries = race ? At<int>(race, 0x1958) : 0;
    if (entries < 2 || entries > static_cast<int>(traffic.nearby.size())) return;
    for (int i = 0; i < entries; ++i) {
        auto* sim = RacerSimable(race + 0x18 + i * 0x194);
        auto* vehicle = VehicleOfSimable(sim);
        const auto* position = SimPosition(sim);
        if (!vehicle || !position) continue;
        using ReadSpeed = float(THISCALL*)(void*);
        const float speed = reinterpret_cast<ReadSpeed>(
            (*static_cast<void***>(vehicle))[0x90 / 4])(vehicle);
        if (!std::isfinite(speed)) continue;
        traffic.nearby[traffic.count++] = {vehicle, {position[0], position[1], position[2]}, speed};
    }
}

static float SafeRoadOffset(uint8_t* nav, const float* point) {
    auto* path = At<uint8_t*>(nav, 8);
    if (!path || At<int>(path, 0) < 3 || At<int>(path, 8) < At<int>(path, 0)) return 0.0f;
    using FindPoint = int(THISCALL*)(void*, const float*, int);
    const auto index = reinterpret_cast<FindPoint>(0x775A00)(nav, point, 0);
    if (index < 0 || index >= At<int>(path, 0)) return 0.0f;
    using RoadPoint = uint8_t*(THISCALL*)(void*, int);
    const auto* node = reinterpret_cast<RoadPoint>(0x7698A0)(path, index);
    const auto left = *reinterpret_cast<const float*>(node + 0x20);
    const auto right = *reinterpret_cast<const float*>(node + 0x24);
    if (!std::isfinite(left) || !std::isfinite(right) || left >= 0.0f || right <= 0.0f)
        return 0.0f;
    // Leave space for the full width of the car and for steering error.
    return std::clamp(std::min(-left, right) - 1.55f, 0.0f, 3.35f);
}

static float ChoosePassingOffset(const NearbyRacer& self, const RacePosition& right, float offset,
                                 float previous, bool& blocked) {
    const float horizon = std::clamp(self.speed * 0.90f, 23.0f, 56.0f);
    std::array<float, 2> clearance{8.0f, 8.0f};
    for (std::size_t i = 0; i < traffic.count; ++i) {
        const auto& other = traffic.nearby[i];
        if (other.vehicle == self.vehicle || std::fabs(other.position[1] - self.position[1]) > 3.0f)
            continue;
        const float x = other.position[0] - self.position[0];
        const float z = other.position[2] - self.position[2];
        const float ahead = x * -right[2] + z * right[0];
        const float side = x * right[0] + z * right[2];
        if (ahead < -9.0f || ahead > horizon || std::fabs(side) > 7.0f) continue;
        if (ahead >= 0.0f && std::fabs(side) < 2.05f &&
            (other.speed <= self.speed + 0.6f || ahead < 9.0f)) blocked = true;
        clearance[0] = std::min(clearance[0], std::fabs(side + offset));
        clearance[1] = std::min(clearance[1], std::fabs(side - offset));
    }
    if (clearance[0] < 2.1f && clearance[1] < 2.1f) return 0.0f;
    if (!blocked && previous == 0.0f) return 0.0f;
    if (previous < 0.0f) return clearance[0] >= 2.1f ? -offset : 0.0f;
    if (previous > 0.0f) return clearance[1] >= 2.1f ? offset : 0.0f;
    return clearance[1] >= clearance[0] ? offset : -offset;
}

static RacePosition PassingTarget(uint8_t* action, uint8_t* steering, const float* target) {
    RacePosition point{target[0], target[1], target[2]};
    if (drivingPreview.action != action || !drivingPreview.clear || drivingPreview.speed < 11.0f ||
        drivingPreview.alignment < 0.92f || drivingPreview.curvature > 0.0043f ||
        action[0x67] || At<float>(action, 0xA4) > 0.0f) return point;

    using GetNavigation = uint8_t*(THISCALL*)(void*);
    auto* nav = reinterpret_cast<GetNavigation>(At<void**>(steering, 0)[0x48 / 4])(steering);
    if (!nav || nav[0x2C0] || (nav[0x55] && (At<int>(nav, 0x58) || At<int>(nav, 0x5C))))
        return point;

    const DWORD now = GetTickCount();
    SampleRaceTraffic(now);
    auto* vehicle = At<void*>(action, 0x3C);
    const auto self = std::find_if(traffic.nearby.begin(), traffic.nearby.begin() + traffic.count,
                                  [vehicle](const NearbyRacer& racer) { return racer.vehicle == vehicle; });
    if (self == traffic.nearby.begin() + traffic.count) return point;
    auto line = std::find_if(traffic.lines.begin(), traffic.lines.end(),
                            [vehicle](const PassingLine& state) { return state.vehicle == vehicle; });
    if (line == traffic.lines.end())
        line = std::find_if(traffic.lines.begin(), traffic.lines.end(),
                            [](const PassingLine& state) { return !state.vehicle; });
    if (line == traffic.lines.end()) return point;
    line->vehicle = vehicle;

    const float dx = target[0] - self->position[0];
    const float dz = target[2] - self->position[2];
    const float length = std::hypot(dx, dz);
    if (!std::isfinite(length) || length < 12.0f) return point;
    const RacePosition right{dz / length, 0.0f, -dx / length};
    if (now - line->update >= 100) {
        // The native steering target can be ahead of the loaded road points.
        // Check the near part of the route where the lane change will start.
        const float fraction = std::min(0.65f, 12.0f / length);
        const RacePosition entry{
            self->position[0] + dx * fraction,
            self->position[1] + (target[1] - self->position[1]) * fraction,
            self->position[2] + dz * fraction,
        };
        const float road = std::min(SafeRoadOffset(nav, entry.data()),
                                    SafeRoadOffset(nav, self->position.data()));
        bool blocked = false;
        const bool committed = static_cast<int32_t>(line->commitUntil - now) > 0;
        const float lane = road >= 2.25f ? road : 0.0f;
        const float candidate = ChoosePassingOffset(*self, right, lane,
                                                     committed ? line->goal : 0.0f, blocked);
        if (blocked && candidate != 0.0f) {
            if (!line->goal && traffic.loggedPasses++ < traffic.lines.size())
                Log("Very Hard Quick Race: passing manoeuvre, offset %.2f m", candidate);
            line->commitUntil = now + 1550;
        }
        const auto elapsed = std::min<DWORD>(now - line->update, 125);
        line->update = now;
        line->goal = candidate;
        line->blocked = blocked;
        const float step = elapsed * (candidate == 0.0f ? 0.005f : 0.004f);
        line->offset += std::clamp(candidate - line->offset, -step, step);
        line->offset = std::clamp(line->offset, -road, road);
    }
    if (line->blocked) drivingPreview.clear = false; // Leave nitrous for a clear run.
    point[0] += right[0] * line->offset;
    point[2] += right[2] * line->offset;
    return point;
}

extern "C" __attribute__((used)) void QuickRaceSteeringTarget(uint8_t* action, const float* target) {
    auto* steering = At<uint8_t*>(action, 0x40);
    using SetTarget = void(THISCALL*)(void*, const float*);
    const auto set = reinterpret_cast<SetTarget>(At<void**>(steering, 0)[0x3C / 4]);
    if (drivingPreview.action == action) {
        const auto point = PassingTarget(action, steering, target);
        set(steering, point.data());
    } else {
        set(steering, target);
    }
}

__attribute__((naked)) static void DriveSteering() {
    asm volatile("leal 0x58(%esp), %eax\n\t"
                 "pushl %eax\n\t"
                 "pushl %esi\n\t"
                 "call _QuickRaceSteeringTarget\n\t"
                 "addl $8, %esp\n\t"
                 "ret");
}

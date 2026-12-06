// Most Wanted PC 1.3. The profile still stores one of the three retail
// difficulty values. Only the local event carries the additional AI setting.
namespace quick_race_difficulty {

constexpr unsigned hard = 2;
constexpr unsigned veryHard = 3;
constexpr uint32_t skillAttribute = 0x88A7E3BE;
constexpr uint32_t eventMarker = 101; // Native skill buckets treat this as Hard.
constexpr std::size_t raceTypes = 11;
constexpr int driverClassOffset = 0x10;
constexpr int aiRacer = 3;
constexpr uintptr_t shortcutSkillSlot = 0x892710;
constexpr uintptr_t nativeShortcutSkill = 0x4333F0;
constexpr uintptr_t raceActionVtable = 0x891090;
constexpr std::size_t driverClassSlot = 0x58 / sizeof(void*);

std::array<bool, raceTypes> veryHardByType{};
uint8_t* selectionDatabase = nullptr;
bool installed = false;

static bool* SelectedExtra(uint8_t* database) {
    if (!installed || !LocalQuickRace(database)) return nullptr;
    if (database != selectionDatabase) {
        veryHardByType.fill(false);
        selectionDatabase = database;
    }
    const auto type = At<unsigned>(database, 0x18);
    return type < veryHardByType.size() ? &veryHardByType[type] : nullptr;
}

static const char* Label() {
    const auto* name = At<const char*>(0x982D20);
    if (name) {
        const struct { const char* name; const char* label; } labels[] = {
            {"Spanish", u8"MUY DIFÍCIL"}, {"French", u8"TRÈS DIFFICILE"},
            {"German", "SEHR SCHWER"}, {"Italian", "MOLTO DIFFICILE"},
            {"Polish", "BARDZO TRUDNY"}, {"Swedish", u8"MYCKET SVÅR"},
            {"Danish", u8"MEGET SVÆR"}, {"Dutch", "ZEER MOEILIJK"},
            {"Finnish", u8"ERITTÄIN VAIKEA"}, {"Portuguese", u8"MUITO DIFÍCIL"},
        };
        for (const auto& translation : labels)
            if (!_stricmp(name, translation.name)) return translation.label;
    }
    return "VERY HARD";
}

static void FASTCALL Draw(uint8_t* widget) {
    reinterpret_cast<WVoidFn>(0x7AC150)(widget);
    const auto* extra = SelectedExtra(*G::pFEDatabase);
    auto* text = At<uint8_t*>(widget, 0x30);
    if (extra && *extra && QRSettings()[8] == hard && text) {
        reinterpret_cast<void(THISCALL*)(void*, const char*)>(0x5BCC10)(text, Label());
        At<uint32_t>(text, 0x1C) |= 0x400000;
    }
}

static void FASTCALL Act(uint8_t* widget, void*, const char* package, uint32_t action) {
    auto* extra = SelectedExtra(*G::pFEDatabase);
    if (!extra || (action != PAD_LEFT && action != PAD_RIGHT)) {
        reinterpret_cast<WActFn>(0x7AC0E0)(widget, package, action);
        return;
    }
    if (!widget[0x28]) return;

    auto* settings = QRSettings();
    const auto native = std::min<unsigned>(settings[8], hard);
    const auto previous = *extra && native == hard ? veryHard : native;
    const auto next = (previous + (action == PAD_RIGHT ? 1 : 3)) % 4;
    *extra = next == veryHard;
    settings[8] = static_cast<uint8_t>(std::min(next, hard));
    widget[0x2A] = 1;
    auto** vtable = At<void**>(widget, 0);
    reinterpret_cast<WDataFn>(vtable[0x38 / 4])(widget, action);
    reinterpret_cast<WVoidFn>(vtable[0xC / 4])(widget);
}

static const uint32_t* EventSkill(uint8_t* event) {
    auto* attributes = event ? At<void*>(event, 8) : nullptr;
    if (!attributes) return nullptr;
    using GetAttribute = const uint32_t*(THISCALL*)(void*, uint32_t, int);
    return reinterpret_cast<GetAttribute>(0x454810)(attributes, skillAttribute, 0);
}

static void FASTCALL CopyOptions(uint8_t* database, void*, uint8_t* event, uint8_t* settings) {
    using Copy = void(THISCALL*)(void*, void*, void*);
    reinterpret_cast<Copy>(0x56DD20)(database, event, settings);
    const auto* extra = SelectedExtra(database);
    if (!extra || !*extra || !event || !settings || settings != QRSettings() || settings[8] != hard)
        return;

    using SetAttribute = void(THISCALL*)(void*, uint32_t, const uint32_t*, int);
    reinterpret_cast<SetAttribute>(0x5E74C0)(event, skillAttribute, &eventMarker, 0);
    const auto* result = EventSkill(event);
    Log("Very Hard Quick Race: event skill = %u", result ? *result : 0);
}

static bool ActiveEvent() {
    if (!installed || !LocalQuickRace(*G::pFEDatabase)) return false;
    const auto* status = At<uint8_t*>(0x91E000);
    if (!status || *reinterpret_cast<const int*>(status + 0x1964) != 0) return false;
    const auto* skill = EventSkill(*reinterpret_cast<uint8_t* const*>(status + 0x1968));
    return skill && *skill == eventMarker;
}

#include "quick_race_rivals.inc"

static void FASTCALL UpdateSkill(uint8_t* brain, void*) {
    reinterpret_cast<WVoidFn>(0x408E30)(brain);
    auto& skill = At<float>(brain, 0x7A8);
    // Native initialization leaves human drivers at zero.
    if (skill > 0.0f && ActiveEvent()) {
        skill = 1.0f;
        Log("Very Hard Quick Race: rival skill = 1.0");
    }
}

static float FASTCALL ShortcutSkill(void* rival) {
    // WRoadNav uses this value to evaluate each shortcut already defined for
    // the current event. Keep the event's own permissions and road graph.
    if (ActiveEvent()) return 1.0f;
    using GetSkill = float(THISCALL*)(void*);
    return reinterpret_cast<GetSkill>(nativeShortcutSkill)(rival);
}

// The scoped constructor runs only for GRacerInfo's AI car creation. The
// matching call below receives the private vehicle attributes after its preset.
thread_local bool maximumRivalSpec = false;

static void* CreateRival(uint32_t factory, uint32_t type, uint32_t name, uint8_t* params) {
    using Factory = void*(*)(uint32_t, uint32_t, uint32_t, uint8_t*);
    const auto create = reinterpret_cast<Factory>(0x41CB10);
    if (!params || At<int>(params, driverClassOffset) != aiRacer || !ActiveEvent())
        return create(factory, type, name, params);

    RivalCustomization customization;
    const char* finish = nullptr;
    auto* model = ChooseRival(customization, finish);
    auto& key = At<uint32_t>(params, vehicleKeyOffset);
    auto& record = At<uint8_t*>(params, customizationOffset);
    const auto originalKey = key;
    auto* originalRecord = record;
    if (model) {
        key = model->key;
        record = customization.record;
    }
    const bool previous = maximumRivalSpec;
    maximumRivalSpec = true;
    auto* racer = create(factory, type, name, params);
    key = originalKey;
    record = originalRecord;
    if (model && racer) {
        ++model->appearances;
        ++roster.rivalNumber;
        Log("Very Hard Quick Race: rival %u %s %08X, visual %.36s, body=%04X",
            roster.rivalNumber, model->name, model->key, finish, customization.Part(bodySlot));
    } else if (model) {
        Log("Very Hard Quick Race: selected rival %08X could not be constructed", model->key);
        racer = create(factory, type, name, params);
    }
    maximumRivalSpec = previous;
    return racer;
}

static bool MatchRivalPerformance(void* vehicle, const void* target) {
    using Match = bool(*)(void*, const void*);
    // The original upgrade routine loads the maximum valid stage for this
    // vehicle in each of the seven categories through the attribute database.
    if (maximumRivalSpec) {
        using ApplyMaximum = bool(*)(void*);
        if (reinterpret_cast<ApplyMaximum>(0x67F950)(vehicle)) {
            using JunkmanPart = bool(*)(void*, unsigned);
            const auto canInstall = reinterpret_cast<JunkmanPart>(0x677FE0);
            const auto install = reinterpret_cast<JunkmanPart>(0x678150);
            unsigned bonuses = 0;
            for (unsigned part = 0; part < 7; ++part)
                if (canInstall(vehicle, part) && install(vehicle, part)) ++bonuses;
            Log("Very Hard Quick Race: maximum vehicle package applied, %u compatible Junkman parts", bonuses);
            return true;
        }
        Log("Very Hard Quick Race: vehicle rejected maximum package, using native match");
    }
    return reinterpret_cast<Match>(0x67C310)(vehicle, target);
}

static bool RivalRaceAction(uint8_t* action) {
    // Rival actions can share the same steering routines through derived
    // vtables. IVehicle::GetDriverClass identifies the actual driver.
    if (!ActiveEvent()) return false;
    auto* vehicle = At<uint8_t*>(action, 0x3C);
    if (!vehicle) return false;
    auto** vtable = At<void**>(vehicle, 0);
    return reinterpret_cast<GetIntFn>(vtable[driverClassSlot])(vehicle) == aiRacer;
}

struct DrivingPreview {
    uint8_t* action = nullptr;
    float horizon = 0.0f;
    float curvature = 0.0f;
    float alignment = 0.0f;
    float speed = 0.0f;
    float target = 0.0f;
    bool clear = false;
};

thread_local DrivingPreview drivingPreview;

static float FASTCALL PreviewRacingLine(uint8_t* action, void*, float distance, void* guide) {
    drivingPreview = {};
    if (distance > 0.0f && std::isfinite(distance) && RivalRaceAction(action)) {
        auto* vehicle = At<uint8_t*>(action, 0x3C);
        using Speed = float(THISCALL*)(void*);
        const float speed = reinterpret_cast<Speed>(At<void**>(vehicle, 0)[0x90 / 4])(vehicle);
        if (std::isfinite(speed)) {
            // Preview further ahead at race speed so the spline identifies
            // a bend before the car reaches its braking point.
            distance += std::clamp((speed - 15.0f) * 0.23f, 0.0f, 12.0f);
            drivingPreview.action = action;
            drivingPreview.speed = speed;
            drivingPreview.horizon = distance;
        }
    }
    using Preview = float(THISCALL*)(void*, float, void*);
    return reinterpret_cast<Preview>(0x414960)(action, distance, guide);
}

static float FASTCALL PlanCornerSpeed(uint8_t* action, void*, float curvature, float alignment, uint32_t flags) {
    using PlanSpeed = float(THISCALL*)(void*, float, float, uint32_t);
    const float target = reinterpret_cast<PlanSpeed>(0x4141D0)(action, curvature, alignment, flags);
    if (drivingPreview.action != action || (flags & 0xff) || !std::isfinite(target) ||
        !std::isfinite(curvature) || !std::isfinite(alignment) || alignment < 0.8f)
        return target;

    const float bend = std::fabs(curvature);
    const float braking = At<float>(action, 0x9C);
    drivingPreview.alignment = alignment;
    drivingPreview.curvature = bend;
    drivingPreview.target = target;
    drivingPreview.clear = true;
    if (target <= 20.0f || bend < 0.003f || !std::isfinite(braking) || braking <= 0.0f)
        return target;

    // Bound approach speed using a lateral grip budget and remaining braking
    // distance. Preserve any lower target imposed by traffic or a race rule.
    const float grip = std::clamp(braking * 1.32f, 11.0f, 17.0f);
    const float approach = std::max(0.0f, drivingPreview.horizon * 0.55f - 6.0f);
    const float limit = std::sqrt(grip / bend + 2.0f * braking * 0.82f * approach);
    drivingPreview.target = std::min(target, std::max(limit, 20.0f));
    return drivingPreview.target;
}

#include "quick_race_overtake.inc"

extern "C" __attribute__((used)) void QuickRaceNitrous(uint8_t* action, unsigned originalRequest) {
    auto* nitrous = At<uint8_t*>(action, 0x50);
    auto** vtable = At<void**>(nitrous, 0);
    bool requested = (originalRequest & 0xff) != 0;
    const auto& preview = drivingPreview;
    if (!requested && preview.action == action && preview.clear &&
        preview.speed >= 19.0f && preview.alignment >= 0.975f &&
        preview.curvature < 0.003f && preview.target - preview.speed > 7.0f &&
        !action[0x67] && At<float>(action, 0xA4) <= 0.0f) {
        using ReadState = const uint8_t*(THISCALL*)(void*);
        const auto* state = reinterpret_cast<ReadState>(vtable[2])(nitrous);
        requested = state && state[0x21];
    }
    using Request = void(THISCALL*)(void*, bool);
    // The original controller still applies the installed kit, fuel and
    // charging rules. This is the same request it makes during retail races.
    reinterpret_cast<Request>(vtable[0x20 / 4])(nitrous, requested);
}

__attribute__((naked)) static void DriveNitrous() {
    asm volatile("pushl 0x28(%esp)\n\t"
                 "pushl %esi\n\t"
                 "call _QuickRaceNitrous\n\t"
                 "addl $8, %esp\n\t"
                 "ret");
}

static uintptr_t CallTarget(uintptr_t site) {
    if (At<uint8_t>(site) != 0xE8) return 0;
    int32_t distance;
    std::memcpy(&distance, reinterpret_cast<const void*>(site + 1), sizeof distance);
    return site + 5 + distance;
}

template<std::size_t Size>
static void InstallInlineCall(uintptr_t site, void (*hook)()) {
    std::array<uint8_t, Size> patch{};
    patch.fill(0x90);
    patch[0] = 0xE8;
    const auto distance = reinterpret_cast<uintptr_t>(hook) - (site + 5);
    std::memcpy(patch.data() + 1, &distance, sizeof distance);
    WriteMem(site, patch.data(), patch.size());
}

static void Install() {
    if (installed) return;
    const struct { uintptr_t site, expected; void* target; } calls[] = {
        {0x7AB4E8, 0x56DD20, reinterpret_cast<void*>(&CopyOptions)},
        {0x61DC05, 0x5E30A0, reinterpret_cast<void*>(&ResetRoster)},
        {0x408F7D, 0x408E30, reinterpret_cast<void*>(&UpdateSkill)},
        {0x4169E4, 0x408E30, reinterpret_cast<void*>(&UpdateSkill)},
        {0x5E90B7, 0x41CB10, reinterpret_cast<void*>(&CreateRival)},
        {0x689967, 0x67C310, reinterpret_cast<void*>(&MatchRivalPerformance)},
        {0x428C0E, 0x414960, reinterpret_cast<void*>(&PreviewRacingLine)},
        {0x428C90, 0x4141D0, reinterpret_cast<void*>(&PlanCornerSpeed)},
    };
    for (const auto& call : calls) {
        if (CallTarget(call.site) != call.expected) {
            Log("Very Hard Quick Race: unsupported call at %08X", call.site);
            return;
        }
    }
    constexpr uint8_t shortcutCall[] = {0xFF, 0x92, 0xD0, 0x00, 0x00, 0x00};
    constexpr uintptr_t nitrousCall = 0x4291A0;
    constexpr uint8_t nativeNitrous[] = {0x8B, 0x44, 0x24, 0x24, 0x8B, 0x11, 0x50, 0xFF, 0x52, 0x20};
    constexpr uintptr_t steeringCall = 0x428FE0;
    constexpr uint8_t nativeSteering[] = {0x8B, 0x4E, 0x40, 0x8B, 0x11, 0x8D, 0x44,
                                          0x24, 0x54, 0x50, 0xFF, 0x52, 0x3C};
    if (At<uintptr_t>(VT_AISkill + 4) != 0x7AC0E0 || At<uintptr_t>(VT_AISkill + 12) != 0x7AC150 ||
        At<uintptr_t>(shortcutSkillSlot) != nativeShortcutSkill ||
        At<uintptr_t>(raceActionVtable + 0x1C) != 0x428720 ||
        At<uintptr_t>(0x8AA828 + driverClassSlot * sizeof(void*)) != 0x6880B0 ||
        std::memcmp(reinterpret_cast<const void*>(0x76FF92), shortcutCall, sizeof shortcutCall) != 0 ||
        std::memcmp(reinterpret_cast<const void*>(steeringCall), nativeSteering, sizeof nativeSteering) != 0 ||
        std::memcmp(reinterpret_cast<const void*>(nitrousCall), nativeNitrous, sizeof nativeNitrous) != 0) {
        Log("Very Hard Quick Race: unsupported difficulty or shortcut tables");
        return;
    }
    for (const auto& call : calls) {
        if (!PatchCall(call.site, call.target, call.expected) ||
            CallTarget(call.site) != reinterpret_cast<uintptr_t>(call.target)) return;
    }
    const auto act = reinterpret_cast<uintptr_t>(&Act);
    const auto draw = reinterpret_cast<uintptr_t>(&Draw);
    const auto shortcut = reinterpret_cast<uintptr_t>(&ShortcutSkill);
    WriteMem(VT_AISkill + 4, &act, sizeof act);
    WriteMem(VT_AISkill + 12, &draw, sizeof draw);
    WriteMem(shortcutSkillSlot, &shortcut, sizeof shortcut);
    InstallInlineCall<sizeof nativeNitrous>(nitrousCall, &DriveNitrous);
    InstallInlineCall<sizeof nativeSteering>(steeringCall, &DriveSteering);
    installed = At<uintptr_t>(VT_AISkill + 4) == act && At<uintptr_t>(VT_AISkill + 12) == draw &&
                At<uintptr_t>(shortcutSkillSlot) == shortcut &&
                CallTarget(steeringCall) == reinterpret_cast<uintptr_t>(&DriveSteering) &&
                CallTarget(nitrousCall) == reinterpret_cast<uintptr_t>(&DriveNitrous);
    if (installed) Log("Very Hard Quick Race installed");
}

} // namespace quick_race_difficulty

static void InstallQuickRaceDifficulty() {
    quick_race_difficulty::Install();
}

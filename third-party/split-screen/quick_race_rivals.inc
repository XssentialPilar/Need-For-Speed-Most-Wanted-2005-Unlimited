// Use the same three stock performance bars as the native car selector.
using StockPerformance = std::array<float, 3>;

struct RivalModel {
    uint32_t key;
    int type;
    const char* name;
    float distance;
    unsigned appearances;
};

constexpr int vehicleKeyOffset = 0x14;
constexpr int customizationOffset = 0x20;
constexpr int bodySlot = 23;
constexpr uint16_t missingPart = 0xffff;
constexpr uintptr_t presetList = 0x9B2BF4;
constexpr uintptr_t carPartDatabase = 0x9B26A8;
constexpr std::size_t profileCars = 200;
constexpr std::size_t presetCapacity = 320;

struct RaceRoster {
    std::array<RivalModel, profileCars + 1> models{};
    std::size_t size = 0;
    unsigned rivalNumber = 0;
    bool examined = false;
    unsigned raceNumber = 0;
};

RaceRoster roster;

static void FASTCALL ResetRoster(void* race, void*) {
    roster.size = 0;
    roster.rivalNumber = 0;
    roster.examined = false;
    ++roster.raceNumber;
    reinterpret_cast<WVoidFn>(0x5E30A0)(race);
}

static float LeagueDistance(const StockPerformance& player, const StockPerformance& rival) {
    constexpr StockPerformance acceptableGap{0.18f, 0.25f, 0.20f};
    float squared = 0.0f;
    for (std::size_t stat = 0; stat < player.size(); ++stat) {
        const float gap = std::fabs(player[stat] - rival[stat]) / acceptableGap[stat];
        if (!(gap <= 1.0001f)) return -1.0f;
        squared += gap * gap;
    }
    return squared / player.size() <= 0.55f ? squared : -1.0f;
}

static bool ReadStockPerformance(const void* attributes, StockPerformance& values) {
    using Read = bool(*)(const void*, float*);
    return attributes && reinterpret_cast<Read>(0x679660)(attributes, values.data()) &&
        std::all_of(values.begin(), values.end(), [](float stat) { return std::isfinite(stat); });
}

static bool OpponentEligible(void* attributes) {
    using Attribute = const uint8_t*(THISCALL*)(void*, uint32_t, int);
    const auto read = reinterpret_cast<Attribute>(0x454810);
    const auto* randomOpponent = read(attributes, 0x6DF0ABFE, 0);
    const auto* playerUsable = read(attributes, 0xF099B6AC, 0);
    return randomOpponent && *randomOpponent && playerUsable && *playerUsable;
}

static uint32_t PlayerBaseKey(void* vehicle, const uint8_t* attributes) {
    if (attributes[0x10] & 1)
        return reinterpret_cast<uint32_t(THISCALL*)(const void*)>(0x4546A0)(attributes);
    const auto key = reinterpret_cast<uint32_t(THISCALL*)(void*)>(
        (*static_cast<void***>(vehicle))[0x50 / 4]);
    return key(vehicle);
}

static int ModelType(const char* model) {
    if (!model || !*model) return -1;
    const auto hash = reinterpret_cast<uint32_t(*)(const char*)>(0x460BC0)(model);
    using Resolve = int(THISCALL*)(void*, uint32_t);
    const int type = reinterpret_cast<Resolve>(0x7398D0)(reinterpret_cast<void*>(carPartDatabase), hash);
    return type >= 0 && type < 84 ? type : -1;
}

static void BuildRoster() {
    int humanCount = 0;
    auto** players = LocalPlayers(&humanCount);
    if (!players || humanCount != 1 || !players[0]) return;
    using GetSimable = void*(THISCALL*)(void*);
    const auto getSim = reinterpret_cast<GetSimable>((*static_cast<void***>(players[0]))[1]);
    auto* vehicle = VehicleOfSimable(getSim(players[0]));
    if (!vehicle) return;

    using Instance = const uint8_t*(THISCALL*)(void*);
    using VehicleName = const char*(THISCALL*)(void*);
    auto** vtable = *static_cast<void***>(vehicle);
    const auto* playerAttributes = reinterpret_cast<Instance>(vtable[0x48 / 4])(vehicle);
    StockPerformance player{};
    if (!ReadStockPerformance(playerAttributes, player)) return;
    const auto playerKey = PlayerBaseKey(vehicle, playerAttributes);
    if (!playerKey) return;
    roster.examined = true;

    auto* profile = At<uint8_t*>(*G::pFEDatabase, 0x10);
    for (std::size_t i = 0; profile && i < profileCars; ++i) {
        auto* record = profile + 0x414 + i * 0x14;
        const auto key = At<uint32_t>(record, 8);
        if (!key || key == playerKey || At<uint32_t>(record, 0) == 0xffffffffu) continue;
        if (std::any_of(roster.models.begin(), roster.models.begin() + roster.size,
                        [key](const RivalModel& model) { return key == model.key; })) continue;

        alignas(4) uint8_t attributes[0x14]{};
        using Find = void*(THISCALL*)(void*, uint32_t, int, int);
        reinterpret_cast<Find>(0x4E4EA0)(attributes, key, 0, 0);
        StockPerformance values{};
        if (At<void*>(attributes, 4) && OpponentEligible(attributes) &&
            ReadStockPerformance(attributes, values)) {
            const float distance = LeagueDistance(player, values);
            if (distance >= 0.0f) {
                const auto* name = reinterpret_cast<VehicleName>(0x581BF0)(record);
                const auto type = ModelType(name);
                if (type >= 0) roster.models[roster.size++] = {key, type, name, distance, 0};
            }
        }
        reinterpret_cast<WVoidFn>(0x45A430)(attributes);
    }
    std::sort(roster.models.begin(), roster.models.begin() + roster.size,
              [](const RivalModel& a, const RivalModel& b) {
                  return a.distance != b.distance ? a.distance < b.distance : a.key < b.key;
              });

    // A rare model with few peers can still race comparable builds of its own
    // model. Give two different models priority when there are suitable peers.
    const auto* name = reinterpret_cast<VehicleName>(vtable[0x4c / 4])(vehicle);
    const auto type = ModelType(name);
    if (type >= 0 && roster.size < 3)
        roster.models[roster.size++] = {playerKey, type, name, 0.0f, 0};
    Log("Very Hard Quick Race: league for %s (%.3f/%.3f/%.3f), %u compatible models",
        name ? name : "unknown", player[0], player[1], player[2], static_cast<unsigned>(roster.size));
}

struct RivalCustomization {
    alignas(4) uint8_t record[0x198]{};

    uint16_t Part(int slot) const {
        return *reinterpret_cast<const uint16_t*>(record + slot * sizeof(uint16_t));
    }
};

struct PresetChoice {
    const uint8_t* entry;
    int style;
};

static int PresetStyle(const uint8_t* preset) {
    const auto* name = reinterpret_cast<const char*>(preset + 0x28);
    if (!std::memcmp(name, "BL", 2) && name[2] >= '0' && name[2] <= '9') return 3;
    if (!std::memcmp(name, "CS_CAR_", 7)) return 2;
    if (!std::memcmp(name, "CE_", 3) || std::strstr(name, "_ROG")) return 1;
    return 0;
}

static bool LoadRivalPreset(const RivalModel& model, RivalCustomization& customization, const char*& finish) {
    std::array<PresetChoice, presetCapacity> matching{};
    std::size_t count = 0;
    auto* preset = At<uint8_t*>(presetList);
    for (std::size_t i = 0; preset && reinterpret_cast<uintptr_t>(preset) != presetList && i < presetCapacity;
         ++i, preset = At<uint8_t*>(preset, 0)) {
        if (At<uint32_t>(preset, 0x50) != model.key ||
            _strnicmp(reinterpret_cast<const char*>(preset + 8), model.name, 32)) continue;
        const int style = PresetStyle(preset);
        if (style) matching[count++] = {preset, style};
    }
    std::sort(matching.begin(), matching.begin() + count, [](const PresetChoice& a, const PresetChoice& b) {
        if (a.style != b.style) return a.style > b.style;
        return std::memcmp(a.entry + 0x28, b.entry + 0x28, 32) < 0;
    });
    using FromPreset = void(THISCALL*)(void*, const void*);
    for (std::size_t i = 0; i < count; ++i) {
        const auto* entry = matching[(model.appearances + i) % count].entry;
        reinterpret_cast<WVoidFn>(0x581C20)(customization.record);
        reinterpret_cast<FromPreset>(0x56F340)(customization.record, entry);
        if (customization.Part(bodySlot) != missingPart) {
            finish = reinterpret_cast<const char*>(entry + 0x28);
            return true;
        }
    }
    return false;
}

static bool BuildRivalFinish(const RivalModel& model, RivalCustomization& customization, unsigned rival,
                             const char*& finish) {
    if (LoadRivalPreset(model, customization, finish)) return true;

    // Cars with no authored build retain their own stock body and use safe
    // bolt-ons. RideInfo chooses parts from this model's native part catalog.
    alignas(4) uint8_t ride[0x310]{};
    using InitRide = void(THISCALL*)(void*, int, int, int, int);
    using RandomPart = void(THISCALL*)(void*, int, int);
    using FromRide = void(THISCALL*)(void*, const void*);
    reinterpret_cast<InitRide>(0x739A70)(ride, model.type, 2, 0, 0);
    reinterpret_cast<WVoidFn>(0x7594A0)(ride);
    const auto equip = reinterpret_cast<RandomPart>(0x7596E0);
    equip(ride, 0x2c, -1); // Spoiler.
    equip(ride, 0x42, -1); // Wheel style.
    reinterpret_cast<WVoidFn>(0x581C20)(customization.record);
    reinterpret_cast<FromRide>(0x56F2F0)(customization.record, ride);

    // Select coordinated, authored base-paint colors without rolling random
    // vinyl layers. Confirm each paint against the active part database.
    constexpr uint32_t paintColors[]{0xC7F288F8, 0xC7F2884D, 0xC7F2884E, 0xB8BCBEA9};
    using FindPart = void*(THISCALL*)(void*, int, int, uint32_t, int, int);
    using PartId = uint16_t(THISCALL*)(void*, void*);
    auto* parts = reinterpret_cast<void*>(carPartDatabase);
    auto* paint = reinterpret_cast<FindPart>(0x747C40)(parts, model.type, 0x4c,
        paintColors[rival % std::size(paintColors)], 0, -1);
    if (paint) At<uint16_t>(customization.record, 0x4c * 2) =
        reinterpret_cast<PartId>(0x747BB0)(parts, paint);
    finish = "native stock body + wheels/wing/paint";
    return customization.Part(bodySlot) != missingPart;
}

static RivalModel* ChooseRival(RivalCustomization& customization, const char*& finish) {
    if (!roster.examined) BuildRoster();
    for (std::size_t i = 0; i < roster.size; ++i) {
        auto& model = roster.models[i];
        if (model.appearances <= roster.rivalNumber / roster.size &&
            BuildRivalFinish(model, customization, roster.rivalNumber, finish)) return &model;
    }
    for (std::size_t i = 0; i < roster.size; ++i) {
        auto& model = roster.models[i];
        if (BuildRivalFinish(model, customization, roster.rivalNumber, finish)) return &model;
    }
    return nullptr;
}

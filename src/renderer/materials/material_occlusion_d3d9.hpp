#pragma once

#include <array>
#include <cstdint>
#include <algorithm>
#include <d3d9.h>
#include <vector>

namespace material_occlusion {

inline constexpr DWORD sampler = 15;
inline constexpr DWORD environmentConstant = 223;
inline constexpr DWORD sunSampler = 14;
inline constexpr DWORD sunConstant = 222;

// The three audited auxiliary passes share one PS 3.0 body. The first light
// also initializes normal, eye and attenuation temporaries for the other five.
// Keep that setup and skip each subsequent inactive block on the GPU.
inline bool BranchLocalLights(const DWORD* code,size_t words,std::vector<DWORD>& output) {
    if (!code || words<607 || code[0]!=0xffff0300 || code[words-1]!=D3DSIO_END) return false;
    size_t end=words-1;
    while(end>606 && code[end-1]==D3DSIO_NOP) --end;
    const auto* body=code+end-605;
    if (body[0]!=0x03000002 || body[1]!=0x80010000) return false;
    std::uint64_t hash=14695981039346656037ULL;
    for(unsigned i=0;i<605;++i) for(unsigned shift=0;shift<32;shift+=8)
        hash=(hash^((body[i]>>shift)&255u))*1099511628211ULL;
    if (hash!=0xa00929df984d400cULL) return false;
    output.assign(code,body+120);
    for(unsigned i=0;i<5;++i) {
        // if_ne c[25+i].x, -c[25+i].x (one constant read port)
        output.insert(output.end(),{0x02050029,0xa0000019u+i,0xa1000019u+i});
        output.insert(output.end(),body+120+93*i,body+213+93*i);
        if (i==4) output.insert(output.end(),{0x0000002a,0x02000001,0x80070000,0x80e40002});
        output.push_back(0x0000002b);
    }
    output.insert(output.end(),body+585,code+end+1);
    return true;
}

enum class SunTerm { None, DirectInput, DirectRgb, DirectWeight };

#include "../lighting/solar_receiver.inc"
#include "../lighting/vehicle_light.inc"
inline constexpr unsigned lampStart=160, lampRegisters=10;

// Each sequence identifies an audited indirect-light term in a legacy shader.
// Match the executable tail so the existing shadow-filter rewrite can still run.
inline constexpr DWORD normalLow[]{
    0x03020042,0x800f0000,0x90e40000,0xa0e40800,
    0x03000005,0x80070001,0x80e40000,0xa0e40001,
    0x04000004,0x80070000,0x90e40001,0x80e40000,0x80e40001,
    0x02000001,0x80080800,0x80ff0000,
    0x03000005,0x80070800,0x80e40000,0xa0000000
};
inline constexpr DWORD normalShadow[]{
    0x03020042,0x800f0002,0x80e40003,0xa0e40800,
    0x03000005,0x800e0000,0x80ff0000,0x80900002,
    0x04000004,0x800e0000,0x80e40000,0xa0900001,0x80900001,
    0x03000005,0x80070001,0x80e40002,0x90e40000,
    0x04000004,0x80070000,0x80f90000,0x80000000,0x80e40001,
    0x03000005,0x80070000,0x80e40000,0xa0000004,
    0x02000001,0x80070001,0x90e40001,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40002,
    0x02000001,0x80080800,0x80ff0002
};
inline constexpr DWORD worldShadow[]{
    0x02000001,0x80070001,0x90e40000,
    0x04000004,0x80070000,0x80000000,0x90e40003,0x80e40001,
    0x03000002,0x80070000,0x80e40000,0x90e40006,
    0x03020042,0x800f0001,0x90e40001,0xa0e40800,
    0x03000005,0x80070000,0x80e40000,0x80e40001,
    0x03000005,0x80080800,0x80ff0001,0x90ff0000,
    0x03000005,0x80070000,0x80e40000,0xa0000000,
    0x02000001,0x80070001,0x90e40005,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40004
};
inline constexpr DWORD worldReflect[]{
    0x03000005,0x80070001,0x80e40001,0xa0e40001,
    0x04000004,0x80070000,0x80e40000,0x90ff0000,0x80e40001,
    0x03000005,0x80070800,0x80e40000,0xa0000000,
    0x02000001,0x80080800,0xa0000002
};
// High-quality road paths sample the normal and diffuse at the same biased UV.
// The vertex ambient color is separate from sunlight, specular and reflection.
inline constexpr DWORD worldReflectHigh[]{
    0x03020042,0x800f0003,0x80e40003,0xa0e40800,
    0x03000005,0x800e0000,0x80e40000,0x80900002,
    0x04000004,0x800e0000,0x80900001,0x80900003,0x80e40000,
    0x03000005,0x80070001,0x80e40003,0x90e40000,
    0x04000004,0x80070000,0x80f90000,0x80000000,0x80e40001,
    0x03000005,0x80070000,0x80e40000,0xa0000000,
    0x02000001,0x80070001,0x90e40001,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40006,
    0x02000001,0x80080800,0xa000000a
};
inline constexpr DWORD worldReflectWater[]{
    0x03020042,0x800f0003,0x80e40003,0xa0e40800,
    0x03000005,0x800e0000,0x80e40000,0x80900002,
    0x04000004,0x800e0000,0x80900001,0x80900003,0x80e40000,
    0x03000005,0x80070001,0x80e40003,0x90e40000,
    0x04000004,0x80070000,0x80f90000,0x80000000,0x80e40001,
    0x03000005,0x80030001,0xa000000b,0x90ee0002,
    0x03000042,0x800f0001,0x80e40001,0xa0e40804,
    0x03000042,0x800f0003,0x90ee0002,0xa0e40804,
    0x03000002,0x80070001,0x80e40001,0x80e40003,
    0x03000005,0x80070001,0x80e40001,0xa0000002,
    0x04000004,0x800f0003,0x80000001,0xa055000b,0x90e40003,
    0x03010042,0x800f0003,0x80e40003,0xa0e40803,
    0x04000004,0x800b0001,0x80550001,0xa0aa000b,0x80a40003,
    0x04000004,0x80070001,0x80aa0001,0xa1aa000b,0x80f40001,
    0x02000001,0x80030003,0xa0e4000c,
    0x04000004,0x80080000,0xa0000002,0x81000003,0x80550003,
    0x03000005,0x80070001,0x80ff0000,0x80e40001,
    0x03000005,0x80080000,0xa0000001,0x90ff0000,
    0x03000005,0x80070001,0x80ff0000,0x80e40001,
    0x04000004,0x80070000,0x80e40001,0x80000002,0x80e40000,
    0x03000005,0x80070000,0x80e40000,0xa0000000,
    0x02000001,0x80070001,0x90e40001,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40007,
    0x02000001,0x80080800,0xa055000c
};
// These vehicle techniques expose the environment reflection as a separate term.
inline constexpr DWORD carReflect[]{
    0x03000042,0x802f0002,0x90e40003,0xa0e40800,
    0x03000005,0x80270002,0x80e40002,0x90e40000,
    0x03000005,0x80280800,0x80ff0002,0x90ff0000,
    0x04000004,0x80270800,0x80e40002,0x80e40001,0x80e40000
};
inline constexpr DWORD carReflectVolume[]{
    0x03000042,0x802f0001,0x90e40002,0xa0e40802,
    0x03000005,0x80270003,0x80e40001,0x80ff0001,
    0x04000004,0x80270001,0x80e40003,0xa000000d,0x80e40001,
    0x03000005,0x80270001,0x80e40001,0x90ff0001,
    0x03000005,0x80270001,0x80e40001,0x90ff0000,
    0x04000004,0x80270800,0x80f90000,0x80e40002,0x80e40001
};
inline constexpr DWORD carNormalLow[]{
    0x03000042,0x802f0000,0x90e40002,0xa0e40801,
    0x03000005,0x80270000,0x80e40000,0x90ff0001,
    0x03000042,0x802f0001,0x90e40003,0xa0e40800,
    0x02000001,0x80270002,0x90e40000,
    0x04000004,0x80270001,0x80e40002,0x80e40001,0x90e40001,
    0x03000005,0x80280800,0x80ff0001,0x90ff0000,
    0x04000004,0x80270800,0x90ff0000,0x80e40000,0x80e40001
};
inline constexpr DWORD carNormalReflect[]{
    0x03000042,0x802f0001,0x80e40001,0xa0e40803,
    0x03000002,0x80270001,0x80e40001,0x80e40001,
    0x02000001,0x80070003,0xa0e40006,
    0x04000004,0x80070003,0x90ff0001,0x80e40003,0xa0e40005,
    0x03000005,0x80270001,0x80e40001,0x80e40003,
    0x03000005,0x80270001,0x80e40001,0x90ff0000,
    0x03000005,0x80270001,0x80e40001,0x90ff0002,
    0x04000004,0x80270800,0x80e40000,0x80e40002,0x80e40001
};
// The low-cost and soft-shadow presets use alternate register layouts.
inline constexpr DWORD roadLowReflection[]{
    0x03020042,0x800f0002,0x80e40002,0xa0e40800,
    0x03000005,0x800e0000,0x80e40000,0x80900001,
    0x04000004,0x800e0000,0x80900005,0x80900002,0x80e40000,
    0x03000005,0x800e0001,0x80900002,0x90900000,
    0x04000004,0x80070000,0x80f90000,0x80000000,0x80f90001,
    0x03000005,0x80060001,0xa0000009,0x90f80002,
    0x03000042,0x800f0002,0x80e90001,0xa0e40804,
    0x03000042,0x800f0003,0x90ee0002,0xa0e40804,
    0x03000002,0x800e0001,0x80900002,0x80900003,
    0x03000005,0x800e0001,0x80e40001,0xa0000002,
    0x04000004,0x800f0002,0x80550001,0xa0550009,0x90e40003,
    0x03010042,0x800f0002,0x80e40002,0xa0e40803,
    0x04000004,0x80070002,0x80aa0001,0xa0aa0009,0x80e40002,
    0x04000004,0x800e0001,0x80ff0001,0xa1aa0009,0x80900002,
    0x02000001,0x80030002,0xa0e40008,
    0x04000004,0x80080000,0xa0000002,0x81000002,0x80550002,
    0x03000005,0x800e0001,0x80ff0000,0x80e40001,
    0x03000005,0x80080000,0xa0000001,0x90ff0000,
    0x03000005,0x800e0001,0x80ff0000,0x80e40001,
    0x04000004,0x80070000,0x80f90001,0x80000001,0x80e40000,
    0x03000005,0x80070000,0x80e40000,0xa0000000,
    0x02000001,0x80070001,0x90e40001,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40007,
    0x02000001,0x80080800,0xa0550008,
};
inline constexpr DWORD roadLowDry[]{
    0x03020042,0x800f0002,0x80e40002,0xa0e40800,
    0x03000005,0x800e0000,0x80e40000,0x80900001,
    0x04000004,0x800e0000,0x80900005,0x80900002,0x80e40000,
    0x03000005,0x80070001,0x80e40002,0x90e40000,
    0x04000004,0x80070000,0x80f90000,0x80000000,0x80e40001,
    0x03000005,0x80070000,0x80e40000,0xa0000000,
    0x02000001,0x80070001,0x90e40001,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40006,
    0x02000001,0x80080800,0xa0000006,
};
inline constexpr DWORD normalLowCost[]{
    0x03020042,0x800f0001,0x80e40001,0xa0e40800,
    0x03000005,0x800e0000,0x80ff0000,0x80900001,
    0x04000004,0x800e0000,0x80e40000,0xa0900001,0x80900002,
    0x03000005,0x80070001,0x80e40001,0x90e40000,
    0x04000004,0x80070000,0x80f90000,0x80000000,0x80e40001,
    0x03000005,0x80070000,0x80e40000,0xa0000004,
    0x02000001,0x80070001,0x90e40001,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40002,
    0x02000001,0x80080800,0x80ff0001,
};
inline constexpr DWORD roadSoftReflection[]{
    0x03020042,0x800f0002,0x80e40002,0xa0e40800,
    0x03000005,0x800e0000,0x80e40000,0x80900001,
    0x04000004,0x800e0000,0x80900006,0x80900002,0x80e40000,
    0x03000005,0x800e0001,0x80900002,0x90900000,
    0x04000004,0x80070000,0x80f90000,0x80000000,0x80f90001,
    0x03000005,0x80060001,0xa000000d,0x90f80002,
    0x03000042,0x800f0002,0x80e90001,0xa0e40804,
    0x03000042,0x800f0004,0x90ee0002,0xa0e40804,
    0x03000002,0x800e0001,0x80900002,0x80900004,
    0x03000005,0x800e0001,0x80e40001,0xa0000002,
    0x04000004,0x800f0002,0x80550001,0xa055000d,0x90e40003,
    0x03010042,0x800f0002,0x80e40002,0xa0e40803,
    0x04000004,0x80070002,0x80aa0001,0xa0aa000d,0x80e40002,
    0x04000004,0x800e0001,0x80ff0001,0xa1aa000d,0x80900002,
    0x04000004,0x80080000,0xa0000002,0x81000003,0x80550003,
    0x03000005,0x800e0001,0x80ff0000,0x80e40001,
    0x03000005,0x80080000,0xa0000001,0x90ff0000,
    0x03000005,0x800e0001,0x80ff0000,0x80e40001,
    0x04000004,0x80070000,0x80f90001,0x80000001,0x80e40000,
    0x03000005,0x80070000,0x80e40000,0xa0000000,
    0x02000001,0x80070001,0x90e40001,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40007,
    0x02000001,0x80080800,0xa055000b,
};
inline constexpr DWORD roadSoftDry[]{
    0x03020042,0x800f0002,0x80e40002,0xa0e40800,
    0x03000005,0x800e0000,0x80e40000,0x80900001,
    0x04000004,0x800e0000,0x80900005,0x80900002,0x80e40000,
    0x03000005,0x80070001,0x80e40002,0x90e40000,
    0x04000004,0x80070000,0x80f90000,0x80000000,0x80e40001,
    0x03000005,0x80070000,0x80e40000,0xa0000000,
    0x02000001,0x80070001,0x90e40001,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40006,
    0x02000001,0x80080800,0xa000000a,
};
inline constexpr DWORD normalSoft[]{
    0x03020042,0x800f0003,0x80e40001,0xa0e40800,
    0x03020042,0x800f0001,0x80e40001,0xa0e40802,
    0x03000020,0x80080001,0x80000000,0xa0000003,
    0x03000008,0x80010000,0x90e40006,0xa0e40000,
    0x03000005,0x80110000,0x80000000,0xa055000b,
    0x03000005,0x80070002,0x80ff0002,0x80e40003,
    0x03000005,0x80070004,0x80ff0001,0xa0e40002,
    0x03000005,0x80070001,0x80e40001,0x80e40004,
    0x04000004,0x80070001,0x80e40002,0xa0e40001,0x80e40001,
    0x03000005,0x80010000,0x80ff0000,0x80000000,
    0x03000005,0x800e0000,0x80900003,0x90900000,
    0x04000004,0x80070000,0x80e40001,0x80000000,0x80f90000,
    0x03000005,0x80070000,0x80e40000,0xa0000004,
    0x02000001,0x80070001,0x90e40001,
    0x04000004,0x80070800,0x80e40000,0x80e40001,0x90e40002,
    0x02000001,0x80080800,0x80ff0003,
};

struct Recipe {
    const DWORD* suffix;
    size_t count, blendAt;
    DWORD uv, lightingRegister = 1, sample = 0x03020042;
    bool usesNormal = false;
    bool sampleAtStart = false;
    bool carEnvironment = false;
    SunTerm sunlight = SunTerm::None;
    size_t reflectionAt = 0;
    DWORD ambientWriteMask = 7;
    DWORD reflectionWeight = 2;
};
inline constexpr Recipe recipes[]{
    {roadLowReflection, std::size(roadLowReflection), 17, 0x80e40002, 1, 0x03020042, true, true, false,
     SunTerm::DirectWeight, 81, 14, 1},
    {roadLowDry, std::size(roadLowDry), 17, 0x80e40002, 1, 0x03020042, true, true, false,
     SunTerm::DirectWeight, 0, 7, 2},
    {normalLowCost, std::size(normalLowCost), 17, 0x80e40001, 1, 0x03020042, true, true, false,
     SunTerm::DirectWeight, 0, 7, 2},
    {roadSoftReflection, std::size(roadSoftReflection), 17, 0x80e40002, 1, 0x03020042, true, true, false,
     SunTerm::DirectWeight, 78, 14, 1},
    {roadSoftDry, std::size(roadSoftDry), 17, 0x80e40002, 1, 0x03020042, true, true, false,
     SunTerm::DirectWeight, 0, 7, 2},
    {normalSoft, std::size(normalSoft), 45, 0x80e40001, 0, 0x03020042, true, true, false,
     SunTerm::DirectWeight, 0, 14, 2},
    {normalLow, std::size(normalLow), 8, 0x90e40000, 1, 0x03020042, false, false, false, SunTerm::DirectInput},
    {normalShadow, std::size(normalShadow), 17, 0x80e40003, 1, 0x03020042, true, false, false, SunTerm::DirectWeight},
    {worldShadow, std::size(worldShadow), 3, 0x90e40001, 1, 0x03020042, false, false, false, SunTerm::DirectWeight},
    {worldReflect, std::size(worldReflect), 4, 0x90e40001, 1, 0x03020042, false, false, false, SunTerm::DirectRgb},
    {worldReflectHigh, std::size(worldReflectHigh), 17, 0x80e40003, 1, 0x03020042, true, true, false, SunTerm::DirectWeight},
    {worldReflectWater, std::size(worldReflectWater), 17, 0x80e40003, 1, 0x03020042, true, true, false, SunTerm::DirectWeight, 81},
    {carReflect, std::size(carReflect), std::size(carReflect) - 5, 0x90e40003, 0, 0x03000042, false, false, true},
    {carReflectVolume, std::size(carReflectVolume), std::size(carReflectVolume) - 5, 0x90e40003, 1, 0x03000042, false, false, true},
    {carNormalLow, std::size(carNormalLow), std::size(carNormalLow) - 5, 0x90e40003, 0, 0x03000042, false, false, true},
    {carNormalReflect, std::size(carNormalReflect), std::size(carNormalReflect) - 5, 0x90e40003, 1, 0x03000042, true, false, true}
};

inline bool BuildVariant(const DWORD* program, size_t words, std::vector<DWORD>& variant,
                         bool* usesNormal = nullptr, bool material = true, bool environment = false, bool sun = false) {
    if (!program || words < 20 || program[0] != 0xffff0300 || program[words - 1] != D3DSIO_END)
        return false;
    size_t tail = words - 1;
    while (tail > 1 && program[tail - 1] == D3DSIO_NOP) --tail;
    const auto recipe = std::find_if(std::begin(recipes), std::end(recipes), [&](const Recipe& match) {
        return match.count < tail && std::equal(match.suffix, match.suffix + match.count, program + tail - match.count);
    });
    if (recipe == std::end(recipes) || (environment && !recipe->carEnvironment) ||
        (sun && recipe->sunlight == SunTerm::None && !recipe->carEnvironment) ||
        (!material && !environment && !sun)) return false;
    const bool vehicleSun = sun && recipe->carEnvironment;
    const bool volume = vehicleSun && recipe->suffix == carReflectVolume;
    const bool normalReflect = vehicleSun && recipe->suffix == carNormalReflect;
    constexpr DWORD volumeBlend[]{0x04000004,0x802e0000,0x90900000,0x80900001,0x80e40000};
    constexpr DWORD normalSpecular[]{0x03000005,0x80270000,0x80e40000,0x90ff0002};
    constexpr DWORD normalBlend[]{0x04000004,0x80270001,0x80ff0001,0x80e40003,0x80e40001};
    size_t baseEnd = 0;
    DWORD baseRegister = 0;
    size_t volumeAt = 0, specularAt = 0, diffuseAt = 0;

    // Locate the declaration boundary and reject either reserved register if it is already in use.
    size_t body = 0;
    for (size_t at = 1; at < tail;) {
        const DWORD instruction = program[at];
        const DWORD opcode = instruction & D3DSI_OPCODE_MASK;
        const size_t arguments = opcode == D3DSIO_COMMENT ? (instruction >> 16) & 0x7fff :
                                 (instruction >> D3DSI_INSTLENGTH_SHIFT) & 15;
        if (arguments >= tail - at) return false;
        if ((environment || vehicleSun) && opcode != D3DSIO_COMMENT) {
            const DWORD reserved = 0xa0000000 | environmentConstant;
            for (size_t i = 1; i <= arguments; ++i)
                if ((program[at+i] & 0xf0001fff) == reserved) return false;
        }
        if (sun && opcode != D3DSIO_COMMENT) {
            for (size_t i = 1; i <= arguments; ++i) {
                const DWORD reg = program[at + i] & 0xf0001fff;
                if (reg == 0x90000009 || reg == 0xa000080e || reg == 0x8000001e ||
                    reg == 0xa00000de || (reg >= 0x80000010 && reg <= 0x8000001b) ||
                    (reg >= 0xa00000c0 && reg <= 0xa00000d7) ||
                    ((!material || vehicleSun) && reg == 0x8000001d) ||
                    (vehicleSun && (reg == 0x8000001f || reg == 0x8000001c ||
                        reg == 0x8000000e || reg == 0x8000000f ||
                        (reg >= 0xa0000090 && reg < 0xa00000aa)))) return false;
            }
            if (opcode == D3DSIO_DCL && arguments == 2 && (program[at + 1] & 0x800f000f) == 0x80080005)
                return false;
        }
        if (opcode == D3DSIO_DCL) {
            if (material && arguments == 2 && (program[at + 2] & 0xf0001fff) == 0xa000080f) return false;
        } else if (opcode != D3DSIO_COMMENT && opcode != D3DSIO_DEF &&
                   opcode != D3DSIO_DEFB && opcode != D3DSIO_DEFI) {
            if (!body) body = at;
            if (vehicleSun && opcode==D3DSIO_TEX && arguments==3 && program[at+2]==0x90e40003 &&
                program[at+3]==0xa0e40800 && (program[at+1]&0xf0071800)==0x80070000) {
                if(baseEnd) return false;
                baseEnd=at+4;
                baseRegister=program[at+1]&0x7ff;
            }
            if (volume && arguments + 1 == std::size(volumeBlend) &&
                std::equal(std::begin(volumeBlend), std::end(volumeBlend), program + at))
                volumeAt = at;
            if (normalReflect && arguments + 1 == std::size(normalSpecular) &&
                std::equal(std::begin(normalSpecular), std::end(normalSpecular), program + at))
                specularAt = at + std::size(normalSpecular);
            if (normalReflect && arguments + 1 == std::size(normalBlend) &&
                std::equal(std::begin(normalBlend), std::end(normalBlend), program + at))
                diffuseAt = at;
            for (size_t i = 1; i <= arguments; ++i)
                if (material && ((program[at + i] & 0xf0001fff) == 0x8000001d ||
                    (recipe->reflectionAt && (program[at + i] & 0xf0001fff) == 0x8000001c))) return false;
        }
        at += arguments + 1;
    }
    const size_t suffix = tail - recipe->count;
    const size_t blend = suffix + recipe->blendAt;
    const size_t sample = recipe->sampleAtStart ? suffix : blend;
    if (vehicleSun && (!baseEnd || baseEnd>blend || baseRegister>=14 || blend+5!=tail ||
                       program[blend]!=0x04000004 || program[blend+1]!=0x80270800)) return false;
    if (!body || (material && sample < body) || (volume && (!volumeAt || volumeAt >= sample)) ||
        (normalReflect && (!specularAt || !diffuseAt || specularAt >= diffuseAt || diffuseAt >= sample))) return false;
    variant.clear();
    variant.reserve(tail + 80);
    const auto emit = [&](std::initializer_list<DWORD> words) { variant.insert(variant.end(), words); };
    variant.insert(variant.end(), program, program + body);
    if (material) emit({0x0200001f, 0x90000000, 0xa00f080f}); // dcl_2d s15
    if (sun) {
        variant.insert(variant.end(), std::begin(solarDefinitions), std::end(solarDefinitions));
        emit({0x0200001f,0x80080005,0x900f0009, 0x0200001f,0x90000000,0xa00f080e});
    }
    if(vehicleSun) {
        variant.insert(variant.end(),std::begin(vehicleDefinitions),std::end(vehicleDefinitions));
        // Both low-detail techniques omit the normal already exported by their vertex shaders.
        if(!volume && !normalReflect) emit({0x0200001f,0x80040005,0x90070006});
    }
    size_t cursor = body;
    const auto copyTo = [&](size_t end) {
        if(vehicleSun && cursor<baseEnd && baseEnd<=end) {
            variant.insert(variant.end(),program+cursor,program+baseEnd);
            emit({0x02000001,0x8007000f,0x80e40000|baseRegister});
            cursor=baseEnd;
        }
        variant.insert(variant.end(), program + cursor, program + end);
        cursor = end;
    };
    if (sun) variant.insert(variant.end(), std::begin(solarVisibility), std::end(solarVisibility));
    if (vehicleSun) {
        // Direct solar visibility and the sky probe shape the mixed diffuse and environment terms.
        emit({0x04000012,0x8001001f,0x8000001e,0xa0aa00df,0xa05500df,
              0x03000005,0x8002001f,0x8055001e,0xa00000df});
        if (volume) {
            copyTo(volumeAt);
            emit({0x03000005,0x800e0000,0x80e40000,0x8000001e,
                  0x03000005,0x80070001,0x80e40001,0x8000001f});
        } else if (normalReflect) {
            copyTo(specularAt);
            emit({0x03000005,0x80070000,0x80e40000,0x8000001e});
            copyTo(diffuseAt);
            // Keep the second local light in r1. Apply visibility to the primary color in r3.
            emit({0x03000005,0x80070003,0x80e40003,0x8000001f});
        } else if (recipe->suffix == carNormalLow) {
            // The low normal-map shader adds a vertex specular term in this MAD.
            copyTo(suffix + 15);
            emit({0x03000005,0x80070002,0x80e40002,0x8000001f,
                  0x03000005,0x8007001d,0x90e40001,0x8000001e});
            copyTo(suffix + 20);
            variant.back() = 0x80e4001d;
        }
    }
    copyTo(sample);
    if (material) emit({recipe->sample, 0x800f001d, recipe->uv, 0xa0e4080f});
    if (material && sun && !vehicleSun)
        emit({0x03000002,0x80010010,0x80ff001e,0x8100001d,
              0x04000004,0x8001001d,0x80000010,0x80aa001e,0x8000001d}); // Fade only fine material AO.
    variant.insert(variant.end(), program + sample, program + blend);
    const DWORD ambientDst = 0x80000000 | (recipe->ambientWriteMask << 16) | recipe->lightingRegister;
    const DWORD ambientSrc = 0x80e40000 | recipe->lightingRegister;
    if (material) emit({0x03000005,ambientDst,ambientSrc,0x8000001d});
    if (material && recipe->reflectionAt) emit({0x02000001,0x8001001c,0x8000001d}); // Save AO through the reflection code.
    if (environment && !vehicleSun) emit({0x03000005, 0x80070000 | recipe->lightingRegister,
                           0x80e40000 | recipe->lightingRegister, 0xa0000000 | environmentConstant});
    if (vehicleSun) {
        emit({0x03000005,ambientDst,ambientSrc,0x8055001f});
        if (recipe->suffix == carReflect)
            emit({0x03000005,0x80070002,0x80e40002,0x8000001f});
    } else if (sun) {
        // The receiver-plane filtered map returns solar and ambient visibility.
        emit({0x03000005,ambientDst,ambientSrc,0x8055001e});
        switch (recipe->sunlight) {
            case SunTerm::DirectInput: emit({0x03000005,0x8007001d,0x90e40001,0x8000001e}); break;
            case SunTerm::DirectRgb: emit({0x03000005,0x80070000,0x80e40000,0x8000001e}); break;
            case SunTerm::DirectWeight: emit({0x03000005,0x80010000,0x80000000,0x8000001e}); break;
            default: break;
        }
    }
    const size_t reflection = recipe->reflectionAt ? suffix + recipe->reflectionAt : tail;
    const size_t copied = variant.size();
    variant.insert(variant.end(), program + blend, program + reflection);
    if(vehicleSun) {
        // Preserve the stock alpha and apply artificial light independently
        // of direct sunlight. Keep the material contact term on the new lobe.
        variant[copied+1]=0x8027000e;
        variant.insert(variant.end(),std::begin(vehicleLighting),std::end(vehicleLighting));
        if(material) {
            emit({0x03000005,0x8007001c,0x80e4001c,0x8000001d});
        }
        emit({0x04000004,0x80270800,0x80e4001c,0x90ff0000,0x80e4000e});
    }
    if (sun && recipe->sunlight == SunTerm::DirectInput) variant[copied + 2] = 0x80e4001d;
    if (reflection != tail) {
        // The road's environment layer is added after diffuse sunlight and is otherwise unshadowed.
        const DWORD reflectionDst = 0x80010000 | recipe->reflectionWeight;
        const DWORD reflectionSrc = 0x80000000 | recipe->reflectionWeight;
        if (material) emit({0x03000005,reflectionDst,reflectionSrc,0x8000001c});
        if (sun) emit({0x03000005,reflectionDst,reflectionSrc,0x8000001e});
        variant.insert(variant.end(), program + reflection, program + tail);
    }
    variant.push_back(D3DSIO_END);
    if (usesNormal) *usesNormal = recipe->usesNormal;
    return true;
}

} // namespace material_occlusion

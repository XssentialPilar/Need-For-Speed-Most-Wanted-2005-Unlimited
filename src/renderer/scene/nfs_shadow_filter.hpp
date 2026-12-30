#pragma once

namespace unlimited_shadow_filter {

// Shader offsets are DWORD indices into the exact validated ps_3_0 program.
// U360 and U36T share these comparison shaders. The car effects are also
// shared by U36S. Other depth paths retain their original shader bytecode.
struct ComparisonShader {
    DWORD fingerprint;
    unsigned words, constant, temporary, definitions, scaleX, scaleY, invertedGroups;
    std::array<unsigned, 9> rounding;
    std::array<unsigned, 3> comparisons;
};

constexpr ComparisonShader comparisonShaders[]{
    {0x9d6731b6, 703, 8, 11, 156, 222, 225, 0, {265, 299, 346, 380, 445, 497, 531, 573, 624}, {401, 580, 631}}, // car
    {0xed3e15ae, 904, 14, 11, 216, 303, 306, 0, {346, 380, 427, 461, 526, 578, 612, 654, 705}, {482, 661, 712}}, // car
    {0x15bfb1a7, 1026, 18, 11, 240, 333, 336, 0, {360, 378, 409, 427, 476, 512, 530, 556, 591}, {448, 563, 598}}, // carnormalmap
    {0xacf34261, 687, 9, 11, 130, 220, 223, 0, {247, 265, 296, 314, 367, 403, 421, 447, 482}, {339, 454, 489}}, // glassreflectshader
    {0x16881c5e, 921, 31, 11, 310, 398, 401, 0, {425, 443, 474, 492, 541, 577, 595, 621, 656}, {513, 628, 663}}, // grass
    {0x1e734781, 921, 31, 11, 310, 398, 401, 0, {425, 443, 474, 492, 541, 577, 595, 621, 656}, {513, 628, 663}}, // grass
    {0x44a379ea, 956, 31, 11, 324, 433, 436, 0, {460, 478, 509, 527, 576, 612, 630, 656, 691}, {548, 663, 698}}, // grass
    {0x4c3da712, 1010, 33, 11, 341, 428, 431, 0, {455, 473, 504, 522, 571, 607, 625, 651, 686}, {543, 658, 693}}, // grass
    {0x6777d3f4, 904, 30, 11, 310, 385, 388, 0, {412, 430, 461, 479, 528, 564, 582, 608, 643}, {500, 615, 650}}, // grass
    {0x69f34781, 921, 31, 11, 310, 398, 401, 0, {425, 443, 474, 492, 541, 577, 595, 621, 656}, {513, 628, 663}}, // grass
    {0x6dfc79ea, 956, 31, 11, 324, 433, 436, 0, {460, 478, 509, 527, 576, 612, 630, 656, 691}, {548, 663, 698}}, // grass
    {0x6fb34781, 921, 31, 11, 310, 398, 401, 0, {425, 443, 474, 492, 541, 577, 595, 621, 656}, {513, 628, 663}}, // grass
    {0x8b7a6e78, 956, 31, 11, 324, 433, 436, 0, {460, 478, 509, 527, 576, 612, 630, 656, 691}, {548, 663, 698}}, // grass
    {0x9bfc7449, 956, 31, 11, 324, 433, 436, 0, {460, 478, 509, 527, 576, 612, 630, 656, 691}, {548, 663, 698}}, // grass
    {0xa46b3724, 478, 7, 11, 111, 165, 168, 0, {192, 210, 241, 259, 308, 344, 362, 388, 423}, {280, 395, 430}}, // particles
    {0xde14b4f7, 517, 7, 11, 116, 185, 188, 0, {212, 230, 261, 279, 332, 368, 386, 412, 447}, {304, 419, 454}}, // world
    {0x44c6c9f2, 696, 13, 11, 192, 282, 285, 0, {319, 330, 368, 379, 424, 446, 484, 495, 534}, {391, 502, 541}}, // worldnormalmap
    {0x6abf00a8, 650, 11, 11, 181, 253, 256, 0, {280, 298, 329, 347, 429, 465, 483, 509, 544}, {401, 516, 551}}, // worldreflect
    {0xcb39d9e8, 775, 14, 11, 227, 314, 317, 0, {341, 359, 390, 408, 490, 526, 544, 570, 605}, {462, 577, 612}}, // worldreflect
};

DWORD Instruction(D3DSHADER_INSTRUCTION_OPCODE_TYPE opcode, unsigned operands) {
    return static_cast<DWORD>(opcode) | (operands << D3DSI_INSTLENGTH_SHIFT);
}

unsigned ShaderWordCount(const DWORD* program, unsigned available) {
    if (available < 3 || (program[1] & D3DSI_OPCODE_MASK) != D3DSIO_COMMENT ||
        program[2] != 0x42415443) return 0; // CTAB
    for (unsigned at = 1; at < available;) {
        const DWORD header = program[at];
        if (header == D3DSIO_END) return at + 1;
        const auto operands = (header & D3DSI_OPCODE_MASK) == D3DSIO_COMMENT ?
            (header >> 16) & 0x7fff : (header >> D3DSI_INSTLENGTH_SHIFT) & 15;
        at += operands + 1;
    }
    return 0;
}

bool BuildComparisonShader(const DWORD* program, const ComparisonShader& shader, std::vector<DWORD>& code) {
    constexpr DWORD constantRegister = 0xa0000000, temporaryRegister = 0x80000000;
    constexpr DWORD allChannels = 0x000f0000, xChannel = 0x00010000;
    constexpr DWORD sourceY = 0x00550000, sourceW = 0x00ff0000, negate = 0x01000000;
    constexpr DWORD selectorMask = 0x0f000000, saturate = 0x00100000;
    const DWORD kernel = constantRegister | shader.constant;
    const DWORD scratch = temporaryRegister | shader.temporary;
    code.reserve(shader.words);
    code.push_back(program[0]);
    unsigned round = 0, comparison = 0;
    for (unsigned at = 1; at < shader.words - 1;) {
        if (at == shader.definitions) {
            // c = {0.5, 2.5, 0, 1}. The native grid spans ±0.5 texel.
            code.insert(code.end(), {Instruction(D3DSIO_DEF, 5), kernel | allChannels,
                0x3f000000, 0x40200000, 0, 0x3f800000});
        }
        if (at == shader.scaleX || at == shader.scaleY) {
            if (at == std::min(shader.scaleX, shader.scaleY))
                code.insert(code.end(), {Instruction(D3DSIO_MOV, 2), scratch | xChannel, kernel | sourceY});
            code.insert(code.end(), {Instruction(D3DSIO_MUL, 3), program[at + 1], program[at + 2], scratch});
            at += 3;
            continue;
        }
        if (round < shader.rounding.size() && at == shader.rounding[round]) {
            // The old frc/add pair rounds a filtered sample after subtracting 0.5.
            // Restore that half and retain fractional visibility at covered edges.
            code.insert(code.end(), {Instruction(D3DSIO_ADD, 3), program[at + 4] | saturate,
                program[at + 2] ^ negate, kernel});
            ++round;
            at += 7;
            continue;
        }
        if (comparison < shader.comparisons.size() && at == shader.comparisons[comparison]) {
            // D24S8 already compares the projected depth. The old ADD/CMP would
            // threshold it again. Sum the four samples directly instead of squaring.
            const DWORD pass = program[at + 2] & selectorMask ? program[at + 3] : program[at + 2];
            const DWORD dst = program[at + 5];
            const DWORD signal = program[at + 6];
            if ((dst & 0xf0001fff) != (program[at + 1] & 0xf0001fff)) return false;
            code.insert(code.end(), {Instruction(D3DSIO_MOV, 2), program[at + 1], pass});
            // A few materials consume shade instead of visibility.
            if (shader.invertedGroups & (1u << comparison))
                code.insert(code.end(), {Instruction(D3DSIO_ADD, 3), dst, kernel | sourceW, signal | negate});
            at += 9;
            if (++comparison < shader.comparisons.size()) {
                code.insert(code.end(), {Instruction(D3DSIO_DP4, 3), program[at + 1], program[at + 2],
                    kernel | sourceW});
                at += 4;
            }
            continue;
        }
        const DWORD header = program[at];
        const auto operands = (header & D3DSI_OPCODE_MASK) == D3DSIO_COMMENT ?
            (header >> 16) & 0x7fff : (header >> D3DSI_INSTLENGTH_SHIFT) & 15;
        code.insert(code.end(), program + at, program + at + operands + 1);
        at += operands + 1;
    }
    if (code.size() >= shader.words || round != shader.rounding.size() ||
        comparison != shader.comparisons.size()) return false;
    // Keep the compiled effect's original shader length and surrounding offsets.
    code.resize(shader.words - 1, 0);
    code.push_back(D3DSIO_END);
    return true;
}

bool ReplaceComparisonShader(IDirect3DDevice9* device, DWORD* program, const ComparisonShader& shader) {
    std::vector<DWORD> code;
    if (!BuildComparisonShader(program, shader, code)) return false;
    IDirect3DPixelShader9* test = nullptr;
    if (FAILED(device->CreatePixelShader(code.data(), &test)) || !test) return false;
    test->Release();
    std::copy(code.begin(), code.end(), program);
    return true;
}

unsigned ImproveEffect(IDirect3DDevice9* device, const void* data, unsigned bytes, std::vector<DWORD>& updated) {
    if (!device || !data || bytes < 12 || bytes % sizeof(DWORD)) return 0;
    DWORD header = 0;
    std::memcpy(&header, data, sizeof(header));
    if (header != 0xfeff0901) return 0;
    updated.resize(bytes / sizeof(DWORD));
    std::memcpy(updated.data(), data, bytes);

    unsigned count = 0;
    for (unsigned at = 0; at < updated.size(); ++at) {
        if (updated[at] != 0xffff0300) continue;
        auto* program = updated.data() + at;
        const auto words = ShaderWordCount(program, static_cast<unsigned>(updated.size() - at));
        if (!words) continue;
        DWORD fingerprint = 2166136261;
        for (unsigned i = 0; i < words; ++i) fingerprint = (fingerprint ^ program[i]) * 16777619u;
        const auto match = std::find_if(std::begin(comparisonShaders), std::end(comparisonShaders),
            [&](const auto& candidate) { return candidate.words == words && candidate.fingerprint == fingerprint; });
        if (match != std::end(comparisonShaders)) {
            if (!ReplaceComparisonShader(device, program, *match)) return 0;
            ++count;
        }
        at += words - 1;
    }
    return count;
}
} // namespace unlimited_shadow_filter


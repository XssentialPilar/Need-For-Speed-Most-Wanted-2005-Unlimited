#pragma once
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <cstdint>
#include <cstring>
#include <stdexcept>

namespace native_scene {
struct EffectParameter {
    std::string name, semantic;
};
struct StoredPass {
    std::string effect, technique;
    std::uint32_t techniqueIndex{}, index{}, sourceHash{};
    std::uint32_t shaderLevel{}, shadowLevel{}, passCount{};
    std::vector<EffectParameter> parameters;
    // Stored on the first pass of technique zero. Some engine-owned parameters
    // have names and initial values but no engine semantic.
    struct NamedValue { std::string name; std::vector<unsigned char> initial; };
    std::vector<NamedValue> globals;
    std::vector<unsigned char> vertex, pixel;
};
inline std::uint32_t EffectHash(const void* source, size_t size) {
    auto data = static_cast<const unsigned char*>(source);
    std::uint32_t hash = 2166136261u;
    while (size--) hash = (hash ^ *data++) * 16777619u;
    return hash;
}
constexpr char packVersion[] = "MW-DXIL-4";
inline void SaveMaterialPack(const std::filesystem::path& file, const std::vector<StoredPass>& passes) {
    std::ofstream out(file, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.write(packVersion,sizeof(packVersion));
    auto word = [&](std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v),sizeof(v)); };
    auto field = [&](const auto& v) {
        word(static_cast<std::uint32_t>(v.size()));
        if (!v.empty()) out.write(reinterpret_cast<const char*>(v.data()),v.size());
    };
    word(static_cast<std::uint32_t>(passes.size()));
    for (const auto& pass : passes) {
        field(pass.effect); field(pass.technique); word(pass.techniqueIndex); word(pass.index); word(pass.sourceHash);
        word(pass.shaderLevel); word(pass.shadowLevel); word(pass.passCount);
        word(static_cast<std::uint32_t>(pass.parameters.size()));
        for (const auto& parameter : pass.parameters) {
            field(parameter.name);
            field(parameter.semantic);
        }
        word(static_cast<std::uint32_t>(pass.globals.size()));
        for (const auto& global : pass.globals) { field(global.name); field(global.initial); }
        field(pass.vertex); field(pass.pixel);
    }
    out.close();
}
inline std::vector<StoredPass> LoadMaterialPack(const std::filesystem::path& file) {
    if (std::filesystem::file_size(file) > 64*1024*1024) throw std::runtime_error("Material pack exceeds size limit");
    std::ifstream in(file,std::ios::binary);
    in.exceptions(std::ios::badbit | std::ios::failbit);
    char version[sizeof(packVersion)];
    in.read(version,sizeof(version));
    if (std::memcmp(packVersion,version,sizeof(version))) throw std::runtime_error("Invalid material pack version");
    auto word = [&] { std::uint32_t v; in.read(reinterpret_cast<char*>(&v),sizeof(v)); return v; };
    auto field = [&](auto& v, unsigned maximum) {
        const auto size=word();
        if (size>maximum) throw std::runtime_error("Invalid material field length");
        v.resize(size);
        if (size) in.read(reinterpret_cast<char*>(v.data()),size);
    };
    const auto count = word();
    if (!count || count>4096) throw std::runtime_error("Invalid material pass count");
    std::vector<StoredPass> passes(count);
    for (auto& pass : passes) {
        field(pass.effect,256); field(pass.technique,256); pass.techniqueIndex=word(); pass.index=word(); pass.sourceHash=word();
        pass.shaderLevel=word(); pass.shadowLevel=word(); pass.passCount=word();
        if (!pass.passCount || pass.passCount > 256 || pass.index >= pass.passCount)
            throw std::runtime_error("Invalid material pass ordinal");
        const auto parameters = word();
        if (parameters > 1024) throw std::runtime_error("Invalid effect parameter count");
        pass.parameters.resize(parameters);
        for (auto& parameter : pass.parameters) {
            field(parameter.name,256);
            field(parameter.semantic,256);
            if (parameter.name.empty() || parameter.semantic.empty()) throw std::runtime_error("Empty material parameter");
        }
        const auto globals=word();
        if (globals>1024 || (globals && (pass.techniqueIndex || pass.index))) throw std::runtime_error("Invalid material globals");
        pass.globals.resize(globals);
        for (auto& global : pass.globals) {
            field(global.name,256); field(global.initial,65536);
            if (global.name.empty()) throw std::runtime_error("Empty material global name");
        }
        field(pass.vertex,1024*1024); field(pass.pixel,1024*1024);
        if (pass.vertex.empty()!=pass.pixel.empty() || pass.effect.empty())
            throw std::runtime_error("Incomplete material pass");
    }
    if (in.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("Unexpected trailing material data");
    return passes;
}
} // namespace native_scene

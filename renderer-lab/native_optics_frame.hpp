#pragma once

#include "optical_lens_model.hpp"
#include <array>
#include <stdexcept>

namespace optical_effects::native {

enum class Program { Highlight, Gaussian, WideBloom, Emitter, Flare, Composite, Count };
enum class Image { None, Scene, Highlights, Blur, Bloom, Coarse, WideBlur, Wide, TailSeed, TailBlur, Tail,
                   Emitters, Flare, Output };

struct Size { unsigned width, height; };

struct alignas(16) LensConstants {
    LightSource lights[maxLightSources]{};
    LensReflection reflections[maxLightSources][reflectionPaths]{};

    LensConstants(const LightSource* sources, unsigned count, float aspect, CameraProjection camera) {
        if (count > maxLightSources || (count && !sources)) throw std::invalid_argument("Invalid camera light list");
        for (unsigned i = 0; i < count; ++i) {
            lights[i] = sources[i];
            PrepareLensReflections(sources[i], aspect, camera, reflections[i]);
        }
    }
};
static_assert(sizeof(LensConstants) == (48 + 72) * 16);

struct Stage {
    Program program;
    Image output;
    Size extent;
    std::array<Image, 5> inputs{};
    std::array<float, 4> settings{};
};

inline Size Reduce(Size size, unsigned factor) {
    return {(size.width + factor - 1) / factor, (size.height + factor - 1) / factor};
}

template<class Draw>
void Run(Size size, bool bloom, unsigned count, Draw&& draw) {
    const Size small = Reduce(size, 4), coarse = Reduce(small, 2), broad = Reduce(coarse, 2);
    const float aspect = float(size.width) / size.height;
    const auto blur = [&](Image input, Image scratch, Image output, Size extent, float radius) {
        draw(Stage{Program::Gaussian, scratch, extent, {input}, {std::max(1.15f / extent.width, radius / aspect)}});
        draw(Stage{Program::Gaussian, output, extent, {scratch}, {0.f, std::max(1.15f / extent.height, radius)}});
    };
    if (bloom) {
        draw(Stage{Program::Highlight, Image::Highlights, small, {Image::Scene},
                   {1.f / size.width, 1.f / size.height, 0.048f / aspect, 0.048f}});
        blur(Image::Highlights, Image::Blur, Image::Bloom, small, 0.0052f);
        draw(Stage{Program::WideBloom, Image::Coarse, coarse, {Image::Bloom},
                   {1.f / small.width, 1.f / small.height}});
        blur(Image::Coarse, Image::WideBlur, Image::Wide, coarse, 0.0125f);
        draw(Stage{Program::WideBloom, Image::TailSeed, broad, {Image::Wide},
                   {1.f / coarse.width, 1.f / coarse.height}});
        blur(Image::TailSeed, Image::TailBlur, Image::Tail, broad, 0.027f);
    }
    if (count) {
        const std::array<float, 4> settings{float(count), float(maxLightSources), aspect, 1.f};
        draw(Stage{Program::Emitter, Image::Emitters, {count, 1}, {Image::Scene}, settings});
        draw(Stage{Program::Flare, Image::Flare, small, {Image::None, Image::Emitters}, settings});
    }
    const auto bloomInput = bloom ? Image::Bloom : Image::Flare;
    const auto flareInput = count ? Image::Flare : Image::Bloom;
    draw(Stage{Program::Composite, Image::Output, size,
               {bloomInput, flareInput, bloom ? Image::Wide : Image::Flare, bloom ? Image::Tail : Image::Flare, Image::Scene},
               {bloom ? 2.75f : 0.f, count ? 1.22f : 0.f}});
}

} // namespace optical_effects::native

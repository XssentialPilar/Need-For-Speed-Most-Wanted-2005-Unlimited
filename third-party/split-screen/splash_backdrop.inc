static void BlurSplashArtwork(std::vector<uint32_t>& pixels, int width, int height) {
    constexpr int radius = 16;
    constexpr float sigma = 5.5f;
    std::array<float, 2 * radius + 1> weights{};
    float total = 0;
    for (int offset = -radius; offset <= radius; ++offset) {
        const float weight = std::exp(-(offset * offset) / (2 * sigma * sigma));
        weights[offset + radius] = weight;
        total += weight;
    }
    for (auto& weight : weights) weight /= total;

    // Keep the backdrop in the original palette and give the footer contrast.
    std::vector<uint32_t> horizontal(pixels.size());
    auto pass = [&](const auto& source, auto& destination, bool vertical, float exposure) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                float red = 0, green = 0, blue = 0;
                for (int offset = -radius; offset <= radius; ++offset) {
                    const int sx = vertical ? x : std::clamp(x + offset, 0, width - 1);
                    const int sy = vertical ? std::clamp(y + offset, 0, height - 1) : y;
                    const auto pixel = source[sy * width + sx];
                    const auto weight = weights[offset + radius];
                    red += ((pixel >> 16) & 255) * weight;
                    green += ((pixel >> 8) & 255) * weight;
                    blue += (pixel & 255) * weight;
                }
                destination[y * width + x] = 0xff000000u |
                    (uint32_t(red * exposure + .5f) << 16) |
                    (uint32_t(green * exposure + .5f) << 8) |
                    uint32_t(blue * exposure + .5f);
            }
        }
    };
    pass(pixels, horizontal, false, 1.0f);
    pass(horizontal, pixels, true, .49f);
}

static void* GetSplashBlendArtwork(unsigned index) {
    using namespace unlimited_split_screen;
    static EmbeddedIcon layers[std::size(splashArtworkHashes)];
    auto& layer = layers[index];
    auto* sourceInfo = static_cast<uint8_t*>(g_gtiTramp(splashArtworkHashes[index], 0, 0));
    auto* source = FindNativeTexture(sourceInfo);
    auto* alphaInfo = static_cast<uint8_t*>(g_gtiTramp(splashAlphaSpriteHash, 0, 0));
    if (!source || !FindNativeTexture(alphaInfo)) return nullptr;
    if (layer.texture != source) {
        layer.texture = source;
        layer.base = nullptr;
    }
    D3DSURFACE_DESC description{};
    if (FAILED(source->GetLevelDesc(0, &description))) return nullptr;
    return RegisterEmbeddedTexture(layer, alphaInfo, splashBlendArtworkHash + index,
                                   "MWU_SPLASH_BLEND", description.Format);
}

static void* GetSplashBackdrop(unsigned index) {
    using namespace unlimited_split_screen;
    static EmbeddedIcon backgrounds[std::size(splashArtworkHashes)];
    static IDirect3DDevice9* previousDevice = nullptr;
    auto* device = Dev();
    auto* base = static_cast<uint8_t*>(g_gtiTramp(splashArtworkHashes[index], 0, 0));
    auto* source = FindNativeTexture(base);
    if (!device || !source) return nullptr;

    if (device != previousDevice) {
        for (auto& image : backgrounds) {
            if (image.texture) image.texture->Release();
            image = {};
        }
        previousDevice = device;
    }
    auto& background = backgrounds[index];
    if (!background.texture) {
        try {
            auto image = ReadDiscTexture(device, source, 256);
            if (image.data.empty()) return nullptr;
            BlurSplashArtwork(image.data, image.width, image.height);

            IDirect3DTexture9* texture = nullptr;
            if (FAILED(device->CreateTexture(image.width, image.height, 1, 0, D3DFMT_A8R8G8B8,
                                             D3DPOOL_MANAGED, &texture, nullptr))) return nullptr;
            D3DLOCKED_RECT lock{};
            if (FAILED(texture->LockRect(0, &lock, nullptr, 0))) {
                texture->Release();
                return nullptr;
            }
            for (unsigned row = 0; row < image.height; ++row)
                std::memcpy(static_cast<uint8_t*>(lock.pBits) + row * lock.Pitch,
                            image.data.data() + row * image.width, image.width * sizeof(uint32_t));
            if (FAILED(texture->UnlockRect(0))) {
                texture->Release();
                return nullptr;
            }
            background.texture = texture;
        } catch (const std::bad_alloc&) {
            return nullptr;
        }
    }
    auto* alphaInfo = static_cast<uint8_t*>(g_gtiTramp(splashAlphaSpriteHash, 0, 0));
    return FindNativeTexture(alphaInfo) ?
        RegisterEmbeddedTexture(background, alphaInfo, splashBackdropHash + index, "MWU_SPLASH_BACKDROP") :
        nullptr;
}

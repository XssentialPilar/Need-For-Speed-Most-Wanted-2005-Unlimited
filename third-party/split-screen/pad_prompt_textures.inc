// The bundled PC texture pack stores a TextureInfo table followed by raw DXT5
// mip chains. Read the prompt art directly through the existing FE texture hook.
static bool LoadPromptTexture(EmbeddedIcon& icon, std::uint32_t hash) {
    constexpr std::uint32_t infoChunk = 0x33310004, pixelChunk = 0x33320002;
    constexpr unsigned edge = 128, levels = 8, mipBytes = 0x5570;
    struct Pack {
        std::vector<std::uint8_t> data;
        std::size_t info = 0, infoEnd = 0, pixels = 0, pixelsEnd = 0;

        static std::uint32_t U32(const std::uint8_t* address) {
            std::uint32_t value;
            std::memcpy(&value, address, sizeof value);
            return value;
        }

        void Index(std::size_t begin, std::size_t end, unsigned depth) {
            for (auto at = begin; end - at >= 8;) {
                const auto type = U32(data.data() + at);
                const auto length = U32(data.data() + at + 4);
                at += 8;
                if (length > end - at) return;
                if (type == infoChunk) {
                    info = at;
                    infoEnd = at + length;
                } else if (type == pixelChunk && length >= 120) {
                    // The PC pack aligns its first mip after 120 bytes of chunk padding.
                    pixels = at + 120;
                    pixelsEnd = at + length;
                } else if ((type & 0x80000000u) && depth < 3) {
                    Index(at, at + length, depth + 1);
                }
                at += length;
            }
        }

        Pack() {
            std::unique_ptr<FILE, decltype(&fclose)> file(fopen(UnlimitedPadPrompts::texturePack, "rb"), &fclose);
            if (!file || fseek(file.get(), 0, SEEK_END)) return;
            const auto length = ftell(file.get());
            if (length <= 0 || length > 8 * 1024 * 1024 || fseek(file.get(), 0, SEEK_SET)) return;
            data.resize(static_cast<std::size_t>(length));
            if (fread(data.data(), 1, data.size(), file.get()) == data.size()) Index(0, data.size(), 0);
        }

        const std::uint8_t* Find(std::uint32_t key) const {
            constexpr unsigned stride = 0x7c;
            if (!pixels || !info || (infoEnd - info) % stride) return nullptr;
            for (auto at = info; at < infoEnd; at += stride) {
                const auto* entry = data.data() + at;
                if (U32(entry + 0x24) != key) continue;
                const auto offset = U32(entry + 0x30);
                if (offset > pixelsEnd - pixels || mipBytes > pixelsEnd - pixels - offset ||
                    U32(entry + 0x38) != mipBytes || U32(entry + 0x44) != 0x00800080 ||
                    entry[0x48] != 7 || entry[0x49] != 7 || entry[0x4a] != 0x26 ||
                    U32(entry + 0x50) != 0x500) return nullptr;
                return data.data() + pixels + offset;
            }
            return nullptr;
        }
    };

    if (icon.texture) return true;
    auto* device = Dev();
    if (!device) return false;
    static const Pack pack;
    auto* source = pack.Find(hash);
    if (!source) return false;

    IDirect3DTexture9* texture = nullptr;
    if (FAILED(device->CreateTexture(edge, edge, levels, 0, D3DFMT_DXT5, D3DPOOL_MANAGED,
                                    &texture, nullptr))) return false;
    for (unsigned level = 0; level < levels; ++level) {
        const auto blocks = std::max(1u, (edge >> level) / 4);
        const auto rowBytes = blocks * 16;
        D3DLOCKED_RECT locked{};
        if (FAILED(texture->LockRect(level, &locked, nullptr, 0))) {
            texture->Release();
            return false;
        }
        for (unsigned row = 0; row < blocks; ++row) {
            auto* target = static_cast<std::uint8_t*>(locked.pBits) + row * locked.Pitch;
            std::memcpy(target, source, rowBytes);
            source += rowBytes;
        }
        if (FAILED(texture->UnlockRect(level))) {
            texture->Release();
            return false;
        }
    }

    icon.texture = texture;
    return true;
}

static void* GetPadPromptTexture(std::uint32_t hash, int useDefault, int b) {
    using namespace UnlimitedPadPrompts;
    const auto alias = hash - firstTexture;
    const auto& glyph = glyphs[alias / 2];
    const auto name = alias % 2 ? glyph.playStation : glyph.xbox;
    static EmbeddedIcon icons[2 * std::size(glyphs)];
    auto& icon = icons[alias];
    auto* base = static_cast<const std::uint8_t*>(g_gtiTramp(glyph.original, 0, b));
    if (base && *reinterpret_cast<void* const*>(base)) {
        try {
            if (LoadPromptTexture(icon, Hash(name)))
                return RegisterEmbeddedTexture(icon, base, hash, name, D3DFMT_DXT5);
        } catch (const std::bad_alloc&) {}
    }
    return g_gtiTramp(glyph.original, useDefault, b);
}

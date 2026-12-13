void unlimited_split_screen::UpdatePads() {
    const auto* sdl = GetSdlPadApi();
    if (sdl && sdl->update) sdl->update();
}

int unlimited_split_screen::MatchPhysicalPad(std::uint32_t productId) {
    const auto* sdl = GetSdlPadApi();
    if (!sdl || !sdl->vendor || !sdl->product || !(productId & 0xffffu) || !(productId >> 16)) return -1;
    int match = -1;
    sdl->lock();
    for (int slot=0; slot<4; ++slot) {
        auto* pad = sdl->player(slot);
        if (!pad || !sdl->connected(pad)) continue;
        if (sdl->vendor(pad) == (productId & 0xffffu) && sdl->product(pad) == (productId >> 16)) {
            match = slot;
            break;
        }
    }
    sdl->unlock();
    return match;
}

bool unlimited_split_screen::ReadAnalog(unsigned index, pad_precision::Raw& raw, std::uint32_t* buttons) {
    if (buttons) *buttons = 0;
    raw = {};
    const auto* sdl = GetSdlPadApi();
    if (!sdl || !sdl->axis || index >= 4) return false;
    sdl->lock();
    auto* pad = sdl->player(static_cast<int>(index));
    const bool connected = pad && sdl->connected(pad);
    if (connected) {
        raw = ReadAxes(*sdl,pad);
        if (buttons && sdl->button) {
            for (int i=0; i<=20; ++i)
                if (sdl->button(pad,i)) *buttons |= 1u << i;
        }
    }
    sdl->unlock();
    return connected;
}

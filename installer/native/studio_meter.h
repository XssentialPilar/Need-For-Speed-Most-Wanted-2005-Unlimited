#pragma once

// Premultiplied BGRA for the wizard. The bitmap owns its DIB section.
static DWORD meter_mix(DWORD a, DWORD b, int level) {
    const DWORD rb = 0xff00ff, g = 0xff00;
    return ((((a & rb) * (256 - level) + (b & rb) * level) >> 8) & rb) |
           ((((a & g) * (256 - level) + (b & g) * level) >> 8) & g);
}

HBITMAP WINAPI RenderStudioMeter(int width, int height, int value, int pulse) {
    if (width < 100 || width > 4096 || height < 12 || height > 512 ||
        value < 0 || value > 1000 || pulse < 0 || pulse > 24) return NULL;
    BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0}, {{0}}};
    void *bits = NULL;
    HBITMAP image = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!image) return NULL;
    DWORD *pixels = bits;
    const int span = (width - width / 51) * 256;
    const int base = height * 256 * 28 / 34, rise = height * 256 * 21 / 34;
    const int radius = max(256, height * 256 * 3 / 34);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            // Inverse shear into the nearest of the original 50 slashes.
            const int px = x * 256, py = y * 256 + 128;
            const int u = px + 128 - (base - py) / 3;
            const int i = min(49, max(0, (u + span / 400) * 50 / span));
            const int left = span * i / 50, pitch = span * (i + 1) / 50 - left;
            const int right = left + pitch * 3 / 4;
            const int top = base - rise + (49 - i) * rise / 99;
            const int part = max(0, min(20, value - i * 20));
            const int end = left + (right - left) * part / 20;
            // Integrate horizontal coverage over eight subpixel rows. Keep
            // lit and unlit portions disjoint, including the moving edge.
            int cover = 0, lit = 0;
            for (int j = 16; j < 256; j += 32) {
                const int row = y * 256 + j;
                if (row < top || row >= base) continue;
                const int start = px - (base - row) / 3;
                const int l = max(start, left), r = min(start + 256, right);
                cover += max(0, r - l);
                lit += max(0, min(end, r) - l);
            }
            const int dist = max(0, max(max(left - u, u - end), max(top - py, py - base)));
            const int falloff = max(0, radius - dist) * 256 / radius;
            const int glow = part * falloff * falloff / 65536;
            const int active = (lit + 4) / 8, area = (cover + 4) / 8;
            const int rim = (256 - area) * glow / 256;
            const int alpha = min(255, area + rim);
            DWORD ink = i >= 44 ? 0xec683c : i >= 36 ? 0xf4994b : 0xfac863;
            const int tail = max(0, 60 - max(0, value - i * 20 - 20));
            ink = meter_mix(ink, 0xfff4d7, pulse * tail / 20);
            const DWORD color = meter_mix(0, ink, active + rim) + meter_mix(0, 0x333835, area - active);
            pixels[y * width + x] = ((DWORD)alpha << 24) | color;
        }
    }
    return image;
}

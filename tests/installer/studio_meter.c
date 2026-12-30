#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../installer/native/studio_meter.h"

enum { segments = 50, maximum = 1000, step = maximum / segments, brightest = 24 };
static int width, height, value, pulse, frames;

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Meter %dx%d value=%d pulse=%d line %d failed: %s\n", \
            width, height, value, pulse, __LINE__, #condition); \
    exit(1); \
} } while (0)

typedef struct {
    HBITMAP handle;
    const DWORD *pixels;
} Frame;

static void release(Frame frame) {
    CHECK(DeleteObject(frame.handle));
}

static unsigned light(DWORD pixel) {
    return (pixel & 255) + ((pixel >> 8) & 255) + ((pixel >> 16) & 255);
}

static Frame render(int progress, int flash) {
    value = progress;
    pulse = flash;
    HBITMAP bitmap = RenderStudioMeter(width, height, value, pulse);
    CHECK(bitmap != NULL);
    DIBSECTION dib;
    CHECK(GetObjectW(bitmap, sizeof(dib), &dib) == sizeof(dib));
    // GetObject can report a positive height for a top-down DIB section.
    CHECK(dib.dsBm.bmWidth == width && dib.dsBm.bmHeight == height);
    CHECK(dib.dsBmih.biBitCount == 32 && dib.dsBmih.biCompression == BI_RGB);
    CHECK(dib.dsBm.bmWidthBytes == 4 * width && dib.dsBm.bmBits);
    const DWORD *pixels = dib.dsBm.bmBits;
    const int margin = width * max(1, height / 16);
    for (int i = 0; i < width * height; ++i) {
        DWORD p = pixels[i], a = p >> 24;
        if (i < margin || i >= width * height - margin) CHECK(p == 0);
        CHECK((p & 255) <= a && ((p >> 8) & 255) <= a && ((p >> 16) & 255) <= a);
    }
    ++frames;
    return (Frame){bitmap, pixels};
}

// Find a cross section through all slashes from the unlit image. At zero
// there is no glow, so fractional alpha must come from the actual edges.
static int cross_section(Frame empty) {
    int best = 0, row = -1, distinct = 0;
    BOOL seen[256] = {0};
    for (int y = 0; y < height; ++y) {
        int runs = 0;
        BOOL inside = FALSE;
        for (int x = 0; x < width; ++x) {
            unsigned a = empty.pixels[y * width + x] >> 24;
            if (a && a < 255 && !seen[a]) {
                seen[a] = TRUE;
                ++distinct;
            }
            if (a >= 128 && !inside) ++runs;
            inside = a >= 128;
        }
        if (runs > best) {
            best = runs;
            row = y;
        }
    }
    CHECK(best == segments && distinct >= 16);
    return row;
}

static void check_segments(Frame empty, Frame current, int row, int filled) {
    int run = 0;
    BOOL inside = FALSE;
    for (int x = 0; x < width; ++x) {
        const int i = row * width + x;
        unsigned a = empty.pixels[i] >> 24;
        if (a >= 128 && !inside) ++run;
        inside = a >= 128;
        if (inside) {
            if (run <= filled) CHECK(light(current.pixels[i]) > light(empty.pixels[i]));
            else CHECK(current.pixels[i] == empty.pixels[i]);
        }
    }
    CHECK(run == segments);
}

static void sweep(int w, int h) {
    width = w;
    height = h;
    Frame empty = render(0, 0);
    int row = cross_section(empty);
    unsigned long long previous = 0;
    for (int v = 0; v <= maximum; ++v) {
        Frame steady = render(v, 0);
        unsigned long long total = 0;
        for (int i = 0; i < w * h; ++i) total += light(steady.pixels[i]);
        if (v) CHECK(total > previous);
        previous = total;
        if (v % step == 0) check_segments(empty, steady, row, v / step);

        // Test peak illumination at every step, plus the full fade at
        // both ends, segment boundaries and partially filled segments.
        int first = v == 0 || v == maximum || v % 100 == 0 || v % 100 == 37 ? 1 : brightest;
        for (int p = first; p <= brightest; ++p) {
            Frame lit = render(v, p);
            BOOL changed = FALSE;
            for (int i = 0; i < w * h; ++i) {
                DWORD a = steady.pixels[i], b = lit.pixels[i];
                CHECK((a >> 24) == (b >> 24));
                CHECK(light(b) >= light(a));
                // A subpixel sliver can round back to the unlit color.
                // Allow at most one quantization level per channel there.
                if (a == empty.pixels[i]) {
                    for (int shift = 0; shift <= 16; shift += 8) {
                        int old = (a >> shift) & 255, now = (b >> shift) & 255;
                        CHECK(abs(now - old) <= 1);
                    }
                }
                if (a != b) changed = TRUE;
            }
            if (!v || p == brightest) CHECK(changed == (v != 0));
            if (v % step == 0) check_segments(empty, lit, row, v / step);
            release(lit);
        }
        release(steady);
    }
    release(empty);
    printf("PASS %dx%d, 50 antialiased segments, 1001 progress levels and pulse coverage\n", w, h);
}

int main(void) {
    const int bad[][4] = {
        {99, 34, 0, 0}, {4097, 34, 0, 0}, {400, 11, 0, 0}, {400, 513, 0, 0},
        {INT_MAX, 34, 0, 0}, {400, INT_MIN, 0, 0}, {0, 0, 0, 0},
        {400, 34, -1, 0}, {400, 34, 1001, 0}, {400, 34, 0, -1}, {400, 34, 0, 25}
    };
    HANDLE process = GetCurrentProcess();
    width = 100;
    height = 12;
    release(render(0, 0)); // Warm up GDI before taking the baseline.
    DWORD before = GetGuiResources(process, GR_GDIOBJECTS);
    Frame smallest = render(maximum, brightest);
    CHECK(GetGuiResources(process, GR_GDIOBJECTS) == before + 1);
    release(smallest);
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); ++i) {
        width = bad[i][0];
        height = bad[i][1];
        value = bad[i][2];
        pulse = bad[i][3];
        CHECK(RenderStudioMeter(width, height, value, pulse) == NULL);
    }
    width = 4096;
    height = 512;
    release(render(maximum, brightest));
    sweep(478, 34);
    sweep(717, 51);
    CHECK(GetGuiResources(process, GR_GDIOBJECTS) == before);
    printf("PASS bounds, transparent margins, premultiplied BGRA and %d released GDI bitmaps\n", frames);
    return 0;
}

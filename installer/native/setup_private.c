#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <tlhelp32.h>
#include "../../src/runtime/nfs_game_layout.h"
#include "studio_meter.h"

static const UCHAR supported_hash[32] = {
    0x80, 0x77, 0x4c, 0x2e, 0x5d, 0x61, 0x9b, 0x4f, 0x12, 0x0b, 0x48, 0xd4, 0x46, 0x28, 0x96, 0xfd,
    0x50, 0x4c, 0x26, 0x33, 0x99, 0xd2, 0x03, 0xa2, 0x38, 0x76, 0x9c, 0xff, 0xde, 0x1d, 0x25, 0x3c
};

static const UCHAR large_address_hash[32] = {
    0xbd, 0xe1, 0x2b, 0xdd, 0x15, 0x8b, 0x7f, 0x86, 0x10, 0x78, 0xad, 0x45, 0x27, 0xf5, 0xa6, 0x56,
    0xf3, 0x4c, 0x60, 0x68, 0xe4, 0xa2, 0x12, 0x0f, 0x28, 0x04, 0x4f, 0x92, 0xf0, 0xfa, 0x15, 0x8c
};

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)instance;
    (void)reason;
    (void)reserved;
    return TRUE;
}

typedef void (WINAPI *PackageProgress)(DWORD doneKiB, DWORD totalKiB);

static BOOL hash_stream(HANDLE file, ULONGLONG remaining, UCHAR digest[32], PackageProgress progress) {
    const ULONGLONG total = remaining;
    ULONGLONG next = 0;
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    HANDLE heap = GetProcessHeap();
    UCHAR *buffer = NULL;
    DWORD storage_size = 0, written = 0;
    BOOL ok = FALSE;
    const DWORD block_size = 65536;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0 ||
        BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH, (PUCHAR)&storage_size,
                          sizeof(storage_size), &written, 0) < 0 ||
        written != sizeof(storage_size) || storage_size > 65536) goto cleanup;
    buffer = HeapAlloc(heap, 0, storage_size + block_size);
    if (!buffer || BCryptCreateHash(algorithm, &hash, buffer, storage_size, NULL, 0, 0) < 0) goto cleanup;
    while (remaining > 0) {
        DWORD count;
        if (!ReadFile(file, buffer + storage_size, remaining < block_size ? (DWORD)remaining : block_size, &count, NULL) || !count ||
            count > remaining || BCryptHashData(hash, buffer + storage_size, count, 0) < 0) goto cleanup;
        remaining -= count;
        if (progress && (total - remaining >= next || !remaining)) {
            progress((DWORD)((total - remaining) >> 10), (DWORD)(total >> 10));
            next = total - remaining + 8388608;
        }
    }
    ok = BCryptFinishHash(hash, digest, 32, 0) >= 0;
cleanup:
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    if (buffer) HeapFree(heap, 0, buffer);
    return ok;
}

static BOOL hash_bytes(HANDLE file, DWORD remaining, UCHAR digest[32]) {
    return hash_stream(file, remaining, digest, NULL);
}

// Keep the exact verified file open until staging completes, even if its
// pathname changes. Manager never executes or extracts ZIP directory entries.
HANDLE WINAPI OpenResourcePackage(LPCWSTR path, LONGLONG size, LPCWSTR expected, PackageProgress progress) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER actual;
    UCHAR digest[32];
    static const WCHAR digits[] = L"0123456789abcdef";
    if (size <= 0 || !GetFileSizeEx(f, &actual) || actual.QuadPart != size ||
        lstrlenW(expected) != 64 || !hash_stream(f, (ULONGLONG)size, digest, progress)) goto fail;
    for (unsigned i = 0; i < 32; ++i)
        if (expected[2*i] != digits[digest[i] >> 4] || expected[2*i+1] != digits[digest[i] & 15]) goto fail;
    return f;
fail:
    CloseHandle(f);
    return NULL;
}

BOOL WINAPI CopyResourceSlice(HANDLE file, LPCWSTR dest, LONGLONG offset, LONGLONG length) {
    LARGE_INTEGER size, pos;
    pos.QuadPart = offset;
    if (!file || offset < 0 || length <= 0 || !GetFileSizeEx(file, &size) ||
        length > size.QuadPart - offset || !SetFilePointerEx(file, pos, NULL, FILE_BEGIN)) return FALSE;
    HANDLE out = CreateFileW(dest, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (out == INVALID_HANDLE_VALUE) return FALSE;
    const DWORD block = 1024 * 1024;
    BYTE *buf = HeapAlloc(GetProcessHeap(), 0, block);
    while (buf && length > 0) {
        DWORD want = length < block ? (DWORD)length : block, got, written;
        if (!ReadFile(file, buf, want, &got, NULL) || got != want ||
            !WriteFile(out, buf, got, &written, NULL) || written != got) break;
        length -= written;
    }
    if (buf) HeapFree(GetProcessHeap(), 0, buf);
    BOOL closed = CloseHandle(out);
    if (closed && length == 0) return TRUE;
    DeleteFileW(dest);
    return FALSE;
}

// Only a byte-for-byte known image may be changed by EnableLargeAddressCopy.
static DWORD game_image(HANDLE file) {
    LARGE_INTEGER size;
    UCHAR digest[32];
    if (!GetFileSizeEx(file, &size) || size.QuadPart != 6029312 ||
        !hash_bytes(file, 6029312, digest)) return 0;
    UCHAR original_difference = 0, large_difference = 0;
    for (unsigned i = 0; i < sizeof(supported_hash); ++i) {
        original_difference |= digest[i] ^ supported_hash[i];
        large_difference |= digest[i] ^ large_address_hash[i];
    }
    return !original_difference ? 1 : !large_difference ? 2 : 0;
}

static BOOL read_exact(HANDLE file, void *data, DWORD size);

static BOOL seek_file(HANDLE file, DWORD offset) {
    LARGE_INTEGER position;
    position.QuadPart = offset;
    return SetFilePointerEx(file, position, NULL, FILE_BEGIN);
}

// Installation checks the executable code and layout used by the hooks.
// Different resources, metadata or overlays do not require new whole-file hashes.
static BOOL compatible_game(HANDLE file) {
    static const UCHAR code_hash[32] = {
        0xf2,0x58,0xb7,0xf6,0x07,0xd1,0x01,0x09,0xc5,0x77,0xe6,0x34,0x97,0x04,0x14,0x76,
        0x93,0x57,0x93,0xb8,0x21,0x1e,0x5a,0xcf,0xd3,0xcb,0x88,0xac,0x66,0xb2,0x44,0x70
    };
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS32 nt;
    IMAGE_SECTION_HEADER sections[3];
    LARGE_INTEGER length;
    if (!GetFileSizeEx(file, &length) || !read_exact(file, &dos, sizeof(dos)) ||
        dos.e_magic != IMAGE_DOS_SIGNATURE || !MwGameNtOffset(dos.e_lfanew) ||
        !seek_file(file, (DWORD)dos.e_lfanew) || !read_exact(file, &nt, sizeof(nt)) || !MwGameHeader(&nt) ||
        !read_exact(file, sections, sizeof(sections)) || !MwGameSections(sections)) return FALSE;

    const DWORD header_end = (DWORD)dos.e_lfanew + sizeof(nt) +
                             nt.FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER);
    if (nt.OptionalHeader.SizeOfHeaders < header_end) return FALSE;
    DWORD previous_end = nt.OptionalHeader.SizeOfHeaders;
    const DWORD file_mask = nt.OptionalHeader.FileAlignment - 1;
    for (DWORD i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER extra;
        if (i >= 3 && !read_exact(file, &extra, sizeof(extra))) return FALSE;
        const IMAGE_SECTION_HEADER *s = i < 3 ? &sections[i] : &extra;
        const DWORD extent = s->Misc.VirtualSize ? s->Misc.VirtualSize : s->SizeOfRawData;
        if ((s->VirtualAddress & 0xfff) || s->VirtualAddress < previous_end ||
            s->VirtualAddress > nt.OptionalHeader.SizeOfImage ||
            extent > nt.OptionalHeader.SizeOfImage - s->VirtualAddress) return FALSE;
        previous_end = s->VirtualAddress + extent;
        if (!s->SizeOfRawData) continue;
        const LONGLONG end = (LONGLONG)s->PointerToRawData + s->SizeOfRawData;
        if ((s->PointerToRawData & file_mask) || s->PointerToRawData < nt.OptionalHeader.SizeOfHeaders ||
            end > length.QuadPart) return FALSE;
        // Repacked resources can change file offsets. No file range may
        // overlap one of the three mapped sections used by the runtime.
        for (DWORD j = 0; j < i && j < 3; ++j) {
            const LONGLONG prior_end = (LONGLONG)sections[j].PointerToRawData + sections[j].SizeOfRawData;
            if (s->PointerToRawData < prior_end && sections[j].PointerToRawData < end) return FALSE;
        }
    }
    for (unsigned i = 0; i < sizeof(mwGameInstruments) / sizeof(mwGameInstruments[0]); ++i) {
        DWORD method;
        if (sections[1].PointerToRawData > MAXDWORD - mwGameInstruments[i].offset ||
            !seek_file(file, sections[1].PointerToRawData + mwGameInstruments[i].offset) ||
            !read_exact(file, &method, sizeof(method)) || method != mwGameInstruments[i].method) return FALSE;
    }
    // Exclude file alignment padding after the verified virtual code extent.
    UCHAR digest[32];
    if (!seek_file(file, sections[0].PointerToRawData) ||
        !hash_bytes(file, MwGameCodeBytes, digest)) return FALSE;
    for (unsigned i = 0; i < sizeof(code_hash); ++i)
        if (digest[i] != code_hash[i]) return FALSE;
    return TRUE;
}

static BOOL same_game_file(HANDLE file, const wchar_t *other) {
    HANDLE image = CreateFileW(other, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (image == INVALID_HANDLE_VALUE) return FALSE;
    BY_HANDLE_FILE_INFORMATION a, b;
    const BOOL same = GetFileInformationByHandle(file, &a) && GetFileInformationByHandle(image, &b) &&
                      (a.nFileIndexHigh || a.nFileIndexLow) && a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
                      a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
    CloseHandle(image);
    return same;
}

static BOOL game_running(HANDLE file, const wchar_t *path, wchar_t *other, DWORD capacity) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return FALSE;
    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(entry);
    BOOL running = FALSE;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (CompareStringOrdinal(entry.szExeFile, -1, L"speed.exe", -1, TRUE) != CSTR_EQUAL) continue;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process) continue;
        DWORD length = capacity;
        running = QueryFullProcessImageNameW(process, 0, other, &length) &&
                  (CompareStringOrdinal(path, -1, other, -1, TRUE) == CSTR_EQUAL ||
                   same_game_file(file, other)); // Short paths and directory aliases.
        CloseHandle(process);
        if (running) break;
    }
    CloseHandle(snapshot);
    return running;
}

static BOOL append(wchar_t *path, DWORD capacity, DWORD root_length, const wchar_t *suffix) {
    DWORD pos = root_length;
    while (pos + 1 < capacity && *suffix) path[pos++] = *suffix++;
    path[pos] = 0;
    return !*suffix;
}

// Consumed by GameError in the multilingual installer.
enum {
    game_ready = 0, game_incompatible = 1, game_busy = 2,
    game_missing = 3, game_missing_data = 4, game_unreadable = 5
};

static BOOL missing_path(DWORD error) {
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ||
           error == ERROR_INVALID_NAME || error == ERROR_DIRECTORY;
}

static DWORD game_data_status(wchar_t *path, DWORD capacity, DWORD length) {
    if (!append(path, capacity, length, L"\\TRACKS")) return game_unreadable;
    const DWORD tracks = GetFileAttributesW(path);
    if (tracks == INVALID_FILE_ATTRIBUTES)
        return missing_path(GetLastError()) ? game_missing_data : game_unreadable;
    if (!(tracks & FILE_ATTRIBUTE_DIRECTORY)) return game_missing_data;

    const wchar_t *names[] = { L"\\GLOBAL\\GLOBALB.BUN", L"\\GLOBAL\\GlobalB.lzc" };
    DWORD result = game_missing_data;
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        if (!append(path, capacity, length, names[i])) return game_unreadable;
        const DWORD data = GetFileAttributesW(path);
        if (data == INVALID_FILE_ATTRIBUTES) {
            if (!missing_path(GetLastError())) result = game_unreadable;
        } else if (!(data & FILE_ATTRIBUTE_DIRECTORY)) {
            return game_ready;
        }
    }
    return result;
}

DWORD WINAPI VerifyGameDirectory(const wchar_t *directory) {
    enum { capacity = 32768 };
    if (!directory || !*directory) return game_missing;
    HANDLE heap = GetProcessHeap();
    wchar_t *path = HeapAlloc(heap, 0, capacity * 2 * sizeof(wchar_t));
    if (!path) return game_unreadable;
    DWORD length = GetFullPathNameW(directory, capacity, path, NULL);
    DWORD result = game_unreadable;
    if (!length || length >= capacity) goto done;
    if (path[length - 1] == L'\\') --length;
    if (!append(path, capacity, length, L"\\speed.exe")) goto done;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        if (missing_path(error)) result = game_missing;
        else if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION) result = game_busy;
        goto done;
    }
    if (game_running(file, path, path + capacity, capacity)) {
        CloseHandle(file);
        result = game_busy;
        goto done;
    }
    // Check for incomplete game folders before hashing a multi-megabyte image.
    result = game_data_status(path, capacity, length);
    if (result == game_ready && !compatible_game(file)) result = game_incompatible;
    CloseHandle(file);
done:
    HeapFree(heap, 0, path);
    return result;
}

static BOOL read_exact(HANDLE file, void *data, DWORD size) {
    DWORD bytes;
    return ReadFile(file, data, size, &bytes, NULL) && bytes == size;
}

typedef ULONG (WINAPI *ComputeCrc32)(ULONG, const void *, ULONG);

static DWORD load_le32(const BYTE *bytes) {
    return (DWORD)bytes[0] | ((DWORD)bytes[1] << 8) |
           ((DWORD)bytes[2] << 16) | ((DWORD)bytes[3] << 24);
}

static BOOL read_ups_number(const BYTE *patch, DWORD end, DWORD *cursor, DWORD *out) {
    ULONGLONG value = 0, weight = 1;
    for (unsigned i = 0; i < 5 && *cursor < end; ++i) {
        const BYTE byte = patch[(*cursor)++];
        value += (byte & 127u) * weight;
        if (byte & 128u) {
            if (value > MAXDWORD) return FALSE;
            *out = (DWORD)value;
            return TRUE;
        }
        weight <<= 7;
        value += weight;
    }
    return FALSE;
}

enum { track_patch_size = 5078, track_size = 532663556, track_block = 1024 * 1024,
       track_notify = 8 * track_block };

// Called synchronously on the setup thread. Each count is in bytes, with
// the final readback notification reserved for a successful checksum.
typedef void (WINAPI *TrackProgress)(DWORD written, DWORD verified, DWORD size);

typedef struct {
    BYTE patch[track_patch_size];
    struct { DWORD offset; BYTE value; } edits[track_patch_size];
    DWORD count;
    TrackProgress progress;
    BYTE block[track_block];
} TrackWork;

static BOOL decode_track_delta(TrackWork *work, DWORD end, DWORD cursor) {
    const BYTE *patch = work->patch;
    DWORD offset = 0;
    work->count = 0;
    while (cursor < end) {
        DWORD distance;
        if (offset >= track_size || !read_ups_number(patch, end, &cursor, &distance) ||
            distance >= track_size - offset || cursor == end || !patch[cursor]) return FALSE;
        offset += distance;
        while (cursor < end && patch[cursor]) {
            if (offset >= track_size) return FALSE;
            work->edits[work->count].offset = offset++;
            work->edits[work->count++].value = patch[cursor++];
        }
        if (cursor == end) return FALSE;
        ++cursor;
        ++offset;
    }
    return TRUE;
}

// Use bounded buffers in the 32-bit setup process. CopyFileW inherited the
// stock file's read-only flag, and mapping the entire copy needed 508 MiB
// of contiguous address space. Always verify the bytes read back from disk.
static BOOL write_track(HANDLE input, HANDLE output, TrackWork *work, ComputeCrc32 crc,
                        DWORD stock_crc, DWORD console_crc) {
    DWORD checksum = 0, edit = 0;
    if (work->progress) work->progress(0, 0, track_size);
    for (DWORD offset = 0; offset < track_size; ) {
        const DWORD size = min(track_block, track_size - offset);
        if (!read_exact(input, work->block, size)) return FALSE;
        checksum = crc(checksum, work->block, size);
        while (edit < work->count && work->edits[edit].offset < offset + size) {
            work->block[work->edits[edit].offset - offset] ^= work->edits[edit].value;
            ++edit;
        }
        DWORD written;
        if (!WriteFile(output, work->block, size, &written, NULL) || written != size) return FALSE;
        offset += size;
        if (work->progress && (offset == track_size || offset % track_notify == 0))
            work->progress(offset, 0, track_size);
    }
    if (edit != work->count || checksum != stock_crc || !FlushFileBuffers(output) || !seek_file(output, 0))
        return FALSE;
    checksum = 0;
    for (DWORD remaining = track_size; remaining; ) {
        const DWORD size = min(track_block, remaining);
        if (!read_exact(output, work->block, size)) return FALSE;
        checksum = crc(checksum, work->block, size);
        remaining -= size;
        if (work->progress && remaining && (track_size - remaining) % track_notify == 0)
            work->progress(track_size, track_size - remaining, track_size);
    }
    if (checksum != console_crc) return FALSE;
    if (work->progress) work->progress(track_size, track_size, track_size);
    return TRUE;
}

static BOOL stage_console_track(const wchar_t *source, const wchar_t *delta, const wchar_t *output, TrackWork *work) {
    enum { table_end = track_patch_size - 12 };
    BYTE *patch = work->patch;
    const DWORD stock_crc = 0xbd947661u, console_crc = 0xae90f386u;
    ComputeCrc32 crc = (ComputeCrc32)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlComputeCrc32");
    if (!crc) return FALSE;

    LARGE_INTEGER size;
    HANDLE file = CreateFileW(delta, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = GetFileSizeEx(file, &size) && size.QuadPart == track_patch_size && read_exact(file, patch, track_patch_size);
    CloseHandle(file);
    if (!ok || load_le32(patch) != 0x31535055u || load_le32(patch + table_end) != stock_crc ||
        load_le32(patch + table_end + 4) != console_crc ||
        crc(0, patch, track_patch_size - 4) != load_le32(patch + track_patch_size - 4)) return FALSE;

    DWORD cursor = 4, before, after;
    if (!read_ups_number(patch, table_end, &cursor, &before) || before != track_size ||
        !read_ups_number(patch, table_end, &cursor, &after) || after != track_size ||
        !decode_track_delta(work, table_end, cursor)) return FALSE;

    file = CreateFileW(source, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    ok = FALSE;
    if (GetFileSizeEx(file, &size) && size.QuadPart == track_size) {
        HANDLE target = CreateFileW(output, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_NEW,
                                    FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (target != INVALID_HANDLE_VALUE) {
            ok = write_track(file, target, work, crc, stock_crc, console_crc);
            CloseHandle(target);
            if (!ok) DeleteFileW(output);
        }
    }
    CloseHandle(file);
    return ok;
}

BOOL WINAPI StageConsoleTrackProgress(const wchar_t *source, const wchar_t *delta, const wchar_t *output,
                                      TrackProgress progress) {
    HANDLE heap = GetProcessHeap();
    TrackWork *work = HeapAlloc(heap, 0, sizeof(TrackWork));
    if (!work) return FALSE;
    work->progress = progress;
    const BOOL ok = stage_console_track(source, delta, output, work);
    HeapFree(heap, 0, work);
    return ok;
}

BOOL WINAPI StageConsoleTrack(const wchar_t *source, const wchar_t *delta, const wchar_t *output) {
    return StageConsoleTrackProgress(source, delta, output, NULL);
}

BOOL WINAPI EnableLargeAddressCopy(const wchar_t *path) {
    HANDLE file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    LARGE_INTEGER position;
    position.QuadPart = 0x11e; // COFF Characteristics in the verified PC 1.3 image
    WORD characteristics;
    DWORD written = 0;
    BOOL ok = game_image(file) == 1 &&
              SetFilePointerEx(file, position, NULL, FILE_BEGIN) &&
              read_exact(file, &characteristics, sizeof(characteristics));
    if (ok) {
        characteristics |= IMAGE_FILE_LARGE_ADDRESS_AWARE;
        position.QuadPart = 0x11e;
        ok = SetFilePointerEx(file, position, NULL, FILE_BEGIN) &&
             WriteFile(file, &characteristics, sizeof(characteristics), &written, NULL) &&
             written == sizeof(characteristics) && FlushFileBuffers(file);
    }
    position.QuadPart = 0;
    ok = ok && SetFilePointerEx(file, position, NULL, FILE_BEGIN) && game_image(file) == 2;
    CloseHandle(file);
    return ok;
}

static BOOL valid_hd_movie(HANDLE file, BOOL pal) {
    DWORD header[8];
    LARGE_INTEGER length;
    if (!GetFileSizeEx(file, &length) || length.QuadPart < sizeof(header) ||
        length.QuadPart > 0x7fffffff || !read_exact(file, header, sizeof(header)) ||
        header[0] != 0x6468564d || header[1] != sizeof(header) || header[2] != 0x56503630 ||
        !header[4] || !header[5] || header[5] > length.QuadPart || !header[7]) return FALSE;
    const DWORD width = header[3] & 0xffff, height = header[3] >> 16;
    if (!(width == 1024 && height == 576) && !(width == 1280 && height == 720) &&
        !(width == 1920 && (height == 1080 || height == 1088))) return FALSE;
    LONGLONG ntsc_error = 1001LL * header[6] - 30000LL * header[7];
    LONGLONG pal_error = (LONGLONG)header[6] - 25LL * header[7];
    if (ntsc_error < 0) ntsc_error = -ntsc_error;
    if (pal_error < 0) pal_error = -pal_error;
    if (10 * ntsc_error > 1001LL * header[7] && (!pal || 10 * pal_error > header[7])) return FALSE;

    const DWORD largest_packet = (header[5] + 3) & ~3u;
    DWORD frames = 0;
    LARGE_INTEGER pos;
    for (pos.QuadPart = sizeof(header); pos.QuadPart < length.QuadPart;) {
        DWORD packet[2];
        if (!SetFilePointerEx(file, pos, NULL, FILE_BEGIN) || !read_exact(file, packet, sizeof(packet)) ||
            packet[1] < sizeof(packet) || packet[1] > length.QuadPart - pos.QuadPart) return FALSE;
        const BOOL keyframe = packet[0] == 0x4b30564d; // MV0K
        if (keyframe || packet[0] == 0x4630564d) {   // MV0F
            const DWORD size = packet[1] - sizeof(packet);
            if (!size || size > largest_packet || (!frames && !keyframe) || ++frames > header[4]) return FALSE;
        }
        if (keyframe) {
            UCHAR frame[8];
            if (packet[1] <= sizeof(packet) + sizeof(frame) || !read_exact(file, frame, sizeof(frame)) ||
                (frame[0] & 0x80) || (frame[1] >> 3) > 8) return FALSE;
            const unsigned offset = ((frame[0] & 1) || !(frame[1] & 6)) ? 4 : 2;
            if (frame[offset] != (height + 15) / 16 || frame[offset + 1] != (width + 15) / 16) return FALSE;
        }
        pos.QuadPart += packet[1];
    }
    return frames == header[4];
}

BOOL WINAPI VerifyReplacementMovie(const wchar_t *path, BOOL pal) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    const BOOL valid = valid_hd_movie(file, pal);
    CloseHandle(file);
    return valid;
}

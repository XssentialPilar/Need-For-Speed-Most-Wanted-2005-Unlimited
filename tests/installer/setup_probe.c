// Test the same x86 private DLL as Setup without installing or starting the game.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include "../../src/runtime/nfs_game_layout.h"

enum { track_bytes = 532663556, notify_bytes = 8 * 1024 * 1024 };
static DWORD progress_thread, progress_calls, progress_position;
static BOOL progress_invalid, write_complete;

static void WINAPI package_progress(DWORD done, DWORD total) {
    if (done <= progress_position || done > total || total != 16384) progress_invalid = TRUE;
    progress_position = done;
    ++progress_calls;
}

static void WINAPI track_progress(DWORD written, DWORD verified, DWORD size) {
    const DWORD position = written + verified;
    if (GetCurrentThreadId() != progress_thread || size != track_bytes || written > size ||
        verified > size || (verified && (!write_complete || written != size)) ||
        (!progress_calls && position) || (progress_calls && position <= progress_position) ||
        position - progress_position > notify_bytes) progress_invalid = TRUE;
    if (written == size && !verified) write_complete = TRUE;
    progress_position = position;
    ++progress_calls;
}

static int check_dispatch(void) {
    static BYTE tables[0x13000];
    for (unsigned i = 0; i < sizeof(mwGameInstruments) / sizeof(mwGameInstruments[0]); ++i)
        *(DWORD *)(tables + mwGameInstruments[i].offset) = mwGameInstruments[i].method;
    if (!MwGameTables(tables)) return 106;
    DWORD *slot = (DWORD *)(tables + mwGameInstruments[0].offset);
    *slot = 0;
    if (MwGameTables(tables)) return 107;
    *slot = (DWORD)(ULONG_PTR)tables;
    if (MwGameTables(tables)) return 108;
    *slot = (DWORD)(ULONG_PTR)&GetCurrentProcessId;
    if (!MwGameTables(tables)) return 109;
    return 0;
}

int wmain(int argc, wchar_t **argv) {
    if (argc < 4) return 100;
    HMODULE dll = LoadLibraryW(argv[1]);
    if (!dll) return 101;
    if (!wcscmp(argv[2], L"tables")) return check_dispatch();
    if (!wcscmp(argv[2], L"package") && argc == 6) {
        typedef void (WINAPI *Progress)(DWORD, DWORD);
        typedef HANDLE (WINAPI *Open)(LPCWSTR, LONGLONG, LPCWSTR, Progress);
        typedef BOOL (WINAPI *Copy)(HANDLE, LPCWSTR, LONGLONG, LONGLONG);
        Open open_package = (Open)GetProcAddress(dll, "OpenResourcePackage");
        Copy copy_slice = (Copy)GetProcAddress(dll, "CopyResourceSlice");
        const LONGLONG size = 16 * 1024 * 1024;
        if (!open_package || !copy_slice) return 113;
        if (open_package(argv[3], size - 1, argv[4], NULL) ||
            open_package(argv[3], size, L"0000000000000000000000000000000000000000000000000000000000000000", NULL))
            return 114;
        HANDLE file = open_package(argv[3], size, argv[4], package_progress);
        if (!file || progress_invalid || progress_calls < 2 || progress_position != 16384) return 115;
        if (copy_slice(file, argv[5], -1, 1) || copy_slice(file, argv[5], 0, 0) ||
            copy_slice(file, argv[5], size - 1, 2) || copy_slice(file, argv[5], 1LL << 35, 8)) return 116;
        if (!copy_slice(file, argv[5], 17, size - 23) || copy_slice(file, argv[5], 2, 3)) return 117;
        CloseHandle(file);
        return 0;
    }
    if (!wcscmp(argv[2], L"check") && argc == 4) {
        typedef DWORD (WINAPI *Check)(const wchar_t *);
        Check check = (Check)GetProcAddress(dll, "VerifyGameDirectory");
        return check ? (int)check(argv[3]) : 102;
    }
    if (!wcscmp(argv[2], L"busy") && argc == 5) {
        typedef DWORD (WINAPI *Check)(const wchar_t *);
        Check check = (Check)GetProcAddress(dll, "VerifyGameDirectory");
        HANDLE held = CreateFileW(argv[4], GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (!check || held == INVALID_HANDLE_VALUE) return 110;
        const int result = (int)check(argv[3]);
        CloseHandle(held);
        return result;
    }
    if (!wcscmp(argv[2], L"track") && argc == 6) {
        typedef BOOL (WINAPI *Stage)(const wchar_t *, const wchar_t *, const wchar_t *);
        Stage stage = (Stage)GetProcAddress(dll, "StageConsoleTrack");
        return stage ? !stage(argv[3], argv[4], argv[5]) : 103;
    }
    if (!wcscmp(argv[2], L"track-progress") && argc == 6) {
        typedef void (WINAPI *Progress)(DWORD, DWORD, DWORD);
        typedef BOOL (WINAPI *Stage)(const wchar_t *, const wchar_t *, const wchar_t *, Progress);
        Stage stage = (Stage)GetProcAddress(dll, "StageConsoleTrackProgress");
        if (!stage) return 111;
        progress_thread = GetCurrentThreadId();
        const BOOL exists = GetFileAttributesW(argv[5]) != INVALID_FILE_ATTRIBUTES;
        const BOOL ok = stage(argv[3], argv[4], argv[5], track_progress);
        // A protected destination receives no callbacks. An invalid source CRC
        // completes the write pass but must never report successful readback.
        const DWORD steps = (track_bytes + notify_bytes - 1) / notify_bytes;
        const DWORD expected = exists ? 0 : ok ? 1 + 2 * steps : 1 + steps;
        if (progress_invalid || progress_calls != expected ||
            progress_position != (exists ? 0 : ok ? 2 * track_bytes : track_bytes)) return 112;
        return !ok;
    }
    if (!wcscmp(argv[2], L"laa") && argc == 4) {
        typedef BOOL (WINAPI *Enable)(const wchar_t *);
        Enable enable = (Enable)GetProcAddress(dll, "EnableLargeAddressCopy");
        return enable ? !enable(argv[3]) : 104;
    }
    return 105;
}

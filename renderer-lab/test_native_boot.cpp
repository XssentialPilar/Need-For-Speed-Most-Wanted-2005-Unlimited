// Run next to VerifyApi.exe. The isolated PC 1.3 tree belongs in ./game.
#define NOMINMAX
#define NOMINMAX
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <array>
#include <algorithm>
#include <string>
#include <windows.h>
namespace fs = std::filesystem;
// The debugger launches the module next to speed.exe. Reject stale staging
// copies so a successful run cannot accidentally certify another build.
static bool SameModule(const fs::path& stage, const fs::path& active) {
    const auto size=fs::file_size(stage);
    if (!size || size!=fs::file_size(active)) return false;
    std::ifstream a(stage,std::ios::binary), b(active,std::ios::binary);
    std::array<char,16384> left{},right{};
    for (auto remaining=size; remaining;) {
        const auto count=std::min<std::uintmax_t>(remaining,left.size());
        if (!a.read(left.data(),count) || !b.read(right.data(),count) ||
            !std::equal(left.begin(),left.begin()+count,right.begin())) return false;
        remaining-=count;
    }
    return true;
}
int wmain(int argc, wchar_t **argv) try {
    if (argc < 2 || argc > 5)
        throw std::invalid_argument("RockportNativeTest d3d11|d3d12|vulkan [--sky|--world] [--headless] [--trace]");
    const std::wstring api = argv[1];
    if (api != L"d3d11" && api != L"d3d12" && api != L"vulkan")
        throw std::invalid_argument("Invalid API");
    bool world = false, sky = false, trace = false, headless = false;
    for (int i = 2; i < argc; ++i) {
        if (!world && (!wcscmp(argv[i], L"--world") || !wcscmp(argv[i], L"--sky"))) {
            world = true;
            sky = !wcscmp(argv[i], L"--sky");
        }
        else if (!headless && !wcscmp(argv[i], L"--headless"))
            headless = true;
        else if (!trace && api == L"vulkan" && !wcscmp(argv[i], L"--trace"))
            trace = true;
        else
            throw std::invalid_argument("Invalid test option");
    }
    wchar_t path[MAX_PATH]{};
    auto len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!len || len >= MAX_PATH)
        throw std::runtime_error("Missing runner path");
    const auto root = fs::path(path).parent_path(), game = root / L"game", verifier = root / L"VerifyApi.exe";
    if (!fs::is_regular_file(game / L"NativeMaterials.dxilpack") || !fs::is_regular_file(game / L"speed.exe") ||
        !fs::is_regular_file(verifier) || !fs::is_regular_file(root / L"d3d9.dll") ||
        !fs::is_regular_file(game / L"d3d9.dll") || fs::is_symlink(game))
        throw std::runtime_error("Missing isolated runtime");
    if ((GetFileAttributesW(game.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) ||
        (GetFileAttributesW((game / L"d3d9.dll").c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) ||
        !SameModule(root / L"d3d9.dll",game / L"d3d9.dll"))
        throw std::runtime_error("Isolated native module missing, redirected or out of sync");
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t folder[96]{};
    swprintf_s(folder, L"%ls-%04u%02u%02u-%02u%02u%02u-%lu", api.c_str(), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
               t.wSecond, GetCurrentProcessId());
    const auto output = root / folder;
    if (!fs::create_directory(output))
        throw std::runtime_error("Cannot create test folder");
    std::printf("Logs: %ls\n", output.c_str());
    std::fflush(stdout);
    SetEnvironmentVariableW(L"TEMP", output.c_str());
    SetEnvironmentVariableW(L"TMP", output.c_str());
    SetEnvironmentVariableW(L"UNLIMITED_NATIVE_API", api.c_str());
    SetEnvironmentVariableW(L"UNLIMITED_NATIVE_HEADLESS", headless ? L"1" : nullptr);
    SetEnvironmentVariableW(L"UNLIMITED_VERIFY_SKY", sky ? L"1" : nullptr);
    SetEnvironmentVariableW(L"UNLIMITED_VERIFY_FE", world ? nullptr : L"1");
    SetEnvironmentVariableW(L"UNLIMITED_TRACE_VK_WSI", trace ? L"1" : nullptr);
    SetEnvironmentVariableW(L"UNLIMITED_OFFSCREEN_TEST", L"1");
    SetEnvironmentVariableW(L"UNLIMITED_ISOLATE_WINDOWS_HOOKS", L"1");
    SetEnvironmentVariableW(L"UNLIMITED_D3D12_VALIDATION", L"1");
    SetEnvironmentVariableW(L"VK_LOADER_LAYERS_DISABLE", L"~implicit~");
    auto name = L"RockportTest" + std::to_wstring(GetCurrentProcessId());
    HDESK desk = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk)
        return 81;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.lpDesktop = name.data();
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    auto log = [&](const wchar_t *file) {
        auto h = CreateFileW((output / file).c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Cannot create test log");
        return h;
    };
    si.hStdInput =
        CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    si.hStdOutput = log(L"factories.log");
    si.hStdError = log(L"errors.log");
    PROCESS_INFORMATION pi{};
    auto cmd = L"\"" + verifier.wstring() + L"\" " + api;
    if (!CreateProcessW(verifier.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, game.c_str(),
                        &si, &pi))
        throw std::runtime_error("Cannot start API verifier");
    CloseHandle(si.hStdOutput);
    CloseHandle(si.hStdError);
    CloseHandle(si.hStdInput);
    DWORD code = 83;
    if (WaitForSingleObject(pi.hProcess, world ? 220000 : 60000) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &code);
    else
        TerminateProcess(pi.hProcess, 83);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseDesktop(desk);
    std::printf("Verifier exit %lu\n", code);
    if (sky && !code && (!fs::is_regular_file(output / L"native-sky.bmp") ||
                        fs::file_size(output / L"native-sky.bmp")<=54))
        throw std::runtime_error("Missing sky capture for successful run");
    return static_cast<int>(code);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 80;
}

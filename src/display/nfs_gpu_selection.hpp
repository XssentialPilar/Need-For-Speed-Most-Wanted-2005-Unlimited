#pragma once

#include <windows.h>
#include <d3d9.h>
#include <dxgi1_6.h>
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
#include "../renderer/movies/movie_d3d.hpp"

namespace unlimited_gpu {

using movie_pass::Com;
inline constexpr UINT noOrdinal = UINT_MAX;
inline constexpr wchar_t preferenceKey[] = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
inline constexpr wchar_t setting[] = L"GraphicsAdapter";

struct Choice {
    std::wstring key, hardware, name, windowsFields;
    UINT ordinal = noOrdinal;
};

inline std::wstring HardwareKey(UINT vendor, UINT device, UINT subsystem) {
    wchar_t key[32]{};
    std::swprintf(key, std::size(key), L"%04X&%04X&%08X", vendor, device, subsystem);
    return key;
}

inline std::wstring HardwareKey(const D3DADAPTER_IDENTIFIER9& id) {
    return HardwareKey(id.VendorId, id.DeviceId, id.SubSysId);
}

inline bool SameAdapter(LUID first, LUID second) {
    return first.LowPart == second.LowPart && first.HighPart == second.HighPart;
}

inline DWORD WindowsBuild() {
    static const auto build = [] {
        using Version = LONG (WINAPI*)(OSVERSIONINFOW*);
        auto version = reinterpret_cast<Version>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
        OSVERSIONINFOW info{};
        info.dwOSVersionInfoSize = sizeof(info);
        return version && version(&info) == 0 && info.dwMajorVersion >= 10 ? info.dwBuildNumber : 0ul;
    }();
    return build;
}

inline std::wstring DevicePath(LUID luid) {
    DISPLAYCONFIG_ADAPTER_NAME adapter{};
    adapter.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_ADAPTER_NAME;
    adapter.header.size = sizeof(adapter);
    adapter.header.adapterId = luid;
    if (DisplayConfigGetDeviceInfo(&adapter.header) != ERROR_SUCCESS) return {};
    auto* path = adapter.adapterDevicePath;
    CharUpperBuffW(path, DWORD(std::wcslen(path)));
    return path;
}

inline UINT FindOrdinal(IDirect3D9* d3d, const std::wstring& hardware, IDXGIAdapter1* gpu, bool sharedId) {
    std::vector<std::string> outputs;
    if (sharedId) {
        Com<IDXGIOutput> output;
        for (UINT i = 0; gpu->EnumOutputs(i, output.Put()) == S_OK; ++i) {
            DXGI_OUTPUT_DESC desc{};
            char name[32]{};
            if (SUCCEEDED(output->GetDesc(&desc)) &&
                WideCharToMultiByte(CP_ACP, 0, desc.DeviceName, -1, name, sizeof(name), nullptr, nullptr))
                outputs.emplace_back(name);
        }
    }
    for (UINT i = 0, count = d3d->GetAdapterCount(); i < count; ++i) {
        D3DADAPTER_IDENTIFIER9 id{};
        D3DCAPS9 caps{};
        if (FAILED(d3d->GetAdapterIdentifier(i, 0, &id)) || hardware != HardwareKey(id) ||
            (sharedId && std::find(outputs.begin(), outputs.end(), id.DeviceName) == outputs.end()) ||
            !d3d->GetAdapterMonitor(i) || FAILED(d3d->GetDeviceCaps(i, D3DDEVTYPE_HAL, &caps)) ||
            caps.PixelShaderVersion < D3DPS_VERSION(2, 0)) continue;
        return i;
    }
    return noOrdinal;
}

inline LUID PreferredAdapter(IDXGIFactory6* factory, DXGI_GPU_PREFERENCE preference) {
    Com<IDXGIAdapter1> gpu;
    DXGI_ADAPTER_DESC1 desc{};
    if (factory && SUCCEEDED(factory->EnumAdapterByGpuPreference(0, preference, __uuidof(IDXGIAdapter1), gpu.AsVoid())) &&
        SUCCEEDED(gpu->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
        return desc.AdapterLuid;
    return {};
}

inline std::vector<Choice> Catalog(IDirect3D9* d3d, HMODULE dxgiLibrary) {
    std::vector<Choice> choices;
    if (!d3d) return choices;
    auto create = dxgiLibrary ? reinterpret_cast<decltype(&CreateDXGIFactory1)>(
        GetProcAddress(dxgiLibrary, "CreateDXGIFactory1")) : nullptr;
    Com<IDXGIFactory1> factory;
    struct Candidate { DXGI_ADAPTER_DESC1 desc; UINT index; std::wstring hardware; };
    std::vector<Candidate> adapters;
    if (create && SUCCEEDED(create(__uuidof(IDXGIFactory1), factory.AsVoid()))) {
        Com<IDXGIAdapter1> gpu;
        for (UINT i = 0; factory->EnumAdapters1(i, gpu.Put()) == S_OK; ++i) {
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(gpu->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                adapters.push_back({desc, i, HardwareKey(desc.VendorId, desc.DeviceId, desc.SubSysId)});
            }
        }
    }
    const DWORD build = WindowsBuild();
    Com<IDXGIFactory6> preferences;
    if (factory.Get() && build >= 19041 && build < 26100)
        factory->QueryInterface(__uuidof(IDXGIFactory6), preferences.AsVoid());
    const LUID lowPower = PreferredAdapter(preferences.Get(), DXGI_GPU_PREFERENCE_MINIMUM_POWER);
    const LUID highPower = PreferredAdapter(preferences.Get(), DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE);
    for (const auto& candidate : adapters) {
        const auto& desc = candidate.desc;
        const auto& hardware = candidate.hardware;
        const bool sharedId = std::count_if(adapters.begin(), adapters.end(), [&](const auto& other) {
            return other.hardware == hardware;
        }) > 1;
        Com<IDXGIAdapter1> gpu;
        if (sharedId && FAILED(factory->EnumAdapters1(candidate.index, gpu.Put()))) continue;
        const UINT ordinal = FindOrdinal(d3d, hardware, gpu.Get(), sharedId);
        std::wstring key = hardware;
        if (sharedId) {
            const auto path = DevicePath(desc.AdapterLuid);
            if (path.empty()) continue;
            key += L"@" + path;
        }
        std::wstring fields;
        if (build >= 26100 && !sharedId)
            fields = L"SpecificAdapter=" + hardware + L";GpuPreference=1073741824;";
        else if (ordinal == noOrdinal && (lowPower.LowPart || lowPower.HighPart) && SameAdapter(desc.AdapterLuid, lowPower))
            fields = L"GpuPreference=1;";
        else if (ordinal == noOrdinal && (highPower.LowPart || highPower.HighPart) && SameAdapter(desc.AdapterLuid, highPower))
            fields = L"GpuPreference=2;";
        if (ordinal != noOrdinal || !fields.empty())
            choices.push_back({std::move(key), hardware, desc.Description, std::move(fields), ordinal});
    }
    if (adapters.empty()) {
        for (UINT i = 0, count = d3d->GetAdapterCount(); i < count; ++i) {
            D3DADAPTER_IDENTIFIER9 id{};
            wchar_t name[std::size(id.Description)]{};
            if (FAILED(d3d->GetAdapterIdentifier(i, 0, &id)) || id.VendorId == 0x1414 ||
                !MultiByteToWideChar(CP_ACP, 0, id.Description, -1, name, std::size(name))) continue;
            auto key = HardwareKey(id);
            if (std::none_of(choices.begin(), choices.end(), [&](const auto& choice) { return key == choice.key; }) &&
                FindOrdinal(d3d, key, nullptr, false) == i)
                choices.push_back({key, key, name, {}, i});
        }
    }
    std::sort(choices.begin(), choices.end(), [](const Choice& a, const Choice& b) {
        const int order = _wcsicmp(a.name.c_str(), b.name.c_str());
        return order ? order < 0 : a.key < b.key;
    });
    return choices;
}

inline std::wstring UpdateWindowsFields(std::wstring_view existing, std::wstring_view fields) {
    std::wstring result;
    while (!existing.empty()) {
        const auto separator = existing.find(L';');
        const auto token = existing.substr(0, separator);
        const auto name = token.substr(0, token.find(L'='));
        const auto equals = [&](std::wstring_view key) {
            return name.size() == key.size() && _wcsnicmp(name.data(), key.data(), key.size()) == 0;
        };
        if (!token.empty() && !equals(L"GpuPreference") && !equals(L"SpecificAdapter")) {
            result.append(token);
            result += L';';
        }
        if (separator == std::wstring_view::npos) break;
        existing.remove_prefix(separator + 1);
    }
    result.append(fields);
    return result;
}

inline bool SaveWindowsPreference(const wchar_t* executable, std::wstring_view fields) {
    if (WindowsBuild() < 19041) return fields.empty();
    DWORD size = 0;
    const auto query = RegGetValueW(HKEY_CURRENT_USER, preferenceKey, executable, RRF_RT_REG_SZ, nullptr, nullptr, &size);
    if (query != ERROR_SUCCESS && query != ERROR_FILE_NOT_FOUND) return false;
    std::wstring existing;
    if (query == ERROR_SUCCESS) {
        existing.resize(size / sizeof(wchar_t));
        if (RegGetValueW(HKEY_CURRENT_USER, preferenceKey, executable, RRF_RT_REG_SZ, nullptr, existing.data(), &size) != ERROR_SUCCESS)
            return false;
        existing.resize(std::wcslen(existing.c_str()));
    }
    auto next = UpdateWindowsFields(existing, fields);
    if (existing == next) return true;
    HKEY key{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, preferenceKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    const auto result = next.empty() ? RegDeleteValueW(key, executable)
        : RegSetValueExW(key, executable, 0, REG_SZ, reinterpret_cast<const BYTE*>(next.c_str()),
                         DWORD((next.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return result == ERROR_SUCCESS || (next.empty() && result == ERROR_FILE_NOT_FOUND);
}

inline bool SaveChoice(const wchar_t* settings, const wchar_t* executable, const Choice* choice,
                       const std::wstring& previous) {
    if (!*settings || !*executable) return false;
    const auto key = choice ? choice->key.c_str() : nullptr;
    if (!WritePrivateProfileStringW(L"Graphics", setting, key, settings)) return false;
    if (SaveWindowsPreference(executable, choice ? std::wstring_view(choice->windowsFields) : std::wstring_view{}))
        return true;
    WritePrivateProfileStringW(L"Graphics", setting, previous.empty() ? nullptr : previous.c_str(), settings);
    return false;
}

} // namespace unlimited_gpu

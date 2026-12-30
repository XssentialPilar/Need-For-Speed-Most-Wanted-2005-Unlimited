#pragma once

#include <algorithm>
#include <windows.h>

namespace unlimited_pacing {

class FramePacer {
public:
    FramePacer() = default;
    FramePacer(const FramePacer&) = delete;
    FramePacer& operator=(const FramePacer&) = delete;
    ~FramePacer() { if (timer) CloseHandle(timer); }

    void Reset() {
        deadline = 0;
        fraction = 0;
    }

    void Wait(unsigned limit, LONGLONG frequency, bool lowCpuBudget) {
        if (limit != previousLimit) {
            Reset();
            previousLimit = limit;
        }
        if (!limit || frequency < limit) return;

        const LONGLONG interval = frequency / limit;
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        if (!deadline) deadline = now.QuadPart;
        if (now.QuadPart < deadline && !timerInitialized) InitializeTimer();
        while (now.QuadPart < deadline) {
            const auto remaining = (deadline - now.QuadPart) * 1000000 / frequency;
            if (timer && remaining > wakeMargin + 65) {
                const LONGLONG sleep = remaining - wakeMargin;
                LARGE_INTEGER due{};
                due.QuadPart = -sleep * 10;
                const auto wakeTarget = now.QuadPart + sleep * frequency / 1000000;
                const DWORD timeout = static_cast<DWORD>(remaining / 1000 + 4);
                const auto waited = SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE) ?
                    WaitForSingleObject(timer, timeout) : WAIT_FAILED;
                if (waited == WAIT_OBJECT_0) {
                    QueryPerformanceCounter(&now);
                    if (precise) {
                        const auto late = (now.QuadPart - wakeTarget) * 1000000 / frequency;
                        // Adapt to normal wake-up latency without making an isolated
                        // scheduler stall inflate the active wait for later frames.
                        const auto observed = std::clamp(late + 75, 100ll, 400ll);
                        wakeMargin = (wakeMargin * 7 + observed + 4) / 8;
                    }
                    continue;
                }
                if (waited == WAIT_FAILED) {
                    CloseHandle(timer);
                    timer = nullptr;
                }
            } else if (remaining <= 160 && !lowCpuBudget) {
                YieldProcessor();
                QueryPerformanceCounter(&now);
                continue;
            }
            if (!timer && remaining > 4000) Sleep(1);
            else SwitchToThread();
            QueryPerformanceCounter(&now);
        }

        if (now.QuadPart - deadline > interval / 11) {
            deadline = now.QuadPart;
            fraction = 0;
        }
        // Preserve the fractional counter ticks for limits such as 90 and 144.
        fraction += frequency % limit;
        deadline += interval + fraction / limit;
        fraction %= limit;
    }

private:
    void InitializeTimer() {
        using CreateTimer = HANDLE(WINAPI*)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
        const auto create = reinterpret_cast<CreateTimer>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreateWaitableTimerExW"));
        constexpr DWORD highResolution = 0x2;
        timer = create ? create(nullptr, nullptr, highResolution, TIMER_MODIFY_STATE | SYNCHRONIZE) : nullptr;
        precise = timer != nullptr;
        if (!precise) {
            timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
            wakeMargin = 2000;
        }
        timerInitialized = true;
    }

    HANDLE timer{};
    LONGLONG deadline{};
    LONGLONG fraction{};
    LONGLONG wakeMargin = 220;
    unsigned previousLimit{};
    bool timerInitialized{};
    bool precise{};
};

} // namespace unlimited_pacing

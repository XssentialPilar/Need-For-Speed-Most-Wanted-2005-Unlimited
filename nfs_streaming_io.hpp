#pragma once
#include <memory>
#include <new>
#include <utility>
#include <windows.h>

namespace unlimited_streaming {

enum class ReadResult { Pending, Complete, Failed };

// One explicit-offset read. The buffer and event outlive the kernel request,
// including cancellation during display reset. Only the caller uploads to D3D.
class ArchiveRead {
public:
    ArchiveRead() = default;
    ArchiveRead(const ArchiveRead&) = delete;
    ArchiveRead& operator=(const ArchiveRead&) = delete;
    ~ArchiveRead() { Cancel(); }

    bool Start(HANDLE archive, DWORD offset, DWORD size) {
        if (event || archive == INVALID_HANDLE_VALUE || !size) return false;
        auto storage = std::unique_ptr<BYTE[]>(new (std::nothrow) BYTE[size]);
        if (!storage) return false;
        event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!event) return false;
        file = archive;
        payload = std::move(storage);
        length = size;
        start = offset;
        operation = {};
        operation.hEvent = event;
        operation.Offset = offset;
        // Windows 7 requires this pointer even with OVERLAPPED. Poll obtains
        // the actual byte count from the completed request on every version.
        if (ReadFile(file, payload.get(), length, &compatibilityBytes, &operation) ||
            GetLastError() == ERROR_IO_PENDING) {
            state = ReadResult::Pending;
            return true;
        }
        Cancel();
        return false;
    }

    ReadResult Poll() {
        if (state != ReadResult::Pending) return state;
        DWORD count{};
        if (GetOverlappedResult(file, &operation, &count, FALSE))
            state = count == length ? ReadResult::Complete : ReadResult::Failed;
        else if (GetLastError() != ERROR_IO_INCOMPLETE)
            state = ReadResult::Failed;
        return state;
    }

    const BYTE* Data() const { return payload.get(); }
    DWORD Size() const { return length; }
    DWORD Offset() const { return start; }

    void Cancel() {
        if (!event) return;
        if (state == ReadResult::Pending) {
            CancelIoEx(file, &operation);
            DWORD count{};
            GetOverlappedResult(file, &operation, &count, TRUE);
        }
        CloseHandle(event);
        event = nullptr;
        payload.reset();
        state = ReadResult::Failed;
    }

private:
    HANDLE file = INVALID_HANDLE_VALUE, event{};
    OVERLAPPED operation{};
    std::unique_ptr<BYTE[]> payload;
    DWORD start{}, length{}, compatibilityBytes{};
    ReadResult state = ReadResult::Failed;
};

} // namespace unlimited_streaming

#pragma once
// memory.h — lang: C++17, target: Windows 10/11 x64, MSVC
// luck.asm removed — syscall stubs generated at runtime via syscall_gate.h
// TlHelp32 removed — process enum via NtQuerySystemInformation,
//                     module enum via remote PEB walk (both in memory.cpp)
#include <windows.h>
#include <atomic>
#include <cstring>
#include <winternl.h>
#include <vector>
#include <string>
#include <memory>
#include <cstddef>
#include "syscall_gate.h"


// Aggregate diagnostics for every typed remote read. A failed read still returns
// a zero-initialized value, preserving the existing call-site behavior.
struct memory_read_diagnostics_t
{
    std::uint64_t attempts = 0;
    std::uint64_t successes = 0;
    std::uint64_t failures = 0;
    std::uint64_t last_failure_address = 0;
    std::int32_t last_failure_status = 0;
    std::uint32_t last_failure_bytes = 0;
    std::uint32_t last_failure_size = 0;
};

namespace memory_read_diagnostics
{
    inline std::atomic<std::uint64_t> attempts{ 0 };
    inline std::atomic<std::uint64_t> successes{ 0 };
    inline std::atomic<std::uint64_t> failures{ 0 };
    inline std::atomic<std::uint64_t> last_failure_address{ 0 };
    inline std::atomic<std::int32_t> last_failure_status{ 0 };
    inline std::atomic<std::uint32_t> last_failure_bytes{ 0 };
    inline std::atomic<std::uint32_t> last_failure_size{ 0 };
}

class memory_t final
{
public:
    memory_t() = default;
    ~memory_t() = default;

    std::uint32_t find_process_id(const std::string& process_name);
    std::uint64_t find_module_address(const std::string& module_name);

    bool attach_to_process(const std::string& process_name);

    std::string read_string(std::uint64_t address);
    void        write_string(std::uint64_t address, const std::string& value);

    void write_buffer(std::uint64_t address, const void* buffer, std::size_t size);
    void read_buffer(std::uint64_t address, void* buffer, std::size_t size);

    template <typename T> T    read(std::uint64_t address);
    template <typename T> void write(std::uint64_t address, T value);

    std::uint32_t get_process_id();
    std::uint64_t get_module_address();
    HANDLE        get_process_handle();

    memory_read_diagnostics_t get_read_diagnostics() const
    {
        memory_read_diagnostics_t result{};
        result.attempts = memory_read_diagnostics::attempts.load();
        result.successes = memory_read_diagnostics::successes.load();
        result.failures = memory_read_diagnostics::failures.load();
        result.last_failure_address = memory_read_diagnostics::last_failure_address.load();
        result.last_failure_status = memory_read_diagnostics::last_failure_status.load();
        result.last_failure_bytes = memory_read_diagnostics::last_failure_bytes.load();
        result.last_failure_size = memory_read_diagnostics::last_failure_size.load();
        return result;
    }

private:
    std::uint32_t process_id{};
    std::uint64_t base_address{};
    HANDLE        process_handle{};
};

// ── templates inline here so every TU gets them ──────────────────────────────

template <typename T>
T memory_t::read(std::uint64_t address)
{
    T buf{};
    ULONG bytes_read = 0;
    NTSTATUS status = static_cast<NTSTATUS>(0xC0000008L); // STATUS_INVALID_HANDLE

    memory_read_diagnostics::attempts.fetch_add(1, std::memory_order_relaxed);

    if (gate::g_read_vm && process_handle && process_handle != INVALID_HANDLE_VALUE)
    {
        status = gate::g_read_vm(process_handle,
            reinterpret_cast<PVOID>(address),
            &buf,
            static_cast<ULONG>(sizeof(T)),
            &bytes_read);
    }

    if (status >= 0 && bytes_read == sizeof(T))
    {
        memory_read_diagnostics::successes.fetch_add(1, std::memory_order_relaxed);
    }
    else
    {
        // Do not let partially-read bytes masquerade as a valid value.
        std::memset(&buf, 0, sizeof(T));
        memory_read_diagnostics::failures.fetch_add(1, std::memory_order_relaxed);
        memory_read_diagnostics::last_failure_address.store(address, std::memory_order_relaxed);
        memory_read_diagnostics::last_failure_status.store(static_cast<std::int32_t>(status), std::memory_order_relaxed);
        memory_read_diagnostics::last_failure_bytes.store(bytes_read, std::memory_order_relaxed);
        memory_read_diagnostics::last_failure_size.store(static_cast<std::uint32_t>(sizeof(T)), std::memory_order_relaxed);
    }

    return buf;
}

template <typename T>
void memory_t::write(std::uint64_t address, T value)
{
    if (gate::g_write_vm)
        gate::g_write_vm(process_handle,
            reinterpret_cast<PVOID>(address),
            &value,
            static_cast<ULONG>(sizeof(T)),
            nullptr);
}

inline std::unique_ptr<memory_t> memory = std::make_unique<memory_t>();

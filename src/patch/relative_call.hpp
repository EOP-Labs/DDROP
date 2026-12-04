#pragma once

#include "pointer_hooks.hpp"
#include <asmjit/x86.h>
#include <cstring>
#include <limits>

namespace winhook {
class RelativeCall {
public:
    RelativeCall() = default;
    RelativeCall(const RelativeCall&) = delete;
    RelativeCall& operator=(const RelativeCall&) = delete;

    HookResult prepare(std::uintptr_t site, std::uintptr_t target, std::uintptr_t replacement) {
        const auto operand = site + 1;
        const auto next = operand + sizeof(LONG);
        const auto distance = static_cast<std::int64_t>(target) - static_cast<std::int64_t>(next);
        constexpr auto reach = static_cast<std::uintptr_t>((std::numeric_limits<LONG>::max)());
        if (!site || operand % alignof(LONG) || distance < -static_cast<std::int64_t>(reach) ||
            distance > static_cast<std::int64_t>(reach) || *reinterpret_cast<const std::uint8_t*>(site) != 0xe8)
        {
            return HookResult::mismatch;
        }
        LONG current = 0;
        std::memcpy(&current, reinterpret_cast<const void*>(operand), sizeof(current));
        if (current != distance)
        {
            return HookResult::mismatch;
        }
        if (operand_)
        {
            return operand_ == reinterpret_cast<volatile LONG*>(operand) ? HookResult::installed : HookResult::mismatch;
        }
        original_ = current;

        asmjit::CodeHolder code;
        if (code.init(asmjit::Environment::host()) != asmjit::Error::kOk)
        {
            return HookResult::protection;
        }
        asmjit::x86::Assembler assembler(&code);
        if (assembler.mov(asmjit::x86::rax, asmjit::imm(replacement)) != asmjit::Error::kOk ||
            assembler.jmp(asmjit::x86::rax) != asmjit::Error::kOk)
        {
            return HookResult::protection;
        }
        const auto& instructions = code.text_section()->buffer();

        const auto allocate = reinterpret_cast<decltype(&VirtualAlloc2)>(
            GetProcAddress(GetModuleHandleW(L"KernelBase.dll"), "VirtualAlloc2"));
        if (!allocate)
        {
            return HookResult::protection;
        }
        SYSTEM_INFO system{};
        GetSystemInfo(&system);
        const auto lowest = reinterpret_cast<std::uintptr_t>(system.lpMinimumApplicationAddress);
        const auto highest = reinterpret_cast<std::uintptr_t>(system.lpMaximumApplicationAddress);
        const auto granularity = static_cast<std::uintptr_t>(system.dwAllocationGranularity);
        const auto lower = next > reach ? std::max(lowest, next - reach) : lowest;
        const auto upper = std::min(highest, next + reach);
        MEM_ADDRESS_REQUIREMENTS range{
            reinterpret_cast<void*>((lower + granularity - 1) / granularity * granularity),
            reinterpret_cast<void*>((upper + 1) / granularity * granularity - 1), 0};
        MEM_EXTENDED_PARAMETER parameter{};
        parameter.Type = MemExtendedParameterAddressRequirements;
        parameter.Pointer = &range;
        auto* relay = allocate(GetCurrentProcess(), nullptr, system.dwPageSize, MEM_RESERVE | MEM_COMMIT,
                               PAGE_READWRITE, &parameter, 1);
        if (!relay)
        {
            return HookResult::protection;
        }
        std::memcpy(relay, instructions.data(), instructions.size());
        DWORD previous = 0;
        if (!VirtualProtect(relay, instructions.size(), PAGE_EXECUTE_READ, &previous) ||
            !FlushInstructionCache(GetCurrentProcess(), relay, instructions.size()))
        {
            VirtualFree(relay, 0, MEM_RELEASE);
            return HookResult::protection;
        }
        redirected_ = static_cast<LONG>(reinterpret_cast<std::intptr_t>(relay) - static_cast<std::intptr_t>(next));
        operand_ = reinterpret_cast<volatile LONG*>(operand);
        return HookResult::installed;
    }

    HookResult apply() const { return exchange(original_, redirected_); }
    HookResult restore() const { return exchange(redirected_, original_); }

private:
    HookResult exchange(LONG expected, LONG replacement) const {
        if (!operand_)
        {
            return HookResult::mismatch;
        }
        auto* region = const_cast<LONG*>(operand_);
        DWORD previous = 0;
        if (!VirtualProtect(region, sizeof(LONG), PAGE_EXECUTE_READWRITE, &previous))
        {
            return HookResult::protection;
        }
        const bool matched = InterlockedCompareExchange(operand_, replacement, expected) == expected;
        if (matched)
        {
            FlushInstructionCache(GetCurrentProcess(), region, sizeof(LONG));
        }
        DWORD ignored = 0;
        if (!VirtualProtect(region, sizeof(LONG), previous, &ignored))
        {
            if (matched)
            {
                InterlockedCompareExchange(operand_, expected, replacement);
                FlushInstructionCache(GetCurrentProcess(), region, sizeof(LONG));
            }
            VirtualProtect(region, sizeof(LONG), previous, &ignored);
            return HookResult::protection;
        }
        return matched ? HookResult::installed : HookResult::mismatch;
    }

    volatile LONG* operand_ = nullptr;
    LONG original_ = 0;
    LONG redirected_ = 0;
};
}

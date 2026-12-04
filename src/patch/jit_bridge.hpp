#pragma once

#include <asmjit/x86.h>
#include <cstdint>

namespace winhook {
class JumpBridges {
public:
    JumpBridges() : runtime_(&parameters_) {}

    template<class Function> Function add(Function destination) noexcept {
        if (!destination)
        {
            return nullptr;
        }
        asmjit::CodeHolder code;
        if (code.init(runtime_.environment()) != asmjit::Error::kOk)
        {
            return nullptr;
        }
        asmjit::x86::Assembler assembler(&code);
        if (assembler.mov(asmjit::x86::rax, asmjit::imm(reinterpret_cast<std::uintptr_t>(destination))) != asmjit::Error::kOk ||
            assembler.jmp(asmjit::x86::rax) != asmjit::Error::kOk)
        {
            return nullptr;
        }
        Function entry = nullptr;
        return runtime_.add(&entry, &code) == asmjit::Error::kOk ? entry : nullptr;
    }

private:
    static asmjit::JitAllocator::CreateParams parameters() {
        asmjit::JitAllocator::CreateParams result{};
        result.options = asmjit::JitAllocatorOptions::kUseDualMapping;
        return result;
    }
    const asmjit::JitAllocator::CreateParams parameters_ = parameters();
    asmjit::JitRuntime runtime_;
};
}

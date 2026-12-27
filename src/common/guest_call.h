#pragma once

#include "core/log.h"
#include "cpu/ee_context.h"
#include "kernel/runtime.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>

// Runs a game function to its end with these arguments (a0..a3, t0..t3) and returns what it returns, also as a float for
// functions that return one. The registers are left as they were (not cop0, the interrupts or the cycle count: those go on).
inline uint32_t call_guest(ps2::CpuContext& c, uint32_t address, std::initializer_list<uint32_t> args = {},
                           float* as_float = nullptr) {
    const ps2::RecompFn fn = c.rt->lookup_fn(address);
    if (!fn) {
        LOGW("guest call: no function at %08x", address);
        return 0;
    }
    constexpr size_t kGprs = offsetof(ps2::CpuContext, cop0), kFprs = offsetof(ps2::CpuContext, fpr);
    constexpr size_t kFprsEnd = offsetof(ps2::CpuContext, rdram);
    alignas(16) uint8_t saved[kGprs + (kFprsEnd - kFprs)];
    auto* raw = reinterpret_cast<uint8_t*>(&c);
    std::memcpy(saved, raw, kGprs);
    std::memcpy(saved + kGprs, raw + kFprs, kFprsEnd - kFprs);

    int reg = 4;
    for (const uint32_t a : args) c.gpr[reg++].s64[0] = static_cast<int32_t>(a);
    c.gpr[31].u64[0] = c.pc;
    fn(c);
    const uint32_t ret = c.gpr[2].u32[0];
    if (as_float) std::memcpy(as_float, &c.fpr[0], sizeof *as_float);
    std::memcpy(raw, saved, kGprs);
    std::memcpy(raw + kFprs, saved + kGprs, kFprsEnd - kFprs);
    return ret;
}

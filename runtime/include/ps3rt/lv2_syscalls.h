#pragma once

#include "ps3rt/ppu_context.h"

namespace ps3rt {

// Common CellOS LV2 syscall numbers (r11 holds syscall ID).
enum class Lv2Syscall : uint64_t {
    SysProcessExit = 3,
    SysTtyWrite = 403,
    SysMemoryAllocate = 348,
    SysMemoryFree = 349,
};

} // namespace ps3rt

void ps3rt_lv2_syscall(ps3rt::PpuContext& ctx, ps3rt::MemoryBus& mem);

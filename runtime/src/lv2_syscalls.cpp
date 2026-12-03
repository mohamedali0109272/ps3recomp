#include "ps3rt/lv2_syscalls.h"

#include <iostream>
#include <string>

#ifdef __ANDROID__
#include <android/log.h>
#endif

void ps3rt_lv2_syscall(ps3rt::PpuContext& ctx, ps3rt::MemoryBus& mem) {
    const uint64_t id = ctx.gpr[11];

    switch (static_cast<ps3rt::Lv2Syscall>(id)) {
    case ps3rt::Lv2Syscall::SysProcessExit: {
        ctx.exit_requested = true;
        ctx.exit_code = static_cast<int32_t>(ctx.gpr[3]);
        ctx.gpr[3] = 0;
        break;
    }
    case ps3rt::Lv2Syscall::SysTtyWrite: {
        // r3 = ch, r4 = buf vaddr, r5 = len, r6 = written_len vaddr
        const uint64_t buf_addr = ctx.gpr[4];
        const uint32_t len = static_cast<uint32_t>(ctx.gpr[5]);
        const uint64_t out_written = ctx.gpr[6];
        std::string msg(len, '\0');
        if (len > 0 && mem.read_raw(buf_addr, msg.data(), len)) {
#ifdef __ANDROID__
            __android_log_print(ANDROID_LOG_INFO, "ps3rt", "%s", msg.c_str());
#else
            std::cout << msg;
#endif
            if (out_written != 0) {
                mem.write32(out_written, len);
            }
            ctx.gpr[3] = 0; // CELL_OK
        } else {
            ctx.gpr[3] = static_cast<uint64_t>(-1);
        }
        break;
    }
    case ps3rt::Lv2Syscall::SysMemoryAllocate: {
        // r3 = size, r4 = flags, r5 = out_addr_ptr
        const uint64_t size = ctx.gpr[3];
        const uint64_t out_ptr = ctx.gpr[5];
        const uint64_t addr = mem.alloc_region(size, 0x10000);
        if (addr != 0 && out_ptr != 0) {
            mem.write32(out_ptr, static_cast<uint32_t>(addr));
            ctx.gpr[3] = 0; // CELL_OK
        } else {
            ctx.gpr[3] = static_cast<uint64_t>(-1);
        }
        break;
    }
    case ps3rt::Lv2Syscall::SysMemoryFree: {
        const uint64_t addr = ctx.gpr[3];
        ctx.gpr[3] = mem.free_region(addr) ? 0ULL : static_cast<uint64_t>(-1);
        break;
    }
    default:
        std::cerr << "[ps3rt] Unhandled LV2 syscall: " << id << "\n";
        ctx.gpr[3] = static_cast<uint64_t>(-1);
        break;
    }
}

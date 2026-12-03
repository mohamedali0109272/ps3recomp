#include "ps3rt/spu_core.h"

#include <algorithm>
#include <cstring>

namespace ps3rt {

namespace {

inline int32_t sign_ext(uint32_t v, int bits) {
    const uint32_t shift = 32 - bits;
    return static_cast<int32_t>(v << shift) >> shift;
}

inline uint32_t bswap32(uint32_t v) {
    return ((v & 0xFF000000u) >> 24) |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x000000FFu) << 24);
}

} // namespace

SpuCore::SpuCore() {
    reset();
}

void SpuCore::reset() {
    gpr.fill(Vector128{});
    ls.fill(0);
    pc = 0;
    stopped = false;
    stop_signal = 0;
    mfc_lsa_ = 0;
    mfc_eah_ = 0;
    mfc_eal_ = 0;
    mfc_size_ = 0;
    mfc_tag_ = 0;
}

void SpuCore::load_local_store(uint32_t ls_addr, const void* data, size_t len) {
    const uint32_t masked = ls_addr & (SPU_LS_SIZE - 1);
    const size_t n = std::min(len, SPU_LS_SIZE - masked);
    std::memcpy(ls.data() + masked, data, n);
}

uint32_t SpuCore::read_ls32(uint32_t ls_addr) const {
    const uint32_t masked = (ls_addr & (SPU_LS_SIZE - 1)) & ~3u;
    uint32_t raw = 0;
    std::memcpy(&raw, ls.data() + masked, sizeof(raw));
    return bswap32(raw);
}

void SpuCore::write_ls32(uint32_t ls_addr, uint32_t val) {
    const uint32_t masked = (ls_addr & (SPU_LS_SIZE - 1)) & ~3u;
    const uint32_t be = bswap32(val);
    std::memcpy(ls.data() + masked, &be, sizeof(be));
}

Vector128 SpuCore::read_ls128(uint32_t ls_addr) const {
    const uint32_t aligned = (ls_addr & (SPU_LS_SIZE - 1)) & ~0xFu;
    Vector128 v;
    v.u32[0] = read_ls32(aligned + 0);
    v.u32[1] = read_ls32(aligned + 4);
    v.u32[2] = read_ls32(aligned + 8);
    v.u32[3] = read_ls32(aligned + 12);
    return v;
}

void SpuCore::write_ls128(uint32_t ls_addr, const Vector128& val) {
    const uint32_t aligned = (ls_addr & (SPU_LS_SIZE - 1)) & ~0xFu;
    write_ls32(aligned + 0, val.u32[0]);
    write_ls32(aligned + 4, val.u32[1]);
    write_ls32(aligned + 8, val.u32[2]);
    write_ls32(aligned + 12, val.u32[3]);
}

void SpuCore::execute_mfc_cmd(uint32_t cmd, MemoryBus& main_mem) {
    const uint64_t ea = (static_cast<uint64_t>(mfc_eah_) << 32) | mfc_eal_;
    const uint32_t size = std::min<uint32_t>(mfc_size_, 16384u);
    const uint32_t lsa = mfc_lsa_ & (SPU_LS_SIZE - 1);

    if (cmd == 0x40u || cmd == 0x44u) { // MFC_GET / MFC_GETB
        if (lsa + size <= SPU_LS_SIZE) {
            main_mem.read_raw(ea, ls.data() + lsa, size);
        }
    } else if (cmd == 0x20u || cmd == 0x24u) { // MFC_PUT / MFC_PUTB
        if (lsa + size <= SPU_LS_SIZE) {
            main_mem.write_raw(ea, ls.data() + lsa, size);
        }
    }
}

bool SpuCore::step(MemoryBus& main_mem) {
    if (stopped) {
        return false;
    }

    const uint32_t insn = read_ls32(pc);
    uint32_t next_pc = (pc + 4) & (SPU_LS_SIZE - 1);

    const uint32_t rt = insn & 0x7Fu;
    const uint32_t ra = (insn >> 7) & 0x7Fu;
    const uint32_t rb = (insn >> 14) & 0x7Fu;

    const uint32_t op7 = (insn >> 25) & 0x7Fu;
    const uint32_t op8 = (insn >> 24) & 0xFFu;
    const uint32_t op9 = (insn >> 23) & 0x1FFu;
    const uint32_t op11 = (insn >> 21) & 0x7FFu;

    if (op11 == 0x000u) { // stop
        stopped = true;
        stop_signal = insn & 0x3FFFu;
        pc = next_pc;
        return false;
    } else if (op7 == 0x21u) { // ila rt, i18
        const uint32_t i18 = (insn >> 7) & 0x3FFFFu;
        gpr[rt].u32[0] = i18;
        gpr[rt].u32[1] = i18;
        gpr[rt].u32[2] = i18;
        gpr[rt].u32[3] = i18;
    } else if (op9 == 0x081u) { // il rt, s16
        const int32_t s16 = sign_ext((insn >> 7) & 0xFFFFu, 16);
        for (int i = 0; i < 4; ++i) gpr[rt].s32[i] = s16;
    } else if (op9 == 0x082u) { // ilhu rt, u16
        const uint32_t u16 = ((insn >> 7) & 0xFFFFu) << 16;
        for (int i = 0; i < 4; ++i) gpr[rt].u32[i] = u16;
    } else if (op9 == 0x083u) { // ilh rt, u16
        const uint32_t u16 = (insn >> 7) & 0xFFFFu;
        const uint32_t packed = (u16 << 16) | u16;
        for (int i = 0; i < 4; ++i) gpr[rt].u32[i] = packed;
    } else if (op8 == 0x34u) { // lqd rt, s10(ra)
        const int32_t s10 = sign_ext((insn >> 14) & 0x3FFu, 10) << 4;
        gpr[rt] = read_ls128(static_cast<uint32_t>(static_cast<int32_t>(gpr[ra].u32[0]) + s10));
    } else if (op8 == 0x24u) { // stqd rt, s10(ra)
        const int32_t s10 = sign_ext((insn >> 14) & 0x3FFu, 10) << 4;
        write_ls128(static_cast<uint32_t>(static_cast<int32_t>(gpr[ra].u32[0]) + s10), gpr[rt]);
    } else if (op8 == 0x1Cu) { // ai rt, ra, s10
        const int32_t s10 = sign_ext((insn >> 14) & 0x3FFu, 10);
        for (int i = 0; i < 4; ++i) gpr[rt].s32[i] = gpr[ra].s32[i] + s10;
    } else if (op9 == 0x064u) { // br s16
        const int32_t off = sign_ext((insn >> 7) & 0xFFFFu, 16) << 2;
        next_pc = static_cast<uint32_t>(static_cast<int32_t>(pc) + off) & (SPU_LS_SIZE - 1);
    } else if (op9 == 0x066u) { // brsl rt, s16
        const int32_t off = sign_ext((insn >> 7) & 0xFFFFu, 16) << 2;
        gpr[rt] = Vector128{};
        gpr[rt].u32[0] = next_pc;
        next_pc = static_cast<uint32_t>(static_cast<int32_t>(pc) + off) & (SPU_LS_SIZE - 1);
    } else if (op9 == 0x040u) { // brz rt, s16
        if (gpr[rt].u32[0] == 0) {
            const int32_t off = sign_ext((insn >> 7) & 0xFFFFu, 16) << 2;
            next_pc = static_cast<uint32_t>(static_cast<int32_t>(pc) + off) & (SPU_LS_SIZE - 1);
        }
    } else if (op9 == 0x042u) { // brnz rt, s16
        if (gpr[rt].u32[0] != 0) {
            const int32_t off = sign_ext((insn >> 7) & 0xFFFFu, 16) << 2;
            next_pc = static_cast<uint32_t>(static_cast<int32_t>(pc) + off) & (SPU_LS_SIZE - 1);
        }
    } else if (op11 == 0x0C0u) { // a rt, ra, rb
        for (int i = 0; i < 4; ++i) gpr[rt].u32[i] = gpr[ra].u32[i] + gpr[rb].u32[i];
    } else if (op11 == 0x040u) { // sf rt, ra, rb
        for (int i = 0; i < 4; ++i) gpr[rt].u32[i] = gpr[rb].u32[i] - gpr[ra].u32[i];
    } else if (op11 == 0x0C1u) { // and rt, ra, rb
        gpr[rt] = vec_and(gpr[ra], gpr[rb]);
    } else if (op11 == 0x041u) { // or rt, ra, rb
        gpr[rt] = vec_or(gpr[ra], gpr[rb]);
    } else if (op11 == 0x241u) { // xor rt, ra, rb
        gpr[rt] = vec_xor(gpr[ra], gpr[rb]);
    } else if (op11 == 0x2C4u) { // fa rt, ra, rb
        gpr[rt] = vec_add_f32(gpr[ra], gpr[rb]);
    } else if (op11 == 0x2C5u) { // fs rt, ra, rb
        gpr[rt] = vec_sub_f32(gpr[ra], gpr[rb]);
    } else if (op11 == 0x2C6u) { // fm rt, ra, rb
        for (int i = 0; i < 4; ++i) gpr[rt].f32[i] = gpr[ra].f32[i] * gpr[rb].f32[i];
    } else if (op11 == 0x1A8u) { // bi ra
        next_pc = gpr[ra].u32[0] & (SPU_LS_SIZE - 1) & ~3u;
    } else if (op11 == 0x10Du) { // wrch ca, rt (ra field encodes channel)
        const uint32_t val = gpr[rt].u32[0];
        switch (ra) {
        case 16: mfc_lsa_ = val; break;
        case 17: mfc_eah_ = val; break;
        case 18: mfc_eal_ = val; break;
        case 19: mfc_size_ = val; break;
        case 20: mfc_tag_ = val; break;
        case 21: execute_mfc_cmd(val, main_mem); break;
        default: break;
        }
    } else if (op11 == 0x001u || op11 == 0x201u) { // lnop / nop
        // No-op
    } else {
        stopped = true;
        pc = next_pc;
        return false;
    }

    pc = next_pc;
    return true;
}

uint32_t SpuCore::run(MemoryBus& main_mem, uint32_t max_steps) {
    uint32_t steps = 0;
    while (steps < max_steps && step(main_mem)) {
        ++steps;
    }
    return steps;
}

} // namespace ps3rt

#pragma once

#include <cstdint>
#include <string>

namespace ps3recomp {

enum class PpcOpcode {
    Unknown = 0,
    Nop,
    Addi,
    Addis,
    Add,
    Subf,
    Or,
    Ori,
    Oris,
    Xor,
    Xori,
    And,
    AndiDot,
    Mulli,
    Mullw,
    Divw,
    Rlwinm,
    Slw,
    Srw,
    Sld,
    Srd,
    Extsb,
    Extsh,
    Extsw,
    Cmpwi,
    Cmplwi,
    Cmp,
    Cmpl,
    Lwz,
    Lwzu,
    Stw,
    Stwu,
    Lhz,
    Sth,
    Lbz,
    Stb,
    Ld,
    Std,
    Stdu,
    B,
    Bc,
    Bclr,
    Bcctr,
    Mfspr,
    Mtspr,
    Sc,
    // Floating-Point (FPU)
    Lfs,
    Lfd,
    Stfs,
    Stfd,
    Fadds,
    Fadd,
    Fsubs,
    Fsub,
    Fmuls,
    Fmul,
    Fdivs,
    Fdiv,
    Fmr,
    Fcmpu,
    // AltiVec / VMX
    Lvx,
    Stvx,
    Vaddfp,
    Vsubfp,
    Vmaddfp,
    Vand,
    Vor,
    Vxor,
    Vspltisw,
};

struct PpcInsn {
    uint64_t addr = 0;
    uint32_t raw = 0;
    PpcOpcode op = PpcOpcode::Unknown;

    uint8_t rd = 0;   // Destination / source register (bits 6..10)
    uint8_t ra = 0;   // Base / source register (bits 11..15)
    uint8_t rb = 0;   // Source register (bits 16..20)
    uint8_t rc_reg = 0; // 4th register (A-form FPU / VA-form VMX, bits 21..25)
    uint8_t crf = 0;  // Condition register field (0..7)
    uint8_t bo = 0;   // Branch options
    uint8_t bi = 0;   // Branch condition bit
    uint8_t sh = 0;   // Shift amount (rlwinm)
    uint8_t mb = 0;   // Mask begin (rlwinm)
    uint8_t me = 0;   // Mask end (rlwinm)
    uint16_t spr = 0; // Special-purpose register (decoded)
    int32_t simm = 0; // Sign-extended immediate
    uint32_t uimm = 0;// Zero-extended immediate
    int64_t target = 0; // Branch target address (for B/Bc)
    bool lk = false;  // Link bit (sets LR)
    bool aa = false;  // Absolute address bit
    bool rc = false;  // Record bit (updates CR0)
    bool is_64bit = false;
};

class PpcDecoder {
public:
    static PpcInsn decode(uint64_t addr, uint32_t raw);
    static std::string format(const PpcInsn& insn);
};

} // namespace ps3recomp

#include "ps3recomp/ppc_decoder.h"

#include <sstream>

namespace ps3recomp {

namespace {

inline int32_t sign_extend(uint32_t val, int bits) {
    const uint32_t shift = 32 - bits;
    return static_cast<int32_t>(val << shift) >> shift;
}

inline uint16_t decode_spr(uint32_t raw) {
    const uint16_t lo = static_cast<uint16_t>((raw >> 16) & 0x1F);
    const uint16_t hi = static_cast<uint16_t>((raw >> 11) & 0x1F);
    return static_cast<uint16_t>((lo << 5) | hi);
}

} // namespace

PpcInsn PpcDecoder::decode(uint64_t addr, uint32_t raw) {
    PpcInsn out;
    out.addr = addr;
    out.raw = raw;

    if (raw == 0x60000000u) {
        out.op = PpcOpcode::Nop;
        return out;
    }

    const uint32_t primary = (raw >> 26) & 0x3Fu;
    out.rd = static_cast<uint8_t>((raw >> 21) & 0x1Fu);
    out.ra = static_cast<uint8_t>((raw >> 16) & 0x1Fu);
    out.rb = static_cast<uint8_t>((raw >> 11) & 0x1Fu);
    out.rc_reg = static_cast<uint8_t>((raw >> 6) & 0x1Fu);
    out.uimm = raw & 0xFFFFu;
    out.simm = sign_extend(out.uimm, 16);
    out.lk = (raw & 1u) != 0;
    out.aa = (raw & 2u) != 0;
    out.rc = (raw & 1u) != 0;

    switch (primary) {
    case 4: { // AltiVec / VMX (VA / VX-form)
        const uint32_t xo_6 = raw & 0x3Fu;
        const uint32_t xo_11 = raw & 0x7FFu;
        if (xo_6 == 46) {
            out.op = PpcOpcode::Vmaddfp;
        } else if (xo_11 == 10) {
            out.op = PpcOpcode::Vaddfp;
        } else if (xo_11 == 74) {
            out.op = PpcOpcode::Vsubfp;
        } else if (xo_11 == 1028) {
            out.op = PpcOpcode::Vand;
        } else if (xo_11 == 1156) {
            out.op = PpcOpcode::Vor;
        } else if (xo_11 == 1284) {
            out.op = PpcOpcode::Vxor;
        } else if (xo_11 == 908) {
            out.op = PpcOpcode::Vspltisw;
            out.simm = sign_extend(out.ra, 5);
        }
        break;
    }
    case 7: // mulli
        out.op = PpcOpcode::Mulli;
        break;
    case 10: // cmpli
        out.op = PpcOpcode::Cmplwi;
        out.crf = static_cast<uint8_t>((raw >> 23) & 0x7u);
        out.is_64bit = ((raw >> 21) & 0x1u) != 0;
        break;
    case 11: // cmpi
        out.op = PpcOpcode::Cmpwi;
        out.crf = static_cast<uint8_t>((raw >> 23) & 0x7u);
        out.is_64bit = ((raw >> 21) & 0x1u) != 0;
        break;
    case 14: // addi / li
        out.op = PpcOpcode::Addi;
        break;
    case 15: // addis / lis
        out.op = PpcOpcode::Addis;
        break;
    case 16: { // bc / bcl / bca / bcla
        out.op = PpcOpcode::Bc;
        out.bo = out.rd;
        out.bi = out.ra;
        const int32_t bd = sign_extend(raw & 0xFFFCu, 16);
        out.target = out.aa ? bd : static_cast<int64_t>(addr) + bd;
        break;
    }
    case 17: // sc
        if ((raw & 0x2u) != 0) {
            out.op = PpcOpcode::Sc;
        }
        break;
    case 18: { // b / bl / ba / bla
        out.op = PpcOpcode::B;
        const int32_t li = sign_extend(raw & 0x03FFFFFCu, 26);
        out.target = out.aa ? li : static_cast<int64_t>(addr) + li;
        break;
    }
    case 19: { // XL-form
        const uint32_t xo = (raw >> 1) & 0x3FFu;
        out.bo = out.rd;
        out.bi = out.ra;
        if (xo == 16) {
            out.op = PpcOpcode::Bclr;
        } else if (xo == 528) {
            out.op = PpcOpcode::Bcctr;
        }
        break;
    }
    case 21: // rlwinm
        out.op = PpcOpcode::Rlwinm;
        out.sh = static_cast<uint8_t>((raw >> 11) & 0x1Fu);
        out.mb = static_cast<uint8_t>((raw >> 6) & 0x1Fu);
        out.me = static_cast<uint8_t>((raw >> 1) & 0x1Fu);
        break;
    case 24: // ori
        out.op = PpcOpcode::Ori;
        break;
    case 25: // oris
        out.op = PpcOpcode::Oris;
        break;
    case 26: // xori
        out.op = PpcOpcode::Xori;
        break;
    case 28: // andi.
        out.op = PpcOpcode::AndiDot;
        out.rc = true;
        break;
    case 31: { // X / XO-form
        const uint32_t xo_10 = (raw >> 1) & 0x3FFu;
        const uint32_t xo_9 = (raw >> 1) & 0x1FFu;
        if (xo_10 == 0) {
            out.op = PpcOpcode::Cmp;
            out.crf = static_cast<uint8_t>((raw >> 23) & 0x7u);
            out.is_64bit = ((raw >> 21) & 0x1u) != 0;
        } else if (xo_10 == 32) {
            out.op = PpcOpcode::Cmpl;
            out.crf = static_cast<uint8_t>((raw >> 23) & 0x7u);
            out.is_64bit = ((raw >> 21) & 0x1u) != 0;
        } else if (xo_10 == 24) {
            out.op = PpcOpcode::Slw;
        } else if (xo_10 == 27) {
            out.op = PpcOpcode::Sld;
        } else if (xo_10 == 28) {
            out.op = PpcOpcode::And;
        } else if (xo_10 == 316) {
            out.op = PpcOpcode::Xor;
        } else if (xo_10 == 444) {
            out.op = PpcOpcode::Or;
        } else if (xo_10 == 536) {
            out.op = PpcOpcode::Srw;
        } else if (xo_10 == 539) {
            out.op = PpcOpcode::Srd;
        } else if (xo_10 == 922) {
            out.op = PpcOpcode::Extsh;
        } else if (xo_10 == 954) {
            out.op = PpcOpcode::Extsb;
        } else if (xo_10 == 986) {
            out.op = PpcOpcode::Extsw;
        } else if (xo_10 == 339) {
            out.op = PpcOpcode::Mfspr;
            out.spr = decode_spr(raw);
        } else if (xo_10 == 467) {
            out.op = PpcOpcode::Mtspr;
            out.spr = decode_spr(raw);
        } else if (xo_10 == 103) {
            out.op = PpcOpcode::Lvx;
        } else if (xo_10 == 231) {
            out.op = PpcOpcode::Stvx;
        } else if (xo_9 == 235) {
            out.op = PpcOpcode::Mullw;
        } else if (xo_9 == 266) {
            out.op = PpcOpcode::Add;
        } else if (xo_9 == 40) {
            out.op = PpcOpcode::Subf;
        } else if (xo_9 == 491) {
            out.op = PpcOpcode::Divw;
        }
        break;
    }
    case 32: out.op = PpcOpcode::Lwz; break;
    case 33: out.op = PpcOpcode::Lwzu; break;
    case 34: out.op = PpcOpcode::Lbz; break;
    case 36: out.op = PpcOpcode::Stw; break;
    case 37: out.op = PpcOpcode::Stwu; break;
    case 38: out.op = PpcOpcode::Stb; break;
    case 40: out.op = PpcOpcode::Lhz; break;
    case 44: out.op = PpcOpcode::Sth; break;
    case 48: out.op = PpcOpcode::Lfs; break;
    case 50: out.op = PpcOpcode::Lfd; break;
    case 52: out.op = PpcOpcode::Stfs; break;
    case 54: out.op = PpcOpcode::Stfd; break;
    case 58: // DS-form ld
        if ((raw & 0x3u) == 0) {
            out.op = PpcOpcode::Ld;
            out.simm = sign_extend(raw & 0xFFFCu, 16);
        }
        break;
    case 59: { // Single-precision FP A-form
        const uint32_t xo_5 = (raw >> 1) & 0x1Fu;
        if (xo_5 == 18) out.op = PpcOpcode::Fdivs;
        else if (xo_5 == 20) out.op = PpcOpcode::Fsubs;
        else if (xo_5 == 21) out.op = PpcOpcode::Fadds;
        else if (xo_5 == 25) out.op = PpcOpcode::Fmuls;
        break;
    }
    case 62: // DS-form std / stdu
        if ((raw & 0x3u) == 0) {
            out.op = PpcOpcode::Std;
            out.simm = sign_extend(raw & 0xFFFCu, 16);
        } else if ((raw & 0x3u) == 1) {
            out.op = PpcOpcode::Stdu;
            out.simm = sign_extend(raw & 0xFFFCu, 16);
        }
        break;
    case 63: { // Double-precision FP
        const uint32_t xo_5 = (raw >> 1) & 0x1Fu;
        const uint32_t xo_10 = (raw >> 1) & 0x3FFu;
        if (xo_10 == 0) {
            out.op = PpcOpcode::Fcmpu;
            out.crf = static_cast<uint8_t>((raw >> 23) & 0x7u);
        } else if (xo_10 == 72) {
            out.op = PpcOpcode::Fmr;
        } else if (xo_5 == 18) {
            out.op = PpcOpcode::Fdiv;
        } else if (xo_5 == 20) {
            out.op = PpcOpcode::Fsub;
        } else if (xo_5 == 21) {
            out.op = PpcOpcode::Fadd;
        } else if (xo_5 == 25) {
            out.op = PpcOpcode::Fmul;
        }
        break;
    }
    default:
        break;
    }

    return out;
}

std::string PpcDecoder::format(const PpcInsn& insn) {
    std::ostringstream oss;
    switch (insn.op) {
    case PpcOpcode::Nop: oss << "nop"; break;
    case PpcOpcode::Addi:
        if (insn.ra == 0) oss << "li r" << +insn.rd << ", " << insn.simm;
        else oss << "addi r" << +insn.rd << ", r" << +insn.ra << ", " << insn.simm;
        break;
    case PpcOpcode::Addis:
        if (insn.ra == 0) oss << "lis r" << +insn.rd << ", 0x" << std::hex << insn.uimm;
        else oss << "addis r" << +insn.rd << ", r" << +insn.ra << ", 0x" << std::hex << insn.uimm;
        break;
    case PpcOpcode::Add: oss << "add r" << +insn.rd << ", r" << +insn.ra << ", r" << +insn.rb; break;
    case PpcOpcode::Subf: oss << "subf r" << +insn.rd << ", r" << +insn.ra << ", r" << +insn.rb; break;
    case PpcOpcode::Or: oss << "or r" << +insn.ra << ", r" << +insn.rd << ", r" << +insn.rb; break;
    case PpcOpcode::Ori: oss << "ori r" << +insn.ra << ", r" << +insn.rd << ", 0x" << std::hex << insn.uimm; break;
    case PpcOpcode::Oris: oss << "oris r" << +insn.ra << ", r" << +insn.rd << ", 0x" << std::hex << insn.uimm; break;
    case PpcOpcode::Xor: oss << "xor r" << +insn.ra << ", r" << +insn.rd << ", r" << +insn.rb; break;
    case PpcOpcode::Xori: oss << "xori r" << +insn.ra << ", r" << +insn.rd << ", 0x" << std::hex << insn.uimm; break;
    case PpcOpcode::And: oss << "and r" << +insn.ra << ", r" << +insn.rd << ", r" << +insn.rb; break;
    case PpcOpcode::AndiDot: oss << "andi. r" << +insn.ra << ", r" << +insn.rd << ", 0x" << std::hex << insn.uimm; break;
    case PpcOpcode::Mulli: oss << "mulli r" << +insn.rd << ", r" << +insn.ra << ", " << insn.simm; break;
    case PpcOpcode::Mullw: oss << "mullw r" << +insn.rd << ", r" << +insn.ra << ", r" << +insn.rb; break;
    case PpcOpcode::Divw: oss << "divw r" << +insn.rd << ", r" << +insn.ra << ", r" << +insn.rb; break;
    case PpcOpcode::Rlwinm: oss << "rlwinm r" << +insn.ra << ", r" << +insn.rd << ", " << +insn.sh << ", " << +insn.mb << ", " << +insn.me; break;
    case PpcOpcode::Slw: oss << "slw r" << +insn.ra << ", r" << +insn.rd << ", r" << +insn.rb; break;
    case PpcOpcode::Srw: oss << "srw r" << +insn.ra << ", r" << +insn.rd << ", r" << +insn.rb; break;
    case PpcOpcode::Sld: oss << "sld r" << +insn.ra << ", r" << +insn.rd << ", r" << +insn.rb; break;
    case PpcOpcode::Srd: oss << "srd r" << +insn.ra << ", r" << +insn.rd << ", r" << +insn.rb; break;
    case PpcOpcode::Extsb: oss << "extsb r" << +insn.ra << ", r" << +insn.rd; break;
    case PpcOpcode::Extsh: oss << "extsh r" << +insn.ra << ", r" << +insn.rd; break;
    case PpcOpcode::Extsw: oss << "extsw r" << +insn.ra << ", r" << +insn.rd; break;
    case PpcOpcode::Cmpwi: oss << "cmpwi cr" << +insn.crf << ", r" << +insn.ra << ", " << insn.simm; break;
    case PpcOpcode::Cmplwi: oss << "cmplwi cr" << +insn.crf << ", r" << +insn.ra << ", 0x" << std::hex << insn.uimm; break;
    case PpcOpcode::Cmp: oss << "cmp cr" << +insn.crf << ", r" << +insn.ra << ", r" << +insn.rb; break;
    case PpcOpcode::Cmpl: oss << "cmpl cr" << +insn.crf << ", r" << +insn.ra << ", r" << +insn.rb; break;
    case PpcOpcode::Lwz: oss << "lwz r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Lwzu: oss << "lwzu r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Stw: oss << "stw r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Stwu: oss << "stwu r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Lhz: oss << "lhz r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Sth: oss << "sth r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Lbz: oss << "lbz r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Stb: oss << "stb r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Ld: oss << "ld r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Std: oss << "std r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Stdu: oss << "stdu r" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::B: oss << (insn.lk ? "bl 0x" : "b 0x") << std::hex << insn.target; break;
    case PpcOpcode::Bc: oss << (insn.lk ? "bcl " : "bc ") << +insn.bo << ", " << +insn.bi << ", 0x" << std::hex << insn.target; break;
    case PpcOpcode::Bclr: oss << (insn.lk ? "blrl" : "blr"); break;
    case PpcOpcode::Bcctr: oss << (insn.lk ? "bctrl" : "bctr"); break;
    case PpcOpcode::Mfspr: oss << "mfspr r" << +insn.rd << ", " << insn.spr; break;
    case PpcOpcode::Mtspr: oss << "mtspr " << insn.spr << ", r" << +insn.rd; break;
    case PpcOpcode::Sc: oss << "sc"; break;
    case PpcOpcode::Lfs: oss << "lfs f" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Lfd: oss << "lfd f" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Stfs: oss << "stfs f" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Stfd: oss << "stfd f" << +insn.rd << ", " << insn.simm << "(r" << +insn.ra << ")"; break;
    case PpcOpcode::Fadds: oss << "fadds f" << +insn.rd << ", f" << +insn.ra << ", f" << +insn.rb; break;
    case PpcOpcode::Fadd: oss << "fadd f" << +insn.rd << ", f" << +insn.ra << ", f" << +insn.rb; break;
    case PpcOpcode::Fsubs: oss << "fsubs f" << +insn.rd << ", f" << +insn.ra << ", f" << +insn.rb; break;
    case PpcOpcode::Fsub: oss << "fsub f" << +insn.rd << ", f" << +insn.ra << ", f" << +insn.rb; break;
    case PpcOpcode::Fmuls: oss << "fmuls f" << +insn.rd << ", f" << +insn.ra << ", f" << +insn.rc_reg; break;
    case PpcOpcode::Fmul: oss << "fmul f" << +insn.rd << ", f" << +insn.ra << ", f" << +insn.rc_reg; break;
    case PpcOpcode::Fdivs: oss << "fdivs f" << +insn.rd << ", f" << +insn.ra << ", f" << +insn.rb; break;
    case PpcOpcode::Fdiv: oss << "fdiv f" << +insn.rd << ", f" << +insn.ra << ", f" << +insn.rb; break;
    case PpcOpcode::Fmr: oss << "fmr f" << +insn.rd << ", f" << +insn.rb; break;
    case PpcOpcode::Fcmpu: oss << "fcmpu cr" << +insn.crf << ", f" << +insn.ra << ", f" << +insn.rb; break;
    case PpcOpcode::Lvx: oss << "lvx v" << +insn.rd << ", r" << +insn.ra << ", r" << +insn.rb; break;
    case PpcOpcode::Stvx: oss << "stvx v" << +insn.rd << ", r" << +insn.ra << ", r" << +insn.rb; break;
    case PpcOpcode::Vaddfp: oss << "vaddfp v" << +insn.rd << ", v" << +insn.ra << ", v" << +insn.rb; break;
    case PpcOpcode::Vsubfp: oss << "vsubfp v" << +insn.rd << ", v" << +insn.ra << ", v" << +insn.rb; break;
    case PpcOpcode::Vmaddfp: oss << "vmaddfp v" << +insn.rd << ", v" << +insn.ra << ", v" << +insn.rc_reg << ", v" << +insn.rb; break;
    case PpcOpcode::Vand: oss << "vand v" << +insn.rd << ", v" << +insn.ra << ", v" << +insn.rb; break;
    case PpcOpcode::Vor: oss << "vor v" << +insn.rd << ", v" << +insn.ra << ", v" << +insn.rb; break;
    case PpcOpcode::Vxor: oss << "vxor v" << +insn.rd << ", v" << +insn.ra << ", v" << +insn.rb; break;
    case PpcOpcode::Vspltisw: oss << "vspltisw v" << +insn.rd << ", " << insn.simm; break;
    default: oss << ".long 0x" << std::hex << insn.raw; break;
    }
    return oss.str();
}

} // namespace ps3recomp

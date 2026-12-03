#include "ps3recomp/cpp_lifter.h"

#include <iomanip>
#include <sstream>
#include <unordered_set>

namespace ps3recomp {

namespace {

std::string ea_expr(uint8_t ra, int32_t simm) {
    std::ostringstream oss;
    if (ra == 0) {
        oss << "static_cast<uint64_t>(" << simm << "LL)";
    } else {
        oss << "(ctx.gpr[" << +ra << "] + static_cast<int64_t>(" << simm << "))";
    }
    return oss.str();
}

uint32_t ppc_mask32(uint8_t mb, uint8_t me) {
    uint32_t mask = 0;
    uint8_t i = mb & 31u;
    while (true) {
        mask |= (1u << (31u - i));
        if (i == (me & 31u)) break;
        i = static_cast<uint8_t>((i + 1u) & 31u);
    }
    return mask;
}

} // namespace

std::string CppLifter::lift_insn(const PpcInsn& insn) {
    std::ostringstream oss;
    oss << "// 0x" << std::hex << insn.addr << ": " << PpcDecoder::format(insn) << std::dec << "\n    ";

    switch (insn.op) {
    case PpcOpcode::Nop:
        oss << "/* nop */";
        break;
    case PpcOpcode::Addi:
        if (insn.ra == 0) {
            oss << "ctx.gpr[" << +insn.rd << "] = static_cast<uint64_t>(static_cast<int64_t>(" << insn.simm << "));";
        } else {
            oss << "ctx.gpr[" << +insn.rd << "] = ctx.gpr[" << +insn.ra << "] + static_cast<int64_t>(" << insn.simm << ");";
        }
        break;
    case PpcOpcode::Addis:
        if (insn.ra == 0) {
            oss << "ctx.gpr[" << +insn.rd << "] = static_cast<uint64_t>(static_cast<int64_t>(" << insn.simm << ") << 16);";
        } else {
            oss << "ctx.gpr[" << +insn.rd << "] = ctx.gpr[" << +insn.ra << "] + (static_cast<int64_t>(" << insn.simm << ") << 16);";
        }
        break;
    case PpcOpcode::Add:
        oss << "ctx.gpr[" << +insn.rd << "] = ctx.gpr[" << +insn.ra << "] + ctx.gpr[" << +insn.rb << "];";
        break;
    case PpcOpcode::Subf:
        oss << "ctx.gpr[" << +insn.rd << "] = ctx.gpr[" << +insn.rb << "] - ctx.gpr[" << +insn.ra << "];";
        break;
    case PpcOpcode::Or:
        oss << "ctx.gpr[" << +insn.ra << "] = ctx.gpr[" << +insn.rd << "] | ctx.gpr[" << +insn.rb << "];";
        break;
    case PpcOpcode::Ori:
        oss << "ctx.gpr[" << +insn.ra << "] = ctx.gpr[" << +insn.rd << "] | 0x" << std::hex << insn.uimm << "ULL;";
        break;
    case PpcOpcode::Oris:
        oss << "ctx.gpr[" << +insn.ra << "] = ctx.gpr[" << +insn.rd << "] | (0x" << std::hex << insn.uimm << "ULL << 16);";
        break;
    case PpcOpcode::Xor:
        oss << "ctx.gpr[" << +insn.ra << "] = ctx.gpr[" << +insn.rd << "] ^ ctx.gpr[" << +insn.rb << "];";
        break;
    case PpcOpcode::Xori:
        oss << "ctx.gpr[" << +insn.ra << "] = ctx.gpr[" << +insn.rd << "] ^ 0x" << std::hex << insn.uimm << "ULL;";
        break;
    case PpcOpcode::And:
        oss << "ctx.gpr[" << +insn.ra << "] = ctx.gpr[" << +insn.rd << "] & ctx.gpr[" << +insn.rb << "];";
        break;
    case PpcOpcode::AndiDot:
        oss << "ctx.gpr[" << +insn.ra << "] = ctx.gpr[" << +insn.rd << "] & 0x" << std::hex << insn.uimm << "ULL; "
            << "ctx.update_cr0(static_cast<int64_t>(ctx.gpr[" << std::dec << +insn.ra << "]));";
        break;
    case PpcOpcode::Mulli:
        oss << "ctx.gpr[" << +insn.rd << "] = static_cast<uint64_t>(static_cast<int64_t>(ctx.gpr[" << +insn.ra << "]) * " << insn.simm << "LL);";
        break;
    case PpcOpcode::Mullw:
        oss << "ctx.gpr[" << +insn.rd << "] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(ctx.gpr[" << +insn.ra << "])) * static_cast<int32_t>(ctx.gpr[" << +insn.rb << "]));";
        break;
    case PpcOpcode::Divw:
        oss << "{ int32_t d = static_cast<int32_t>(ctx.gpr[" << +insn.rb << "]); "
            << "ctx.gpr[" << +insn.rd << "] = d ? static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(ctx.gpr[" << +insn.ra << "]) / d)) : 0ULL; }";
        break;
    case PpcOpcode::Rlwinm: {
        const uint32_t mask = ppc_mask32(insn.mb, insn.me);
        oss << "{ uint32_t v = static_cast<uint32_t>(ctx.gpr[" << +insn.rd << "]); "
            << "uint32_t r = (" << +insn.sh << " == 0) ? v : ((v << " << +insn.sh << ") | (v >> (32 - " << +insn.sh << "))); "
            << "ctx.gpr[" << +insn.ra << "] = static_cast<uint64_t>(r & 0x" << std::hex << mask << "u); }";
        break;
    }
    case PpcOpcode::Slw:
        oss << "{ uint32_t s = static_cast<uint32_t>(ctx.gpr[" << +insn.rb << "]) & 0x3Fu; "
            << "ctx.gpr[" << +insn.ra << "] = (s < 32) ? static_cast<uint64_t>(static_cast<uint32_t>(ctx.gpr[" << +insn.rd << "]) << s) : 0ULL; }";
        break;
    case PpcOpcode::Srw:
        oss << "{ uint32_t s = static_cast<uint32_t>(ctx.gpr[" << +insn.rb << "]) & 0x3Fu; "
            << "ctx.gpr[" << +insn.ra << "] = (s < 32) ? static_cast<uint64_t>(static_cast<uint32_t>(ctx.gpr[" << +insn.rd << "]) >> s) : 0ULL; }";
        break;
    case PpcOpcode::Sld:
        oss << "{ uint32_t s = static_cast<uint32_t>(ctx.gpr[" << +insn.rb << "]) & 0x7Fu; "
            << "ctx.gpr[" << +insn.ra << "] = (s < 64) ? (ctx.gpr[" << +insn.rd << "] << s) : 0ULL; }";
        break;
    case PpcOpcode::Srd:
        oss << "{ uint32_t s = static_cast<uint32_t>(ctx.gpr[" << +insn.rb << "]) & 0x7Fu; "
            << "ctx.gpr[" << +insn.ra << "] = (s < 64) ? (ctx.gpr[" << +insn.rd << "] >> s) : 0ULL; }";
        break;
    case PpcOpcode::Extsb:
        oss << "ctx.gpr[" << +insn.ra << "] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int8_t>(ctx.gpr[" << +insn.rd << "])));";
        break;
    case PpcOpcode::Extsh:
        oss << "ctx.gpr[" << +insn.ra << "] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int16_t>(ctx.gpr[" << +insn.rd << "])));";
        break;
    case PpcOpcode::Extsw:
        oss << "ctx.gpr[" << +insn.ra << "] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(ctx.gpr[" << +insn.rd << "])));";
        break;
    case PpcOpcode::Cmpwi:
        oss << "ctx.cmp_signed(" << +insn.crf << ", static_cast<int32_t>(ctx.gpr[" << +insn.ra << "]), " << insn.simm << ");";
        break;
    case PpcOpcode::Cmplwi:
        oss << "ctx.cmp_unsigned(" << +insn.crf << ", static_cast<uint32_t>(ctx.gpr[" << +insn.ra << "]), " << insn.uimm << "u);";
        break;
    case PpcOpcode::Cmp:
        oss << "ctx.cmp_signed(" << +insn.crf << ", static_cast<int32_t>(ctx.gpr[" << +insn.ra << "]), static_cast<int32_t>(ctx.gpr[" << +insn.rb << "]));";
        break;
    case PpcOpcode::Cmpl:
        oss << "ctx.cmp_unsigned(" << +insn.crf << ", static_cast<uint32_t>(ctx.gpr[" << +insn.ra << "]), static_cast<uint32_t>(ctx.gpr[" << +insn.rb << "]));";
        break;
    case PpcOpcode::Lwz:
        oss << "ctx.gpr[" << +insn.rd << "] = mem.read32(" << ea_expr(insn.ra, insn.simm) << ");";
        break;
    case PpcOpcode::Lwzu:
        oss << "{ uint64_t ea = " << ea_expr(insn.ra, insn.simm) << "; ctx.gpr[" << +insn.rd << "] = mem.read32(ea); ctx.gpr[" << +insn.ra << "] = ea; }";
        break;
    case PpcOpcode::Stw:
        oss << "mem.write32(" << ea_expr(insn.ra, insn.simm) << ", static_cast<uint32_t>(ctx.gpr[" << +insn.rd << "]));";
        break;
    case PpcOpcode::Stwu:
        oss << "{ uint64_t ea = " << ea_expr(insn.ra, insn.simm) << "; mem.write32(ea, static_cast<uint32_t>(ctx.gpr[" << +insn.rd << "])); ctx.gpr[" << +insn.ra << "] = ea; }";
        break;
    case PpcOpcode::Lhz:
        oss << "ctx.gpr[" << +insn.rd << "] = mem.read16(" << ea_expr(insn.ra, insn.simm) << ");";
        break;
    case PpcOpcode::Sth:
        oss << "mem.write16(" << ea_expr(insn.ra, insn.simm) << ", static_cast<uint16_t>(ctx.gpr[" << +insn.rd << "]));";
        break;
    case PpcOpcode::Lbz:
        oss << "ctx.gpr[" << +insn.rd << "] = mem.read8(" << ea_expr(insn.ra, insn.simm) << ");";
        break;
    case PpcOpcode::Stb:
        oss << "mem.write8(" << ea_expr(insn.ra, insn.simm) << ", static_cast<uint8_t>(ctx.gpr[" << +insn.rd << "]));";
        break;
    case PpcOpcode::Ld:
        oss << "ctx.gpr[" << +insn.rd << "] = mem.read64(" << ea_expr(insn.ra, insn.simm) << ");";
        break;
    case PpcOpcode::Std:
        oss << "mem.write64(" << ea_expr(insn.ra, insn.simm) << ", ctx.gpr[" << +insn.rd << "]);";
        break;
    case PpcOpcode::Stdu:
        oss << "{ uint64_t ea = " << ea_expr(insn.ra, insn.simm) << "; mem.write64(ea, ctx.gpr[" << +insn.rd << "]); ctx.gpr[" << +insn.ra << "] = ea; }";
        break;
    case PpcOpcode::B:
        if (insn.lk) {
            oss << "ctx.lr = 0x" << std::hex << (insn.addr + 4) << "ULL; "
                << "ps3rt_call(ctx, mem, 0x" << insn.target << "ULL);";
        } else {
            oss << "goto loc_" << std::hex << insn.target << ";";
        }
        break;
    case PpcOpcode::Bc:
        oss << "if (ctx.eval_bc(" << +insn.bo << ", " << +insn.bi << ")) { ";
        if (insn.lk) {
            oss << "ctx.lr = 0x" << std::hex << (insn.addr + 4) << "ULL; ps3rt_call(ctx, mem, 0x" << insn.target << "ULL);";
        } else {
            oss << "goto loc_" << std::hex << insn.target << ";";
        }
        oss << " }";
        break;
    case PpcOpcode::Bclr:
        if (insn.bo == 20 && !insn.lk) {
            oss << "return;";
        } else {
            oss << "if (ctx.eval_bc(" << +insn.bo << ", " << +insn.bi << ")) { return; }";
        }
        break;
    case PpcOpcode::Bcctr:
        if (insn.lk) {
            oss << "ctx.lr = 0x" << std::hex << (insn.addr + 4) << "ULL; ps3rt_call(ctx, mem, ctx.ctr);";
        } else {
            oss << "ps3rt_call(ctx, mem, ctx.ctr); return;";
        }
        break;
    case PpcOpcode::Mfspr:
        if (insn.spr == 8) oss << "ctx.gpr[" << +insn.rd << "] = ctx.lr;";
        else if (insn.spr == 9) oss << "ctx.gpr[" << +insn.rd << "] = ctx.ctr;";
        else oss << "/* mfspr " << insn.spr << " */";
        break;
    case PpcOpcode::Mtspr:
        if (insn.spr == 8) oss << "ctx.lr = ctx.gpr[" << +insn.rd << "];";
        else if (insn.spr == 9) oss << "ctx.ctr = ctx.gpr[" << +insn.rd << "];";
        else oss << "/* mtspr " << insn.spr << " */";
        break;
    case PpcOpcode::Sc:
        oss << "ps3rt_lv2_syscall(ctx, mem);";
        break;
    case PpcOpcode::Lfs:
        oss << "ctx.fpr[" << +insn.rd << "] = static_cast<double>(mem.read_f32(" << ea_expr(insn.ra, insn.simm) << "));";
        break;
    case PpcOpcode::Lfd:
        oss << "ctx.fpr[" << +insn.rd << "] = mem.read_f64(" << ea_expr(insn.ra, insn.simm) << ");";
        break;
    case PpcOpcode::Stfs:
        oss << "mem.write_f32(" << ea_expr(insn.ra, insn.simm) << ", static_cast<float>(ctx.fpr[" << +insn.rd << "]));";
        break;
    case PpcOpcode::Stfd:
        oss << "mem.write_f64(" << ea_expr(insn.ra, insn.simm) << ", ctx.fpr[" << +insn.rd << "]);";
        break;
    case PpcOpcode::Fadds:
        oss << "ctx.fpr[" << +insn.rd << "] = static_cast<double>(static_cast<float>(ctx.fpr[" << +insn.ra << "]) + static_cast<float>(ctx.fpr[" << +insn.rb << "]));";
        break;
    case PpcOpcode::Fadd:
        oss << "ctx.fpr[" << +insn.rd << "] = ctx.fpr[" << +insn.ra << "] + ctx.fpr[" << +insn.rb << "];";
        break;
    case PpcOpcode::Fsubs:
        oss << "ctx.fpr[" << +insn.rd << "] = static_cast<double>(static_cast<float>(ctx.fpr[" << +insn.ra << "]) - static_cast<float>(ctx.fpr[" << +insn.rb << "]));";
        break;
    case PpcOpcode::Fsub:
        oss << "ctx.fpr[" << +insn.rd << "] = ctx.fpr[" << +insn.ra << "] - ctx.fpr[" << +insn.rb << "];";
        break;
    case PpcOpcode::Fmuls:
        oss << "ctx.fpr[" << +insn.rd << "] = static_cast<double>(static_cast<float>(ctx.fpr[" << +insn.ra << "]) * static_cast<float>(ctx.fpr[" << +insn.rc_reg << "]));";
        break;
    case PpcOpcode::Fmul:
        oss << "ctx.fpr[" << +insn.rd << "] = ctx.fpr[" << +insn.ra << "] * ctx.fpr[" << +insn.rc_reg << "];";
        break;
    case PpcOpcode::Fdivs:
        oss << "ctx.fpr[" << +insn.rd << "] = static_cast<double>(static_cast<float>(ctx.fpr[" << +insn.ra << "]) / static_cast<float>(ctx.fpr[" << +insn.rb << "]));";
        break;
    case PpcOpcode::Fdiv:
        oss << "ctx.fpr[" << +insn.rd << "] = ctx.fpr[" << +insn.ra << "] / ctx.fpr[" << +insn.rb << "];";
        break;
    case PpcOpcode::Fmr:
        oss << "ctx.fpr[" << +insn.rd << "] = ctx.fpr[" << +insn.rb << "];";
        break;
    case PpcOpcode::Fcmpu:
        oss << "ctx.cmp_float(" << +insn.crf << ", ctx.fpr[" << +insn.ra << "], ctx.fpr[" << +insn.rb << "]);";
        break;
    case PpcOpcode::Lvx:
        oss << "ctx.vr[" << +insn.rd << "] = mem.read_v128(" << (insn.ra == 0 ? std::string("ctx.gpr[" + std::to_string(insn.rb) + "]") : std::string("(ctx.gpr[" + std::to_string(insn.ra) + "] + ctx.gpr[" + std::to_string(insn.rb) + "])")) << ");";
        break;
    case PpcOpcode::Stvx:
        oss << "mem.write_v128(" << (insn.ra == 0 ? std::string("ctx.gpr[" + std::to_string(insn.rb) + "]") : std::string("(ctx.gpr[" + std::to_string(insn.ra) + "] + ctx.gpr[" + std::to_string(insn.rb) + "])")) << ", ctx.vr[" << +insn.rd << "]);";
        break;
    case PpcOpcode::Vaddfp:
        oss << "ctx.vr[" << +insn.rd << "] = ps3rt::vec_add_f32(ctx.vr[" << +insn.ra << "], ctx.vr[" << +insn.rb << "]);";
        break;
    case PpcOpcode::Vsubfp:
        oss << "ctx.vr[" << +insn.rd << "] = ps3rt::vec_sub_f32(ctx.vr[" << +insn.ra << "], ctx.vr[" << +insn.rb << "]);";
        break;
    case PpcOpcode::Vmaddfp:
        oss << "ctx.vr[" << +insn.rd << "] = ps3rt::vec_madd_f32(ctx.vr[" << +insn.ra << "], ctx.vr[" << +insn.rc_reg << "], ctx.vr[" << +insn.rb << "]);";
        break;
    case PpcOpcode::Vand:
        oss << "ctx.vr[" << +insn.rd << "] = ps3rt::vec_and(ctx.vr[" << +insn.ra << "], ctx.vr[" << +insn.rb << "]);";
        break;
    case PpcOpcode::Vor:
        oss << "ctx.vr[" << +insn.rd << "] = ps3rt::vec_or(ctx.vr[" << +insn.ra << "], ctx.vr[" << +insn.rb << "]);";
        break;
    case PpcOpcode::Vxor:
        oss << "ctx.vr[" << +insn.rd << "] = ps3rt::vec_xor(ctx.vr[" << +insn.ra << "], ctx.vr[" << +insn.rb << "]);";
        break;
    case PpcOpcode::Vspltisw:
        oss << "ctx.vr[" << +insn.rd << "] = ps3rt::vec_splat_s32(" << insn.simm << ");";
        break;
    default:
        oss << "ps3rt_unimplemented(0x" << std::hex << insn.addr << "ULL, 0x" << insn.raw << "u);";
        break;
    }

    return oss.str();
}

std::string CppLifter::lift_image(const Ps3ElfImage& image, const LiftOptions& opts) {
    std::ostringstream out;
    out << "// Auto-generated by ps3recomp\n"
        << "#include \"ps3rt/ppu_context.h\"\n"
        << "#include \"ps3rt/lv2_syscalls.h\"\n\n"
        << "namespace recompiled {\n\n";

    // Forward declarations
    for (const auto& fn : image.functions) {
        out << "void " << fn.name << "(ps3rt::PpuContext& ctx, ps3rt::MemoryBus& mem);\n";
    }
    out << "\n";

    // Lift each function until an unconditional return (`blr`) or max_insns_per_function.
    for (const auto& fn : image.functions) {
        out << "void " << fn.name << "(ps3rt::PpuContext& ctx, ps3rt::MemoryBus& mem) {\n";

        // Pre-scan internal branch targets so we only emit referenced labels.
        std::unordered_set<uint64_t> labels;
        std::vector<PpcInsn> insns;
        for (uint32_t i = 0; i < opts.max_insns_per_function; ++i) {
            const uint64_t pc = fn.entry_addr + static_cast<uint64_t>(i) * 4;
            uint32_t raw = 0;
            if (!image.read_u32(pc, raw)) {
                break;
            }
            PpcInsn insn = PpcDecoder::decode(pc, raw);
            if ((insn.op == PpcOpcode::B || insn.op == PpcOpcode::Bc) && !insn.lk) {
                labels.insert(static_cast<uint64_t>(insn.target));
            }
            insns.push_back(insn);
            if (insn.op == PpcOpcode::Bclr && insn.bo == 20 && !insn.lk) {
                break;
            }
        }

        for (const auto& insn : insns) {
            if (labels.count(insn.addr)) {
                out << "loc_" << std::hex << insn.addr << ":\n";
            }
            out << "    " << lift_insn(insn) << "\n";
        }
        out << "}\n\n";
    }

    // Dispatch table
    out << "void dispatch(ps3rt::PpuContext& ctx, ps3rt::MemoryBus& mem, uint64_t addr) {\n"
        << "    switch (addr) {\n";
    for (const auto& fn : image.functions) {
        out << "    case 0x" << std::hex << fn.entry_addr << "ULL: "
            << fn.name << "(ctx, mem); break;\n";
    }
    out << "    default: break;\n"
        << "    }\n"
        << "}\n\n"
        << "} // namespace recompiled\n";

    return out.str();
}

} // namespace ps3recomp

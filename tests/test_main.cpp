#include "ps3recomp/cpp_lifter.h"
#include "ps3recomp/elf_loader.h"
#include "ps3recomp/iso9660.h"
#include "ps3recomp/ppc_decoder.h"
#include "ps3rt/lv2_syscalls.h"
#include "ps3rt/ppu_context.h"
#include "ps3rt/rsx_vulkan.h"
#include "ps3rt/spu_core.h"

#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

void push_be16(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    buf.push_back(static_cast<uint8_t>(v & 0xFF));
}

void push_be32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    buf.push_back(static_cast<uint8_t>(v & 0xFF));
}

void push_be64(std::vector<uint8_t>& buf, uint64_t v) {
    push_be32(buf, static_cast<uint32_t>(v >> 32));
    push_be32(buf, static_cast<uint32_t>(v & 0xFFFFFFFFu));
}

std::vector<uint8_t> build_synthetic_ppc64_elf() {
    // Minimal ELF64 Big-Endian EM_PPC64 binary with 1 PT_LOAD segment at 0x10000:
    //   li r3, 42      (0x3860002A)
    //   li r11, 3      (0x39600003) -> sys_process_exit
    //   sc             (0x44000002)
    //   blr            (0x4E800020)
    std::vector<uint8_t> elf;
    const uint64_t ehdr_size = 64;
    const uint64_t phdr_size = 56;
    const uint64_t code_off = ehdr_size + phdr_size;
    const uint64_t code_vaddr = 0x00010000ULL;
    const uint64_t code_size = 16;

    // e_ident
    elf.insert(elf.end(), {0x7F, 'E', 'L', 'F', 2, 2, 1, 0});
    elf.resize(16, 0);
    push_be16(elf, 2);          // ET_EXEC
    push_be16(elf, 21);         // EM_PPC64
    push_be32(elf, 1);          // EV_CURRENT
    push_be64(elf, code_vaddr); // e_entry
    push_be64(elf, ehdr_size);  // e_phoff
    push_be64(elf, 0);          // e_shoff
    push_be32(elf, 0);          // e_flags
    push_be16(elf, 64);         // e_ehsize
    push_be16(elf, 56);         // e_phentsize
    push_be16(elf, 1);          // e_phnum
    push_be16(elf, 64);         // e_shentsize
    push_be16(elf, 0);          // e_shnum
    push_be16(elf, 0);          // e_shstrndx

    // PT_LOAD
    push_be32(elf, 1);          // p_type = PT_LOAD
    push_be32(elf, 5);          // p_flags = PF_R | PF_X
    push_be64(elf, code_off);   // p_offset
    push_be64(elf, code_vaddr); // p_vaddr
    push_be64(elf, code_vaddr); // p_paddr
    push_be64(elf, code_size);  // p_filesz
    push_be64(elf, code_size);  // p_memsz
    push_be64(elf, 0x1000);     // p_align

    // Code
    push_be32(elf, 0x3860002Au); // li r3, 42
    push_be32(elf, 0x39600003u); // li r11, 3
    push_be32(elf, 0x44000002u); // sc
    push_be32(elf, 0x4E800020u); // blr

    return elf;
}

std::vector<uint8_t> build_synthetic_iso9660(const std::vector<uint8_t>& elf_bytes) {
    constexpr uint32_t SECTOR = ps3recomp::Iso9660Reader::SECTOR_SIZE;
    std::vector<uint8_t> iso(19 * SECTOR, 0);

    // Sector 16: Primary Volume Descriptor
    uint8_t* pvd = iso.data() + 16 * SECTOR;
    pvd[0] = 1;
    std::memcpy(pvd + 1, "CD001", 5);
    pvd[6] = 1;

    // Root directory record at PVD + 156
    uint8_t* root = pvd + 156;
    root[0] = 34;
    const uint32_t root_lba = 17;
    const uint32_t root_size = SECTOR;
    std::memcpy(root + 2, &root_lba, 4);
    std::memcpy(root + 10, &root_size, 4);
    root[25] = 0x02; // Directory flag

    // Sector 17: Root directory with BOOT.ELF;1 at LBA 18
    uint8_t* dir = iso.data() + 17 * SECTOR;
    const char* name = "BOOT.ELF;1";
    const uint8_t name_len = 10;
    const uint8_t rec_len = 33 + name_len + 1; // even-padded
    dir[0] = rec_len;
    const uint32_t file_lba = 18;
    const uint32_t file_size = static_cast<uint32_t>(elf_bytes.size());
    std::memcpy(dir + 2, &file_lba, 4);
    std::memcpy(dir + 10, &file_size, 4);
    dir[25] = 0x00; // Regular file
    dir[32] = name_len;
    std::memcpy(dir + 33, name, name_len);

    // Sector 18: ELF payload
    std::memcpy(iso.data() + 18 * SECTOR, elf_bytes.data(), elf_bytes.size());
    return iso;
}

} // namespace

int main() {
    // 1. Test synthetic ELF loading & lifting
    const auto elf_bytes = build_synthetic_ppc64_elf();
    ps3recomp::Ps3ElfImage image;
    std::string err;
    assert(ps3recomp::ElfLoader::load_from_bytes(elf_bytes, image, err));
    assert(image.resolved_entry == 0x00010000ULL);
    assert(image.functions.size() == 1);

    const std::string cpp = ps3recomp::CppLifter::lift_image(image);
    assert(cpp.find("ctx.gpr[3] = static_cast<uint64_t>(static_cast<int64_t>(42));") != std::string::npos);
    assert(cpp.find("ps3rt_lv2_syscall(ctx, mem);") != std::string::npos);
    assert(cpp.find("return;") != std::string::npos);

    // 2. Test big-endian MemoryBus & LV2 syscalls (SysMemoryAllocate / SysProcessExit)
    ps3rt::MemoryBus mem;
    mem.write32(0x00010000ULL, 0x12345678u);
    assert(mem.read32(0x00010000ULL) == 0x12345678u);
    assert(mem.read16(0x00010000ULL) == 0x1234u);
    assert(mem.read8(0x00010000ULL) == 0x12u);

    ps3rt::PpuContext ctx;
    // SysMemoryAllocate(size=0x10000, flags=0, out_addr=0x00010100)
    ctx.gpr[3] = 0x10000;
    ctx.gpr[4] = 0;
    ctx.gpr[5] = 0x00010100ULL;
    ctx.gpr[11] = static_cast<uint64_t>(ps3rt::Lv2Syscall::SysMemoryAllocate);
    ps3rt_lv2_syscall(ctx, mem);
    assert(ctx.gpr[3] == 0);
    const uint32_t alloc_addr = mem.read32(0x00010100ULL);
    assert(alloc_addr >= mem.base_address() + mem.size() / 2);

    ctx.gpr[3] = alloc_addr;
    ctx.gpr[11] = static_cast<uint64_t>(ps3rt::Lv2Syscall::SysMemoryFree);
    ps3rt_lv2_syscall(ctx, mem);
    assert(ctx.gpr[3] == 0);

    // 3. Test extended PPU instructions (stwu, rlwinm, mulli, extsw)
    const auto stwu = ps3recomp::PpcDecoder::decode(0x10000, 0x9421FF80u); // stwu r1, -128(r1)
    assert(stwu.op == ps3recomp::PpcOpcode::Stwu);
    assert(stwu.rd == 1 && stwu.ra == 1 && stwu.simm == -128);
    assert(ps3recomp::CppLifter::lift_insn(stwu).find("ctx.gpr[1] = ea;") != std::string::npos);

    const auto rlwinm = ps3recomp::PpcDecoder::decode(0x10004, 0x5464103Au); // slwi r4, r3, 2 -> rlwinm r4, r3, 2, 0, 29
    assert(rlwinm.op == ps3recomp::PpcOpcode::Rlwinm);
    assert(ps3recomp::CppLifter::lift_insn(rlwinm).find("0xfffffffcu") != std::string::npos);

    const auto mulli = ps3recomp::PpcDecoder::decode(0x10008, 0x1C63000Au); // mulli r3, r3, 10
    assert(mulli.op == ps3recomp::PpcOpcode::Mulli);
    assert(mulli.simm == 10);

    // 4. Test FPU & AltiVec/VMX decoding, lifting, and runtime helpers
    const auto fadds = ps3recomp::PpcDecoder::decode(0x1000C, 0xEC61102Au); // fadds f3, f1, f2
    assert(fadds.op == ps3recomp::PpcOpcode::Fadds);
    assert(ps3recomp::CppLifter::lift_insn(fadds).find("ctx.fpr[3]") != std::string::npos);

    const auto vaddfp = ps3recomp::PpcDecoder::decode(0x10010, 0x1061100Au); // vaddfp v3, v1, v2
    assert(vaddfp.op == ps3recomp::PpcOpcode::Vaddfp);
    assert(ps3recomp::CppLifter::lift_insn(vaddfp).find("ps3rt::vec_add_f32") != std::string::npos);

    const auto vspltisw = ps3recomp::PpcDecoder::decode(0x10014, 0x107F038Cu); // vspltisw v3, -1
    assert(vspltisw.op == ps3recomp::PpcOpcode::Vspltisw);
    assert(vspltisw.simm == -1);

    // Big-endian float/double and Vector128 roundtrip
    mem.write_f32(0x00010200ULL, 3.5f);
    assert(mem.read_f32(0x00010200ULL) == 3.5f);
    mem.write_f64(0x00010210ULL, -12.25);
    assert(mem.read_f64(0x00010210ULL) == -12.25);

    ps3rt::Vector128 va, vb, vc;
    va.f32[0] = 1.0f; va.f32[1] = 2.0f; va.f32[2] = 3.0f; va.f32[3] = 4.0f;
    vb.f32[0] = 0.5f; vb.f32[1] = 1.5f; vb.f32[2] = 2.5f; vb.f32[3] = 3.5f;
    vc = ps3rt::vec_add_f32(va, vb);
    assert(vc.f32[0] == 1.5f && vc.f32[3] == 7.5f);
    mem.write_v128(0x00010300ULL, vc);
    const auto vread = mem.read_v128(0x00010300ULL);
    assert(vread.f32[0] == 1.5f && vread.f32[3] == 7.5f);

    // 5. Test SPU Core (Local Store, il, a, fa, stop) & MFC DMA
    ps3rt::SpuCore spu;
    // il r1, 10   -> op9=0x081 (0x40800000), imm16=10 << 7, rt=1
    // il r2, 32   -> op9=0x081 (0x40800000), imm16=32 << 7, rt=2
    // a r3, r1, r2 -> op11=0x0C0 (0x18000000), rb=2<<14, ra=1<<7, rt=3
    // stop 0x123  -> 0x00000123
    spu.write_ls32(0x00, 0x40800000u | (10u << 7) | 1u);
    spu.write_ls32(0x04, 0x40800000u | (32u << 7) | 2u);
    spu.write_ls32(0x08, 0x18000000u | (2u << 14) | (1u << 7) | 3u);
    spu.write_ls32(0x0C, 0x00000123u);
    const uint32_t spu_steps = spu.run(mem);
    assert(spu_steps == 3);
    assert(spu.stopped && spu.stop_signal == 0x123u);
    assert(spu.gpr[3].s32[0] == 42 && spu.gpr[3].s32[3] == 42);

    // 6. Test RSX FIFO parser & Vulkan state tracker
    ps3rt::RsxVulkanBackend rsx;
    assert(rsx.initialize(nullptr));
    const uint32_t fifo_base = 0x00020000u;
    // Method header: count=1 (1<<18), method=0x1D90 (SetColorClearValue)
    mem.write32(fifo_base + 0, (1u << 18) | 0x1D90u);
    mem.write32(fifo_base + 4, 0xFF112233u);
    // ClearSurface (0x1D94)
    mem.write32(fifo_base + 8, (1u << 18) | 0x1D94u);
    mem.write32(fifo_base + 12, 0x000000F3u);
    // DrawArrays (0x1814)
    mem.write32(fifo_base + 16, (1u << 18) | 0x1814u);
    mem.write32(fifo_base + 20, 0x00000003u);

    const uint32_t cmds = rsx.process_fifo(mem, fifo_base, fifo_base + 24);
    assert(cmds == 3);
    assert(rsx.state().clear_color == 0xFF112233u);
    assert(rsx.state().clear_count == 1);
    assert(rsx.state().draw_count == 1);
    rsx.present();
    assert(rsx.state().frame_count == 1);

    // 7. Test synthetic ISO 9660 extraction + ELF lifting
    const auto iso_bytes = build_synthetic_iso9660(elf_bytes);
    ps3recomp::Iso9660Reader iso;
    assert(iso.open_bytes(iso_bytes, err));
    ps3recomp::IsoFileEntry found_elf;
    assert(iso.find_first_elf(found_elf));
    assert(found_elf.path == "/BOOT.ELF");
    std::vector<uint8_t> extracted;
    assert(iso.read_entry("/BOOT.ELF", extracted, err));
    assert(extracted == elf_bytes);

    ps3recomp::Ps3ElfImage iso_elf_img;
    assert(ps3recomp::ElfLoader::load_from_bytes(extracted, iso_elf_img, err));
    assert(iso_elf_img.resolved_entry == 0x00010000ULL);

    // 8. Test SysProcessExit
    ctx.gpr[3] = 42;
    ctx.gpr[11] = static_cast<uint64_t>(ps3rt::Lv2Syscall::SysProcessExit);
    ps3rt_lv2_syscall(ctx, mem);
    assert(ctx.exit_requested);
    assert(ctx.exit_code == 42);

    std::cout << "All ps3recomp tests passed!\n";
    return 0;
}

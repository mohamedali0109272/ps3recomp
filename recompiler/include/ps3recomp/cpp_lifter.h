#pragma once

#include "ps3recomp/elf_loader.h"
#include "ps3recomp/ppc_decoder.h"

#include <string>

namespace ps3recomp {

struct LiftOptions {
    uint32_t max_insns_per_function = 4096;
};

class CppLifter {
public:
    // Generates C++20 source code for all discovered functions in the ELF image.
    static std::string lift_image(const Ps3ElfImage& image, const LiftOptions& opts = {});

    // Lifts a single decoded instruction into one or more C++ statements.
    static std::string lift_insn(const PpcInsn& insn);
};

} // namespace ps3recomp

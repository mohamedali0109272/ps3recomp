#include "ps3recomp/cpp_lifter.h"
#include "ps3recomp/elf_loader.h"
#include "ps3recomp/iso9660.h"

#include <cctype>
#include <fstream>
#include <iostream>

namespace {

bool ends_with_ci(const std::string& s, const std::string& suffix) {
    if (s.size() < suffix.size()) return false;
    const size_t off = s.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[off + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Usage: ps3recomp <input.elf|input.iso> <output.cpp> [iso_entry_path]\n";
        return 1;
    }

    const std::string input_path = argv[1];
    const std::string output_path = argv[2];
    const std::string iso_entry = (argc >= 4) ? argv[3] : "";

    ps3recomp::Ps3ElfImage image;
    std::string err;

    if (ends_with_ci(input_path, ".iso")) {
        ps3recomp::Iso9660Reader iso;
        if (!iso.open_file(input_path, err)) {
            std::cerr << "Error reading ISO: " << err << "\n";
            return 1;
        }

        std::string target_path = iso_entry;
        if (target_path.empty()) {
            ps3recomp::IsoFileEntry found;
            if (!iso.find_first_elf(found)) {
                std::cerr << "No unencrypted .elf file found in ISO image.\n";
                return 1;
            }
            target_path = found.path;
        }

        std::vector<uint8_t> elf_bytes;
        if (!iso.read_entry(target_path, elf_bytes, err)) {
            std::cerr << "Error extracting ELF from ISO: " << err << "\n";
            return 1;
        }
        std::cout << "Extracted " << target_path << " (" << elf_bytes.size() << " bytes) from ISO\n";

        if (!ps3recomp::ElfLoader::load_from_bytes(elf_bytes, image, err)) {
            std::cerr << "Error loading extracted ELF: " << err << "\n";
            return 1;
        }
    } else {
        if (!ps3recomp::ElfLoader::load_from_file(input_path, image, err)) {
            std::cerr << "Error loading ELF: " << err << "\n";
            return 1;
        }
    }

    std::cout << "Loaded PPC64 ELF: entry=0x" << std::hex << image.resolved_entry
              << ", toc=0x" << image.initial_toc
              << ", functions=" << std::dec << image.functions.size() << "\n";

    const std::string cpp = ps3recomp::CppLifter::lift_image(image);
    std::ofstream ofs(output_path);
    if (!ofs) {
        std::cerr << "Failed to open output file: " << output_path << "\n";
        return 1;
    }
    ofs << cpp;
    std::cout << "Wrote recompiled C++ to: " << output_path << "\n";
    return 0;
}

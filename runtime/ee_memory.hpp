#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace al64 {
constexpr std::size_t ee_ram_size = 32u * 1024u * 1024u;

// Only physical main RAM is mapped. MMIO, aliases, scratchpad and TLB
// translations deliberately fail until their semantics are implemented.
class EeMemory {
    std::vector<std::uint8_t> ram_ = std::vector<std::uint8_t>(ee_ram_size, 0);
    void check(std::uint32_t addr, std::size_t len) const {
        if (addr > ram_.size() || len > ram_.size() - addr)
            throw std::out_of_range("EE address outside physical RAM");
    }
public:
    void write(std::uint32_t addr, const std::uint8_t* src, std::size_t len) {
        check(addr, len);
        if (len) std::copy_n(src, len, ram_.begin() + addr);
    }
    void zero(std::uint32_t addr, std::size_t len) {
        check(addr, len);
        std::fill_n(ram_.begin() + addr, len, 0);
    }
    std::uint8_t read8(std::uint32_t addr) const {
        check(addr, 1);
        return ram_[addr];
    }
    std::uint32_t read32(std::uint32_t addr) const {
        if (addr & 3) throw std::invalid_argument("unaligned EE word");
        check(addr, 4);
        return std::uint32_t(ram_[addr]) |
              (std::uint32_t(ram_[addr+1]) << 8) |
              (std::uint32_t(ram_[addr+2]) << 16) |
              (std::uint32_t(ram_[addr+3]) << 24);
    }
};
struct LoadedElf {
    EeMemory memory;
    std::uint32_t entry;
    std::size_t segments;
    std::uint32_t image_end=0;
};
LoadedElf load_elf(const std::vector<std::uint8_t>& file);
}

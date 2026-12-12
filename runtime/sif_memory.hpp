#pragma once
#include "ee_memory.hpp"
namespace al64 {
constexpr std::size_t iop_ram_size=2u*1024u*1024u;
enum class SifDirection { ee_to_iop, iop_to_ee };
struct SifRange { std::uint32_t ee, iop, length; };
// A synchronous byte-copy primitive for future SIF transport. Not a DMA engine.
class SifMemory {
    std::vector<std::uint8_t> iop_=std::vector<std::uint8_t>(iop_ram_size,0);
public:
    std::uint8_t read_iop(std::uint32_t addr) const {return iop_.at(addr);}
    bool transfer(EeMemory& ee,SifDirection direction,SifRange range);
};
}

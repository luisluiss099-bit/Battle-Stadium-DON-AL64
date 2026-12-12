#pragma once
#include <algorithm>
#include "ee_timers.hpp"
#include "ee_gif_vif.hpp"
#include "ee_dmac.hpp"
#include "ee_sif_regs.hpp"
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace al64 {
constexpr std::size_t ee_ram_size = 32u * 1024u * 1024u;

// Direct RAM aliases only; no privilege checks, TLB, scratchpad or general MMIO.
class EeMemory {
    std::vector<std::uint8_t> ram_ = std::vector<std::uint8_t>(ee_ram_size, 0);
    EeTimers timers_;
    EeGraphicsControl graphics_;
    EeDmac dmac_;
    EeSifRegisters sif_;
    static std::uint32_t physical(std::uint32_t addr){
        if(addr>=0x80000000u&&addr<0xc0000000u)return addr&0x1fffffffu;
        return addr;
    }
    void check(std::uint32_t addr, std::size_t len) const {
        if (addr > ram_.size() || len > ram_.size() - addr)
            throw std::out_of_range("EE address outside physical RAM");
    }
public:
    EeTimers& timers(){return timers_;}
    EeGraphicsControl& graphics(){return graphics_;}
    EeDmac& dmac(){return dmac_;}
    EeSifRegisters& sif(){return sif_;}
    void write(std::uint32_t addr, const std::uint8_t* src, std::size_t len) {
        addr=physical(addr);
        if(addr==0x10004000u||addr==0x10005000u){graphics_.fifo(addr,src,len);return;}
        if((EeTimers::handles(addr)||EeGraphicsControl::handles(addr)||EeDmac::handles(addr)||EeSifRegisters::handles(addr))&&len==4){
            const auto value=std::uint32_t(src[0])|(std::uint32_t(src[1])<<8)|(std::uint32_t(src[2])<<16)|(std::uint32_t(src[3])<<24);
            if(EeTimers::handles(addr))timers_.write(addr,value);else if(EeGraphicsControl::handles(addr))graphics_.write(addr,value);else if(EeDmac::handles(addr))dmac_.write(addr,value);else sif_.set((addr-0x1000f200u)/16+1,value);return;
        }
        check(addr, len);
        if (len) std::copy_n(src, len, ram_.begin() + addr);
    }
    void zero(std::uint32_t addr, std::size_t len) {
        addr=physical(addr);check(addr, len);
        std::fill_n(ram_.begin() + addr, len, 0);
    }
    std::uint8_t read8(std::uint32_t addr) const {
        addr=physical(addr);check(addr, 1);
        return ram_[addr];
    }
    std::uint32_t read32(std::uint32_t addr) const {
        if (addr & 3) throw std::invalid_argument("unaligned EE word");
        addr=physical(addr);
        if(EeTimers::handles(addr))return timers_.read(addr);
        if(EeGraphicsControl::handles(addr))return graphics_.read(addr);
        if(EeDmac::handles(addr))return dmac_.read(addr);
        if(EeSifRegisters::handles(addr))return sif_.get((addr-0x1000f200u)/16+1);
        check(addr, 4);
        return std::uint32_t(ram_[addr]) |
              (std::uint32_t(ram_[addr+1]) << 8) |
              (std::uint32_t(ram_[addr+2]) << 16) |
              (std::uint32_t(ram_[addr+3]) << 24);
    }
};
struct RamRange {std::uint32_t begin,end;};
struct LoadedElf {
    EeMemory memory;
    std::uint32_t entry;
    std::size_t segments;
    std::uint32_t image_end=0;
    std::vector<RamRange> writable_bss{};
};
LoadedElf load_elf(const std::vector<std::uint8_t>& file);
}

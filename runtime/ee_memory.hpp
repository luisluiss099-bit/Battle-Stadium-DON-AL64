#pragma once
#include <algorithm>
#include "ee_timers.hpp"
#include "ee_gif_vif.hpp"
#include "ee_dmac.hpp"
#include "ee_sif_regs.hpp"
#include "ee_gs.hpp"
#include "ee_ipu.hpp"
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace al64 {
constexpr std::size_t ee_ram_size = 32u * 1024u * 1024u;

// Direct RAM aliases and 16 KiB scratchpad; no privilege checks or TLB.
class EeMemory {
    std::vector<std::uint8_t> ram_ = std::vector<std::uint8_t>(ee_ram_size, 0);
    std::array<std::uint8_t,16384> scratch_{};
    static bool scratch_addr(std::uint32_t addr){return addr>=0x70000000u&&addr<0x70004000u;}
    void check_scratch(std::uint32_t addr,std::size_t len)const{if(!scratch_addr(addr)||len>0x70004000u-addr)throw std::out_of_range("EE scratchpad bounds");}
    EeTimers timers_;
    EeGraphicsControl graphics_;
    EeDmac dmac_;
    EeSifRegisters sif_;
    EeGs gs_;
    EeIpu ipu_;
    std::string last_fault_;
    static std::uint32_t physical(std::uint32_t addr){
        if((addr>=0x20000000u&&addr<0x22000000u)||(addr>=0x30100000u&&addr<0x32000000u))return addr&0x01ffffffu;
        if(addr>=0x80000000u&&addr<0xc0000000u)return addr&0x1fffffffu;
        return addr;
    }
    void check(std::uint32_t addr, std::size_t len) const {
        if (addr > ram_.size() || len > ram_.size() - addr)
            throw std::out_of_range("EE address outside physical RAM");
    }
    // Walk VIF1 source-chain tags without mutating hardware state until the
    // whole stream has been consumed. Only main RAM (no SPR or REF stall).
    void vif1_chain(std::uint32_t control){
        using U=std::uint32_t;
        std::vector<std::uint8_t> stream;
        std::array<U,2> stack{};unsigned depth=0;
        U tadr=dmac_.read(0x10009030);if(tadr&0x80000000u)throw std::out_of_range("scratchpad DMA tag unsupported");
        U cursor=physical(tadr),madr=0,tag=0;bool end=false;
        auto append=[&](U p,std::size_t n){check(p,n);if(n>8*1024*1024-stream.size())throw std::out_of_range("VIF DMA stream limit");stream.insert(stream.end(),ram_.begin()+p,ram_.begin()+p+n);};
        if(dmac_.read(0x10009020)||(control&0x30))throw std::out_of_range("resumed VIF DMA unsupported");
        for(unsigned i=0;i<16384;++i){
            if(cursor&15)throw std::out_of_range("VIF DMA tag alignment");check(cursor,16);
            tag=read32(cursor);U raw=read32(cursor+4),id=(tag>>28)&7,qwc=tag&65535,bytes=qwc*16;
            if(raw&0x80000000u)throw std::out_of_range("scratchpad DMA unsupported");
            U target=physical(raw&0x7fffffffu),next=cursor+16;
            madr=(id==0||id==3||id==4)?target:next;
            if((madr&15)||id==4)throw std::out_of_range("VIF DMA payload alignment/stall");
            if(control&0x40)append(cursor+8,8);
            append(madr,bytes);madr+=bytes;
            switch(id){
            case 0:cursor=next;end=true;break;
            case 1:cursor=madr;break;
            case 2:cursor=target;break;
            case 3:cursor=next;break;
            case 5:if(depth==2)throw std::out_of_range("VIF DMA CALL stack overflow");stack[depth++]=madr;cursor=target;break;
            case 6:if(!depth){cursor=madr;end=true;}else cursor=stack[--depth];break;
            case 7:cursor=madr;end=true;break;
            default:throw std::out_of_range("VIF DMA tag unsupported");
            }
            if((control&0x80)&&(tag&0x80000000u))throw std::out_of_range("VIF DMA tag IRQ unsupported");
            if(end)break;
        }
        if(!end||depth)throw std::out_of_range("unterminated VIF DMA chain");
        auto graphics=graphics_;auto gs=gs_;
        graphics.stream(0x10005000u,stream.data(),stream.size(),&gs);
        graphics_=std::move(graphics);gs_=std::move(gs);dmac_.complete_vif1(control,tag,cursor,madr);
    }
public:
    void record_fault(const char* message){last_fault_=message;}
    const std::string& last_fault()const{return last_fault_;}
    EeTimers& timers(){return timers_;}
    EeGraphicsControl& graphics(){return graphics_;}
    EeDmac& dmac(){return dmac_;}
    EeSifRegisters& sif(){return sif_;}
    EeGs& gs(){return gs_;}
    void write(std::uint32_t addr, const std::uint8_t* src, std::size_t len) {
        addr=physical(addr);
        if(scratch_addr(addr)){check_scratch(addr,len);if(len)std::copy_n(src,len,scratch_.begin()+addr-0x70000000u);return;}
        if(EeGs::handles(addr)&&len==8&&!(addr&7)){
            std::uint64_t value=0;for(unsigned i=0;i<8;++i)value|=std::uint64_t(src[i])<<(8*i);gs_.write(addr,value);return;
        }
        if(addr==0x10004000u||addr==0x10005000u){graphics_.fifo(addr,src,len);return;}
        if(addr==0x10007010){if(ipu_.push(src,len))timers_.raise(1u<<8);return;}
        if(EeIpu::handles(addr)&&len==4){auto v=std::uint32_t(src[0])|(std::uint32_t(src[1])<<8)|(std::uint32_t(src[2])<<16)|(std::uint32_t(src[3])<<24);if(ipu_.write(addr,v))timers_.raise(1u<<8);return;}
        if((EeTimers::handles(addr)||EeGraphicsControl::handles(addr)||EeDmac::handles(addr)||EeSifRegisters::handles(addr))&&len==4){
            const auto value=std::uint32_t(src[0])|(std::uint32_t(src[1])<<8)|(std::uint32_t(src[2])<<16)|(std::uint32_t(src[3])<<24);
            if((addr==0x1000d000u||addr==0x1000d400u)&&(value&0x100)){
                if(value!=0x100u&&value!=0x101u)throw std::out_of_range("unsupported SPR DMA mode");
                const auto madr=dmac_.read(addr+0x10),sadr=dmac_.read(addr+0x80)&0x3fffu,n=dmac_.read(addr+0x20)*16;
                auto p=physical(madr);if((madr&15)||(sadr&15))throw std::out_of_range("unaligned SPR DMA");check(p,n);
                for(std::uint32_t i=0;i<n;++i){auto& b=scratch_[(sadr+i)&0x3fff];if(addr==0x1000d000u)ram_[p+i]=b;else b=ram_[p+i];}
                dmac_.complete_spr(addr==0x1000d000u?8:9,value,n);return;
            }
            if(addr==0x10009000u&&(value&~0xc0u)==0x105){vif1_chain(value);return;}
            if(addr==0x1000a000u&&value==0x101){
                auto p=physical(dmac_.read(0x1000a010)),qwc=dmac_.read(0x1000a020);
                if(!qwc||(p&15)||(graphics_.read(0x10003020)&0xau))throw std::out_of_range("unsupported GIF DMA state");
                check(p,std::size_t(qwc)*16);gs_.gif_packet(ram_.data()+p,qwc);dmac_.complete_gif(value,qwc*16);return;
            }
            if(EeTimers::handles(addr))timers_.write(addr,value);else if(EeGraphicsControl::handles(addr))graphics_.write(addr,value);else if(EeDmac::handles(addr))dmac_.write(addr,value);else sif_.set((addr-0x1000f200u)/16+1,value);return;
        }
        check(addr, len);
        if (len) std::copy_n(src, len, ram_.begin() + addr);
    }
    void zero(std::uint32_t addr, std::size_t len) {
        addr=physical(addr);if(scratch_addr(addr)){check_scratch(addr,len);std::fill_n(scratch_.begin()+addr-0x70000000u,len,0);return;}check(addr, len);
        std::fill_n(ram_.begin() + addr, len, 0);
    }
    std::uint8_t read8(std::uint32_t addr) const {
        addr=physical(addr);if(scratch_addr(addr))return scratch_[addr-0x70000000u];check(addr, 1);
        return ram_[addr];
    }
    std::uint32_t read32(std::uint32_t addr) const {
        if (addr & 3) throw std::invalid_argument("unaligned EE word");
        addr=physical(addr);
        if(scratch_addr(addr)){check_scratch(addr,4);auto p=addr-0x70000000u;return std::uint32_t(scratch_[p])|(std::uint32_t(scratch_[p+1])<<8)|(std::uint32_t(scratch_[p+2])<<16)|(std::uint32_t(scratch_[p+3])<<24);}
        if(EeGs::handles(addr))return std::uint32_t(gs_.read(addr&~7u)>>((addr&4)*8));
        if(EeIpu::handles(addr))return ipu_.read(addr);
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
    std::vector<RamRange> writable_load{}; // entire PF_W PT_LOAD, including file-backed data
};
LoadedElf load_elf(const std::vector<std::uint8_t>& file);
}

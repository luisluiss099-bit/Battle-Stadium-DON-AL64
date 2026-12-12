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
#include <optional>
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
    struct PendingGif{std::vector<std::uint8_t> bytes;std::uint32_t control,tag,next,madr;};
    std::optional<PendingGif> pending_gif_;
    void finish_pending_gif(){const auto& p=*pending_gif_;dmac_.complete_source_chain(2,p.control,p.tag,p.next,p.madr);pending_gif_.reset();}
    void send_pending_gif(EeGs& gs){const auto& p=*pending_gif_;gs.gif_packet(p.bytes.data(),p.bytes.size()/16);}
    void drain_gif(){if(pending_gif_&&!graphics_.path3_blocked()){send_pending_gif(gs_);finish_pending_gif();}}
    static std::uint32_t physical(std::uint32_t addr){
        if((addr>=0x20000000u&&addr<0x22000000u)||(addr>=0x30100000u&&addr<0x32000000u))return addr&0x01ffffffu;
        if(addr>=0x80000000u&&addr<0xc0000000u)return addr&0x1fffffffu;
        return addr;
    }
    void check(std::uint32_t addr, std::size_t len) const {
        if (addr > ram_.size() || len > ram_.size() - addr)
            throw std::out_of_range("EE address outside physical RAM");
    }
    // SPR_TO source chain: RAM tags/payload, no ASR stack or tag forwarding.
    void spr_to_chain(std::uint32_t control){
        using U=std::uint32_t;constexpr U base=0x1000d400u;
        if((control&0x70)||dmac_.read(base+0x20))throw std::out_of_range("unsupported SPR_TO chain state");
        U cursor=physical(dmac_.read(base+0x30)),sadr=dmac_.read(base+0x80)&0x3fffu,madr=0,tag=0;bool end=false;
        if(sadr&15)throw std::out_of_range("SPR_TO SADR alignment");
        auto dest=scratch_;std::size_t total=0;
        for(unsigned i=0;i<16384;++i){
            if(cursor&15)throw std::out_of_range("SPR_TO tag alignment");check(cursor,16);
            tag=read32(cursor);U raw=read32(cursor+4),id=(tag>>28)&7,bytes=(tag&65535)*16,next=cursor+16;
            if(raw&0x80000000u)throw std::out_of_range("SPR_TO scratch source unsupported");
            U target=physical(raw);madr=(id==0||id==3)?target:next;
            if((madr&15)||id==4||id==5||id==6)throw std::out_of_range("unsupported SPR_TO tag");
            check(madr,bytes);if(bytes>8*1024*1024-total)throw std::out_of_range("SPR_TO chain budget");total+=bytes;
            for(U off=0;off<bytes;++off)dest[(sadr+off)&0x3fff]=ram_[madr+off];
            sadr=(sadr+bytes)&0x3fff;madr+=bytes;
            switch(id){case 0:cursor=next;end=true;break;case 1:cursor=madr;break;case 2:cursor=target;break;case 3:cursor=next;break;case 7:cursor=madr;end=true;break;default:throw std::out_of_range("SPR_TO tag ID");}
            if((control&0x80)&&(tag>>31))end=true;
            if(end)break;
        }
        if(!end)throw std::out_of_range("unterminated SPR_TO chain");
        scratch_=dest;dmac_.complete_spr_chain(control,tag,cursor,madr,sadr);
    }
    // IPU channel 3 drains decoded quadwords to RAM or wrapping scratchpad.
    void pump_ipu_from(){
        using U=std::uint32_t;constexpr U base=0x1000b000u;
        if(dmac_.read(0x1000f520)&0x10000u)return;
        if(!(dmac_.read(base)&0x100))return;
        while(dmac_.read(base+0x20)){
            if(!ipu_.can_pop())return;
            U addr=dmac_.read(base+0x10);if(addr&15)throw std::out_of_range("IPU output DMA alignment");
            bool spr=addr&0x80000000u;U off=spr?addr&0x3fffu:physical(addr);
            if(!spr)check(off,16);
            if(ipu_.pop(spr?scratch_.data()+off:ram_.data()+off))timers_.raise(1u<<8);
            dmac_.ipu_from_advance(spr?0x80000000u|((off+16)&0x3fffu):addr+16);
        }
        dmac_.ipu_from_complete();
    }
    void start_ipu_from(std::uint32_t control){
        if(control&0x4du)throw std::out_of_range("unsupported IPU output DMA mode");
        dmac_.ipu_from_start(control);pump_ipu_from();pump_ipu();
    }
    // IPU channel 4, streaming one quadword at a time with FIFO backpressure.
    void pump_ipu(){
        using U=std::uint32_t;constexpr U base=0x1000b400u;
        if(dmac_.read(0x1000f520)&0x10000u)return;
        for(unsigned tags=0;tags<16384;){
            U control=dmac_.read(base),qwc=dmac_.read(base+0x20),mode=(control>>2)&3,id=(control>>28)&7;
            if(!(control&0x100))return;
            if(!qwc){
                if(!mode||ipu_chain_end_){dmac_.ipu_complete();return;}
                U t=physical(dmac_.read(base+0x30));if(t&15)throw std::out_of_range("IPU tag alignment");check(t,16);
                U tag=read32(t),raw=read32(t+4),n=(tag&65535)*16;id=(tag>>28)&7;
                if(raw&0x80000000u)throw std::out_of_range("IPU SPR tag unsupported");
                U addr=0,next=t+16;ipu_chain_end_=(id==0||id==7||((control&0x80)&&(tag>>31)));
                switch(id){case 0:case 3:addr=physical(raw);break;case 1:case 7:addr=next;next+=n;break;case 2:addr=next;next=physical(raw);break;default:throw std::out_of_range("unsupported IPU DMA tag");}
                if(addr&15)throw std::out_of_range("IPU payload alignment");check(addr,n);dmac_.ipu_tag(tag,addr,next);++tags;continue;
            }
            if(!ipu_.can_push())return;
            U addr=physical(dmac_.read(base+0x10));if(addr&15)throw std::out_of_range("IPU DMA alignment");check(addr,16);
            if(ipu_.push(ram_.data()+addr,16))timers_.raise(1u<<8);
            dmac_.ipu_advance();pump_ipu_from();
        }
        throw std::out_of_range("IPU DMA tag budget");
    }
    bool ipu_chain_end_=false;
    void start_ipu(std::uint32_t control){
        auto mode=(control>>2)&3;if((control&1)==0||mode>1||(control&0x40))throw std::out_of_range("unsupported IPU DMA mode");
        auto id=(control>>28)&7;ipu_chain_end_=mode&&dmac_.read(0x1000b420u)&&(id==0||id==7||((control&0x80)&&(control>>31)));
        dmac_.ipu_start(control);pump_ipu();pump_ipu_from();
    }
    // Walk VIF1 or GIF source-chain tags without mutating hardware state until the
    // whole stream has been consumed. Supports RAM and wrapping SPR addresses; no REF stall.
    void graphics_chain(std::uint32_t control,bool gif){
        using U=std::uint32_t;
        std::vector<std::uint8_t> stream;
        std::array<U,2> stack{};unsigned depth=0;
        const U base=gif?0x1000a000u:0x10009000u;
        if(gif&&((control&0x40)||pending_gif_))throw std::out_of_range("unsupported GIF chain state");
        auto normalize=[&](U p){return p&0x80000000u?0x80000000u|(p&0x3fffu):physical(p);};
        auto advance=[](U p,U n){return p&0x80000000u?0x80000000u|((p+n)&0x3fffu):p+n;};
        auto dma_word=[&](U p){if(p&0x80000000u)return read32(0x70000000u|(p&0x3fffu));check(p,4);return read32(p);};
        U cursor=normalize(dmac_.read(base+0x30)),madr=0,tag=0;bool end=false;
        auto append=[&](U p,std::size_t n){
            if(n>8*1024*1024-stream.size())throw std::out_of_range("VIF DMA stream limit");
            if(p&0x80000000u){while(n){auto off=p&0x3fffu;auto k=std::min(n,scratch_.size()-off);stream.insert(stream.end(),scratch_.begin()+off,scratch_.begin()+off+k);p=advance(p,U(k));n-=k;}}
            else{check(p,n);stream.insert(stream.end(),ram_.begin()+p,ram_.begin()+p+n);}
        };
        if(dmac_.read(base+0x20)||(control&0x30))throw std::out_of_range("resumed VIF DMA unsupported");
        for(unsigned i=0;i<16384;++i){
            if(cursor&15)throw std::out_of_range("VIF DMA tag alignment");if(!(cursor&0x80000000u))check(cursor,16);
            tag=dma_word(cursor);U raw=dma_word(advance(cursor,4)),id=(tag>>28)&7,qwc=tag&65535,bytes=qwc*16;
            U target=normalize(raw),next=advance(cursor,16);
            madr=(id==0||id==3||id==4)?target:next;
            if((madr&15)||id==4)throw std::out_of_range("VIF DMA payload alignment/stall");
            if(control&0x40)append(advance(cursor,8),8);
            append(madr,bytes);madr=advance(madr,bytes);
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
        if(gif){
            if(stream.empty()||(stream.size()&15))throw std::out_of_range("empty/misaligned GIF chain");
            if(graphics_.path3_blocked()){pending_gif_=PendingGif{std::move(stream),control,tag,cursor,madr};dmac_.start_gif_chain(control);return;}
            gs_.gif_packet(stream.data(),stream.size()/16);
        }else{
            auto graphics=graphics_;auto gs=gs_;bool drained=false;
            graphics.stream(0x10005000u,stream.data(),stream.size(),&gs,[&](EeGs& dest){if(pending_gif_&&!drained){send_pending_gif(dest);drained=true;}});
            graphics_=std::move(graphics);gs_=std::move(gs);if(drained)finish_pending_gif();
        }
        dmac_.complete_source_chain(gif?2:1,control,tag,cursor,madr);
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
        // A byte write to VIF1 CHCR changes only its low control byte.
        if(addr==0x10009000u&&len==1){
            auto old=dmac_.read(addr);if(old&0x100u)throw std::out_of_range("VIF1 CHCR byte write while active");
            dmac_.write(addr,(old&~255u)|src[0]);return;
        }
        if(EeGs::handles(addr)&&len==8&&!(addr&7)){
            std::uint64_t value=0;for(unsigned i=0;i<8;++i)value|=std::uint64_t(src[i])<<(8*i);gs_.write(addr,value);return;
        }
        if(addr==0x10004000u||addr==0x10005000u){graphics_.fifo(addr,src,len);return;}
        if(addr==0x10007010){if(ipu_.push(src,len))timers_.raise(1u<<8);pump_ipu_from();return;}
        if(EeIpu::handles(addr)&&len==4){auto v=std::uint32_t(src[0])|(std::uint32_t(src[1])<<8)|(std::uint32_t(src[2])<<16)|(std::uint32_t(src[3])<<24);if(ipu_.write(addr,v))timers_.raise(1u<<8);pump_ipu();pump_ipu_from();return;}
        if((EeTimers::handles(addr)||EeGraphicsControl::handles(addr)||EeDmac::handles(addr)||EeSifRegisters::handles(addr))&&len==4){
            const auto value=std::uint32_t(src[0])|(std::uint32_t(src[1])<<8)|(std::uint32_t(src[2])<<16)|(std::uint32_t(src[3])<<24);
            if(addr==0x1000b000u&&(value&0x100)){start_ipu_from(value);return;}
            if(addr==0x1000b400u&&(value&0x100)){start_ipu(value);return;}
            if(addr==0x1000f590u){dmac_.write(addr,value);pump_ipu();pump_ipu_from();return;}
            if((addr==0x1000d000u||addr==0x1000d400u)&&(value&0x100)){
                if(addr==0x1000d400u&&(value&0xff7eu)==0x104u){spr_to_chain(value);return;}
                if(value!=0x100u&&value!=0x101u)throw std::out_of_range("unsupported SPR DMA mode");
                const auto madr=dmac_.read(addr+0x10),sadr=dmac_.read(addr+0x80)&0x3fffu,n=dmac_.read(addr+0x20)*16;
                auto p=physical(madr);if((madr&15)||(sadr&15))throw std::out_of_range("unaligned SPR DMA");check(p,n);
                for(std::uint32_t i=0;i<n;++i){auto& b=scratch_[(sadr+i)&0x3fff];if(addr==0x1000d000u)ram_[p+i]=b;else b=ram_[p+i];}
                dmac_.complete_spr(addr==0x1000d000u?8:9,value,n);return;
            }
            if(addr==0x10009000u&&(value&0xff3fu)==0x105){graphics_chain(value,false);return;}
            if(addr==0x1000a000u&&(value&0xff7eu)==0x104){graphics_chain(value,true);return;}
            if(addr==0x1000a000u&&!(value&0x100))pending_gif_.reset();
            if(addr==0x1000a000u&&value==0x101){
                auto p=physical(dmac_.read(0x1000a010)),qwc=dmac_.read(0x1000a020);
                if(!qwc||(p&15)||(graphics_.read(0x10003020)&0xau))throw std::out_of_range("unsupported GIF DMA state");
                check(p,std::size_t(qwc)*16);gs_.gif_packet(ram_.data()+p,qwc);dmac_.complete_gif(value,qwc*16);return;
            }
            if(EeTimers::handles(addr))timers_.write(addr,value);else if(EeGraphicsControl::handles(addr)){graphics_.write(addr,value);drain_gif();}else if(EeDmac::handles(addr))dmac_.write(addr,value);else sif_.set((addr-0x1000f200u)/16+1,value);return;
        }
        check(addr, len);
        if (len) std::copy_n(src, len, ram_.begin() + addr);
    }
    void zero(std::uint32_t addr, std::size_t len) {
        addr=physical(addr);if(scratch_addr(addr)){check_scratch(addr,len);std::fill_n(scratch_.begin()+addr-0x70000000u,len,0);return;}check(addr, len);
        std::fill_n(ram_.begin() + addr, len, 0);
    }
    std::uint8_t read8(std::uint32_t addr) const {
        addr=physical(addr);if(scratch_addr(addr))return scratch_[addr-0x70000000u];
        if(EeDmac::handles(addr&~3u))return std::uint8_t(dmac_.read(addr&~3u)>>((addr&3)*8));
        check(addr, 1);
        return ram_[addr];
    }
    std::uint32_t read32(std::uint32_t addr) const {
        if (addr & 3) throw std::invalid_argument("unaligned EE word");
        addr=physical(addr);
        if(scratch_addr(addr)){check_scratch(addr,4);auto p=addr-0x70000000u;return std::uint32_t(scratch_[p])|(std::uint32_t(scratch_[p+1])<<8)|(std::uint32_t(scratch_[p+2])<<16)|(std::uint32_t(scratch_[p+3])<<24);}
        if(EeGs::handles(addr))return std::uint32_t(gs_.read(addr&~7u)>>((addr&4)*8));
        if(EeIpu::handles(addr))return ipu_.read(addr);
        if(EeTimers::handles(addr))return timers_.read(addr);
        if(EeGraphicsControl::handles(addr)){auto v=graphics_.read(addr);if(addr==0x10003020u&&pending_gif_)v|=std::uint32_t(std::min<std::size_t>(16,pending_gif_->bytes.size()/16))<<24;return v;}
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

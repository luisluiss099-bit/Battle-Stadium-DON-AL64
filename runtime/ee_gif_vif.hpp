#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include "ee_gs.hpp"
namespace al64 {
// VIF configuration command stream and idle GIF state. Vector microprogram
// execution, geometry transfer and rasterization are not yet implemented.
class EeGraphicsControl {
    struct Vif {
        std::uint32_t status=0,error=0,mark=0,cycle=0,mode=0,mask=0,code=0,itops=0,base=0,ofst=0,tops=0;
        bool mask_next=false,path3_mask=false;
    };
    std::array<Vif,2> vif_{};
    std::uint32_t gif_mode_=0,gif_stop_=0,vu_fbrst_=0;
    static int channel(std::uint32_t a){return a>=0x10003c00u?1:0;}
    static unsigned offset(std::uint32_t a){return (a-0x10003800u)%0x400;}
public:
    void vu_reset(std::uint32_t value){vu_fbrst_=value&0x0c0cu;}
    std::uint32_t vu_control()const{return vu_fbrst_;}
    static bool handles(std::uint32_t a){
        if(a==0x10003000u||a==0x10003010u||a==0x10003020u)return true;
        return a>=0x10003800u&&a<0x10004000u&&((offset(a)<=0x90&&!(offset(a)&15))||(channel(a)==1&&offset(a)>=0xa0&&offset(a)<=0xc0&&!(offset(a)&15)));
    }
    std::uint32_t read(std::uint32_t a)const{
        if(a==0x10003020u)return gif_mode_|gif_stop_|(vif_[1].path3_mask?2u:0u);
        if(a==0x10003000u||a==0x10003010u||!handles(a))throw std::out_of_range("write-only/unmapped graphics register");
        const auto& v=vif_[channel(a)];
        switch(offset(a)){case 0:return v.status;case 0x20:return v.error;case 0x30:return v.mark;case 0x40:return v.cycle;case 0x50:return v.mode;case 0x60:return 0;case 0x70:return v.mask;case 0x80:return v.code;case 0x90:return v.itops;case 0xa0:return v.base;case 0xb0:return v.ofst;case 0xc0:return v.tops;default:throw std::out_of_range("write-only VIF reset");}
    }
    void fifo(std::uint32_t address,const std::uint8_t* src,std::size_t n){
        if(n!=16)throw std::out_of_range("unsupported VIF FIFO width");
        stream(address,src,n,nullptr);
    }
    // A complete DMA command stream. The caller stages both VIF and GS state.
    void stream(std::uint32_t address,const std::uint8_t* src,std::size_t n,EeGs* gs){
        if((address!=0x10004000u&&address!=0x10005000u)||(n&3))throw std::out_of_range("unsupported VIF stream width");
        unsigned ch=address==0x10005000u?1:0;
        auto v=vif_[ch]; // do not commit a partially supported quadword
        if(v.status&0x3f00u)throw std::out_of_range("stalled VIF FIFO");
        for(std::size_t i=0;i<n;i+=4){
            const std::uint32_t w=std::uint32_t(src[i])|(std::uint32_t(src[i+1])<<8)|(std::uint32_t(src[i+2])<<16)|(std::uint32_t(src[i+3])<<24);
            if(v.mask_next){v.mask=w;v.mask_next=false;continue;}
            if(w&0x80000000u)throw std::out_of_range("VIF command IRQ unsupported");
            v.code=w;auto imm=w&0xffffu;
            switch(w>>24){
            case 0:break;
            case 1:v.cycle=imm;break;
            case 2:if(!ch)throw std::out_of_range("VIF0 OFFSET");v.ofst=imm&0x3ff;v.status&=~128u;v.tops=v.base;break;
            case 3:if(!ch)throw std::out_of_range("VIF0 BASE");v.base=imm&0x3ff;break;
            case 4:v.itops=imm&0x3ff;break;
            case 5:if((imm&3)==3)throw std::out_of_range("reserved VIF mode");v.mode=imm&3;break;
            case 6:if(!ch)throw std::out_of_range("VIF0 MSKPATH3");v.path3_mask=(imm&0x8000)!=0;break;
            case 7:v.mark=imm;v.status|=64u;break;
            case 0x10:case 0x11:case 0x13:break; // idle only
            case 0x20:v.mask_next=true;break;
            case 0x50:case 0x51:{
                const std::size_t qwc=imm?imm:65536;
                if(!ch||!gs||qwc>(n-i-4)/16||(gif_stop_&8))throw std::out_of_range("truncated/unsupported VIF DIRECT");
                gs->gif_packet(src+i+4,qwc);i+=qwc*16;break;
            }
            default:throw std::out_of_range("active VIF command unsupported");
            }
        }
        vif_[ch]=v;
    }
    void write(std::uint32_t a,std::uint32_t value){
        if(a==0x10003000u){if(value&1){gif_mode_=0;gif_stop_=0;}gif_stop_=value&8;return;}
        if(a==0x10003010u){gif_mode_=value&5;return;}
        if(a==0x10003020u||!handles(a))throw std::out_of_range("read-only/unmapped graphics register");
        auto& v=vif_[channel(a)];
        switch(offset(a)){
        case 0x10:
            if(value&1)v={};
            if(value&2)v.status|=1u<<9;
            if(value&4)v.status|=1u<<8;
            if(value&8)v.status&=~0x3f00u;
            return;
        case 0x20:v.error=value&7;return;
        case 0x30:v.mark=value&0xffff;v.status&=~(1u<<6);return;
        case 0:if(channel(a)==1){v.status=(v.status&~(1u<<23))|(value&(1u<<23));return;}break;
        }
        throw std::out_of_range("unsupported VIF status write");
    }
};
}

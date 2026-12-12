#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <functional>
#include "ee_gs.hpp"
#include "ee_vu1.hpp"
namespace al64 {
// VIF configuration command stream and idle GIF state. Vector microprogram
// execution, geometry transfer and rasterization are not yet implemented.
class EeGraphicsControl {
    struct Vif {
        std::uint32_t status=0,error=0,mark=0,cycle=0,mode=0,mask=0,code=0,itops=0,base=0,ofst=0,tops=0;
        bool mask_next=false,path3_mask=false;
        std::array<std::uint32_t,4> row{},col{};
    };
    std::array<Vif,2> vif_{};
    using Vec=std::array<std::uint32_t,4>;
    std::array<std::array<Vec,1024>,2> vu_data_{};
    std::array<std::array<std::uint32_t,4096>,2> vu_micro_{};
    EeVu1 vu1_;
    std::uint32_t gif_mode_=0,gif_stop_=0,vu_fbrst_=0;
    static int channel(std::uint32_t a){return a>=0x10003c00u?1:0;}
    static unsigned offset(std::uint32_t a){return (a-0x10003800u)%0x400;}
public:
    std::uint32_t vu_data(unsigned ch,unsigned addr,unsigned lane)const{return vu_data_.at(ch).at(addr).at(lane);}
    std::uint32_t vu_micro(unsigned ch,unsigned addr)const{return vu_micro_.at(ch).at(addr);}
    void vu_reset(std::uint32_t value){vu_fbrst_=value&0x0c0cu;}
    bool path3_blocked()const{return (gif_mode_&1)||(gif_stop_&8)||vif_[1].path3_mask;}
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
    void stream(std::uint32_t address,const std::uint8_t* src,std::size_t n,EeGs* gs,const std::function<void(EeGs&)>& path3_ready={}){
        if((address!=0x10004000u&&address!=0x10005000u)||(n&3))throw std::out_of_range("unsupported VIF stream width");
        unsigned ch=address==0x10005000u?1:0;
        auto v=vif_[ch]; // do not commit a partially supported quadword
        auto data=vu_data_[ch];auto micro=vu_micro_[ch];auto vu=vu1_;
        const unsigned cap=ch?1024:256;
        auto word=[&](std::size_t j){return std::uint32_t(src[j])|(std::uint32_t(src[j+1])<<8)|(std::uint32_t(src[j+2])<<16)|(std::uint32_t(src[j+3])<<24);};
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
            case 6:if(!ch)throw std::out_of_range("VIF0 MSKPATH3");v.path3_mask=(imm&0x8000)!=0;if(!v.path3_mask&&!(gif_mode_&1)&&!gif_stop_&&gs&&path3_ready)path3_ready(*gs);break;
            case 7:v.mark=imm;v.status|=64u;break;
            case 0x10:case 0x11:case 0x13:break; // idle only
            case 0x20:v.mask_next=true;break;
            case 0x30:case 0x31:{
                if(n-i-4<16)throw std::out_of_range("VIF row/col bounds");auto& r=(w>>24)==0x30?v.row:v.col;
                for(unsigned k=0;k<4;++k)r[k]=word(i+4+k*4);i+=16;break;
            }
            case 0x4a:{ // MPG: upload real microinstruction pairs, not execute them.
                unsigned num=(w>>16)&255;if(!num)num=256;
                unsigned addr=imm*2;const unsigned words=ch?4096:1024;
                if(addr>=words||num*2>words-addr||num*8>(n-i-4))throw std::out_of_range("VIF MPG bounds");
                for(unsigned j=0;j<num*2;++j)micro[addr+j]=word(i+4+4*j);
                i+=num*8;break;
            }
            case 0x60:case 0x61:case 0x62:case 0x64:case 0x65:case 0x66:
            case 0x68:case 0x69:case 0x6a:case 0x6c:case 0x6d:case 0x6e:case 0x6f:
            case 0x70:case 0x71:case 0x72:case 0x74:case 0x75:case 0x76:
            case 0x78:case 0x79:case 0x7a:case 0x7c:case 0x7d:case 0x7e:case 0x7f:{
                // Scalar/vector formats in normal skip mode. V3's fourth lane is
                // hardware-indeterminate: bounded lookahead models the next source element.
                const unsigned type=(w>>24)&15,lanes=(type>>2)+1,bytes=type==15?2:4>>(type&3),stride=type==15?2:lanes*bytes;
                unsigned num=(w>>16)&255;if(!num)num=256;
                unsigned cl=v.cycle&255,wl=(v.cycle>>8)&255;if(!wl)wl=256;
                const unsigned payload=(num*stride+3)&~3u;
                if(!cl||wl>cl||v.mode||payload>n-i-4)throw std::out_of_range("VIF UNPACK cycle/mode or bounds: "+std::to_string(v.cycle)+" type="+std::to_string(type));
                unsigned addr=(imm&1023)+((ch&&(imm&0x8000))?v.tops:0);
                auto element=[&](std::size_t off){std::uint32_t u=0;if(off+bytes>n)return u;for(unsigned b=0;b<bytes;++b)u|=std::uint32_t(src[off+b])<<(8*b);if(bytes<4&&!(imm&0x4000)){unsigned bits=bytes*8;if(u&(1u<<(bits-1)))u|=~((1u<<bits)-1);}return u;};
                for(unsigned j=0;j<num;++j){
                    const unsigned cycle=std::min(j%wl,3u);auto& dst=data[(addr+(j/wl)*cl+j%wl)&(cap-1)];
                    const std::size_t off=i+4+j*stride;
                    for(unsigned k=0;k<4;++k){const unsigned select=(w&0x10000000u)?(v.mask>>(cycle*8+k*2))&3:0;
                        if(select==0){if(type==15){unsigned u=unsigned(src[off])|(unsigned(src[off+1])<<8);dst[k]=k==3?(u&0x8000?128:0):((u>>(5*k))&31)<<3;}else dst[k]=element(off+(lanes==1?0:lanes==2?k%2:k)*bytes);}
                        else if(select==1)dst[k]=v.row[k];else if(select==2)dst[k]=v.col[cycle];}
                }
                i+=payload;break;
            }
            case 0x14:case 0x15:{
                if(!ch)throw std::out_of_range("VU0 micro execution unsupported");
                vu.run(imm,v.tops,v.itops,data,micro,gs);
                v.status^=128u;v.tops=(v.base+((v.status&128)?v.ofst:0))&1023;break;
            }
            case 0x50:case 0x51:{
                const std::size_t qwc=imm?imm:65536;
                if(!ch||!gs||qwc>(n-i-4)/16||(gif_stop_&8))throw std::out_of_range("truncated/unsupported VIF DIRECT");
                gs->gif_packet(src+i+4,qwc);i+=qwc*16;break;
            }
            default:throw std::out_of_range("active VIF command unsupported: "+std::to_string(w)+" at byte "+std::to_string(i));
            }
        }
        vif_[ch]=v;vu_data_[ch]=std::move(data);vu_micro_[ch]=std::move(micro);if(ch)vu1_=vu;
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

#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
namespace al64 {
// DMAC register bank and reset/mask semantics. Active transfers are not yet
// implemented; STR writes must stop rather than report false completion.
class EeDmac {
    using U=std::uint32_t;
    static constexpr std::array<U,10> bases{{0x10008000,0x10009000,0x1000a000,0x1000b000,0x1000b400,0x1000c000,0x1000c400,0x1000c800,0x1000d000,0x1000d400}};
    std::array<std::array<U,9>,10> channels_{};
    std::array<U,7> global_{};
    U enable_=0;
    static int channel(U a){for(unsigned i=0;i<bases.size();++i)if(a>=bases[i]&&a<=bases[i]+0x80)return static_cast<int>(i);return -1;}
    static bool channel_reg(U off){return off==0||off==0x10||off==0x20||off==0x30||off==0x40||off==0x50||off==0x80;}
public:
    static bool handles(U a){
        if(a==0x1000f520||a==0x1000f590)return true;
        if(a>=0x1000e000&&a<=0x1000e060&&!(a&15))return true;
        int c=channel(a);return c>=0&&channel_reg(a-bases[c]);
    }
    U read(U a)const{
        if(a==0x1000f520)return enable_;
        if(a>=0x1000e000&&a<=0x1000e060&&!(a&15))return global_[(a-0x1000e000)/16];
        int c=channel(a);if(c>=0&&channel_reg(a-bases[c]))return channels_[c][(a-bases[c])/16];
        throw std::out_of_range("unmapped/write-only DMAC register");
    }
    void write(U a,U v){
        if(a==0x1000f590){enable_=v;return;}
        if(a==0x1000e010){global_[1]=(global_[1]&~(v&0xe3ffu))^(v&0x63ff0000u);return;}
        if(a>=0x1000e000&&a<=0x1000e060&&!(a&15)){global_[(a-0x1000e000)/16]=v;return;}
        int c=channel(a);if(c>=0&&channel_reg(a-bases[c])){
            U off=a-bases[c];
            if(off==0&&(v&0x100u))throw std::out_of_range("active DMA transfer unsupported");
            channels_[c][off/16]=off==0x20?v&0xffffu:v;return;
        }
        throw std::out_of_range("unmapped/read-only DMAC register");
    }
    void ipu_from_start(U control){channels_[3][0]=control;}
    void ipu_from_advance(U next){auto& c=channels_[3];c[1]=next;--c[2];}
    void ipu_from_complete(){channels_[3][0]&=~0x100u;global_[1]|=1u<<3;}
    void ipu_start(U control){channels_[4][0]=control;}
    void ipu_tag(U tag,U addr,U next){auto& c=channels_[4];c[0]=(c[0]&0xffffu)|(tag&0xffff0000u);c[1]=addr;c[2]=tag&65535;c[3]=next;}
    void ipu_advance(){auto& c=channels_[4];c[1]+=16;--c[2];}
    void ipu_complete(){channels_[4][0]&=~0x100u;global_[1]|=1u<<4;}
    void start_gif_chain(U control){channels_[2][0]=control;}
    void complete_source_chain(unsigned ch,U control,U tag,U next,U madr){
        auto& c=channels_.at(ch);c[0]=(control&0x0000ffffu&~0x100u)|(tag&0xffff0000u);
        c[1]=madr;c[2]=0;c[3]=next;global_[1]|=1u<<ch;
    }
    void complete_spr_chain(U control,U tag,U next,U madr,U sadr){
        complete_source_chain(9,control,tag,next,madr);channels_[9][8]=sadr;
    }
    void complete_spr(unsigned channel,U control,U bytes){
        auto& c=channels_.at(channel);c[0]=control&~0x100u;c[1]+=bytes;c[2]=0;c[8]=(c[8]+bytes)&0x3fffu;global_[1]|=1u<<channel;
    }
    void complete_gif(U control,U bytes){channels_[2][0]=control&~0x100u;channels_[2][1]+=bytes;channels_[2][2]=0;global_[1]|=4;}
    void stop_sif(unsigned channel){channels_[channel==0?5:6][0]&=~0x100u;}
    bool sif0_armed()const{return (channels_[5][0]&0x100)!=0;}
    void complete_sif0(){channels_[5][0]&=~0x100u;global_[1]|=1u<<5;}
    U pending()const{return (global_[1]&0x3ffu)&(global_[1]>>16);}
    void acknowledge(unsigned c){global_[1]&=~(1u<<c);}
    void arm_sif0(){channels_[5][2]=0;channels_[5][0]=0x184;}
    bool enable_irq(unsigned c,bool enable){
        if(c>=10)throw std::out_of_range("invalid DMAC channel");
        U bit=1u<<(16+c);bool before=(global_[1]&bit)!=0;
        if(enable)global_[1]|=bit;else global_[1]&=~bit;
        return before!=enable;
    }
};
}

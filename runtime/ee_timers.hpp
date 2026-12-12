#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
namespace al64 {
// Deterministic diagnostic bus clocks, not cycle-accurate hardware timing.
class EeTimers {
    struct Timer {std::uint32_t count=0,mode=0,compare=0,phase=0,hold=0;};
    std::array<Timer,4> timers_{};
    std::uint32_t status_=0,mask_=0;
    unsigned half_=0;
    static unsigned index(std::uint32_t a){return (a-0x10000000u)/0x800;}
    static unsigned reg(std::uint32_t a){return (a-0x10000000u)%0x800;}
public:
    static bool handles(std::uint32_t a){
        if(a==0x1000f000u||a==0x1000f010u)return true;
        if(a<0x10000000u||a>=0x10002000u)return false;
        return reg(a)==0||reg(a)==0x10||reg(a)==0x20||(index(a)<2&&reg(a)==0x30);
    }
    std::uint32_t read(std::uint32_t a)const{
        if(a==0x1000f000u)return status_;
        if(a==0x1000f010u)return mask_;
        if(!handles(a))throw std::out_of_range("unmapped timer register");
        const auto& t=timers_[index(a)];
        switch(reg(a)){case 0:return t.count;case 0x10:return t.mode;case 0x20:return t.compare;default:return t.hold;}
    }
    void write(std::uint32_t a,std::uint32_t v){
        if(a==0x1000f000u){status_&=~(v&0x7fffu);return;}
        if(a==0x1000f010u){mask_^=v&0x7fffu;return;}
        if(!handles(a))throw std::out_of_range("unmapped timer register");
        auto& t=timers_[index(a)];
        switch(reg(a)){
        case 0:t.count=v&0xffffu;t.phase=0;break;
        case 0x10:
            if((v&0x80u)&&((v&4u)||(v&3u)==3u))
                throw std::out_of_range("gated/HBLANK timer not implemented");
            t.mode=(v&0x3ffu)|((t.mode&0xc00u)&~v);t.phase=0;break;
        case 0x20:t.compare=v&0xffffu;break;
        default:t.hold=v&0xffffu;break;
        }
    }
    void tick(){
        if(++half_!=2)return;half_=0;
        for(unsigned i=0;i<4;++i){
            auto& t=timers_[i];if(!(t.mode&0x80u))continue;
            const unsigned rate=(t.mode&3)==0?1:(t.mode&3)==1?16:256;
            if(++t.phase<rate)continue;t.phase=0;
            t.count=(t.count+1)&0xffffu;
            if(t.count==0){
                if((t.mode&0x200u)&&!(t.mode&0x800u))status_|=1u<<(9+i);
                t.mode|=0x800u;
            }
            if(t.count==t.compare){
                if((t.mode&0x100u)&&!(t.mode&0x400u))status_|=1u<<(9+i);
                t.mode|=0x400u;if(t.mode&0x40u)t.count=0;
            }
        }
    }
    void raise(std::uint32_t bits){status_|=bits&0x7fffu;}
    std::uint32_t pending()const{return status_&mask_;}
    bool enable(unsigned cause,bool enable){
        if(cause>=15)throw std::out_of_range("invalid interrupt cause");
        auto bit=1u<<cause;bool prior=(mask_&bit)!=0;
        if(enable)mask_|=bit;else mask_&=~bit;
        return prior!=enable;
    }
    void acknowledge(unsigned cause){status_&=~(1u<<cause);}
};
}

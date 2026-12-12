#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
namespace al64 {
// EE-visible SIF mailboxes and software registers. No IOP readiness is
// fabricated: an IOP service must explicitly publish its flags.
class EeSifRegisters {
    using U=std::uint32_t;
    std::array<U,4> hw_{};
    std::array<U,3> sw_{};
public:
    static bool handles(U a){return a>=0x1000f200&&a<=0x1000f230&&!(a&15);}
    static bool known(U id){return (id>=1&&id<=4)||(id>=0x80000000u&&id<=0x80000002u);}
    U get(U id)const{
        if(id>=1&&id<=4)return hw_[id-1];
        if(id>=0x80000000u&&id<=0x80000002u)return sw_[id-0x80000000u];
        throw std::out_of_range("unknown SIF register");
    }
    U set(U id,U v){
        U old=get(id);
        if(id>=0x80000000u){sw_[id-0x80000000u]=v;return old;}
        if(id==1)hw_[0]=v;
        else if(id==3)hw_[2]|=v;
        else if(id==4)hw_[3]&=~v;
        else throw std::out_of_range("IOP-owned SIF mailbox");
        return old;
    }
    void iop_reset(){hw_={};sw_={};}
    // IOP endpoint publishes address and flags after initialization.
    void iop_publish(U addr,U flags){hw_[1]=addr;hw_[3]|=flags;}
    void iop_ack(U flags){hw_[2]&=~flags;}
};
}

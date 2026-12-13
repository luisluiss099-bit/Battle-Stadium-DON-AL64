#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <stdexcept>
namespace al64 {
// Reset, FIFO and table initialization; MPEG decoding is not implemented.
class EeIpu {
    using U=std::uint32_t;using B=std::uint8_t;
    U ctrl_=0,bp_=0,threshold_=0,command_=0;
    bool busy_=false;
    std::array<B,128> fifo_{};unsigned size_=0;
    std::array<std::array<B,64>,2> quant_{};
    std::array<B,32> vq_{};
    bool finish(){
        if(!busy_)return false;
        const unsigned n=(command_>>28)==5?64:32;
        if(size_<n)return false;
        if(n==64)std::copy_n(fifo_.begin(),64,quant_[(command_>>27)&1].begin());else std::copy_n(fifo_.begin(),32,vq_.begin());
        std::move(fifo_.begin()+n,fifo_.begin()+size_,fifo_.begin());size_-=n;busy_=false;return true;
    }
public:
    static bool handles(U a){return a==0x10002000||a==0x10002004||a==0x10002010||a==0x10002020||a==0x10002030||a==0x10002034;}
    U read(U a)const{switch(a){case 0x10002000:case 0x10002030:{if(size_<4)return 0;return U(fifo_[0])<<24|U(fifo_[1])<<16|U(fifo_[2])<<8|fifo_[3];}case 0x10002004:return busy_?0x80000000:0;case 0x10002034:return size_<4?0x80000000:0;case 0x10002010:return ctrl_|(size_/16)|(busy_?0x80000000:0);case 0x10002020:return bp_|((size_/16)<<8);default:throw std::out_of_range("IPU read");}}
    bool push(const B* src,unsigned n){if(n!=16||size_+n>fifo_.size())throw std::out_of_range("IPU FIFO capacity");std::copy_n(src,n,fifo_.begin()+size_);size_+=n;return finish();}
    bool write(U a,U v){
        if(a==0x10002010){if(v&0x40000000){bool interrupted=busy_;*this={};return interrupted;}ctrl_=v&0x07f30000;return false;}
        if(a==0x10002000){if(busy_)throw std::out_of_range("IPU command while busy");
            if((v>>28)==0&&!(v&0x0fffff80)){size_=0;bp_=v&127;return true;}
            if((v>>28)==9&&!(v&0x0e00fe00)){threshold_=v&0x01ff01ff;return true;}
            if((v==0x50000000||v==0x58000000||v==0x60000000)&&!bp_){command_=v;busy_=true;return finish();}
        }
        throw std::out_of_range("active IPU command unsupported");
    }
    B quant(unsigned bank,unsigned i)const{return quant_.at(bank).at(i);}
    B vq(unsigned i)const{return vq_.at(i);}
};
}

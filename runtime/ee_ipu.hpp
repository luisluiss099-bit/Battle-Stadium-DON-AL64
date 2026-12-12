#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
namespace al64 {
// IPU input FIFO, bit reservoir and table/fixed-length commands.
// Macroblock decoding and output are intentionally not implemented here.
class EeIpu {
    using U=std::uint32_t;using B=std::uint8_t;
    U ctrl_=0,bp_=0,threshold_=0,command_=0,result_=0;
    bool busy_=false,have_result_=false;
    std::array<B,128> fifo_{};unsigned size_=0;
    std::array<std::array<B,64>,2> quant_{};
    std::array<B,32> vq_{};
    unsigned available()const{return size_*8>=bp_?size_*8-bp_:0;}
    U peek(unsigned n,unsigned skip=0)const{U v=0;for(unsigned i=0;i<n;++i){unsigned p=bp_+skip+i;v=(v<<1)|((fifo_[p/8]>>(7-p%8))&1);}return v;}
    void consume(unsigned n){bp_+=n;unsigned bytes=(bp_/128)*16;if(bytes){std::move(fifo_.begin()+bytes,fifo_.begin()+size_,fifo_.begin());size_-=bytes;bp_%=128;}}
    bool finish(){
        if(!busy_)return false;
        unsigned op=command_>>28,skip=command_&63;
        if(op==4){if(available()<skip+32)return false;consume(skip);result_=peek(32);have_result_=true;busy_=false;return true;}
        unsigned n=op==5?64:32;if(available()<skip+n*8)return false;
        consume(skip);for(unsigned i=0;i<n;++i){B v=B(peek(8,i*8));if(op==5)quant_[(command_>>27)&1][i]=v;else vq_[i]=v;}
        consume(n*8);busy_=false;return true;
    }
public:
    static bool handles(U a){return a==0x10002000||a==0x10002004||a==0x10002010||a==0x10002020||a==0x10002030||a==0x10002034;}
    bool can_push()const{return size_+16<=fifo_.size();}
    U read(U a)const{switch(a){case 0x10002000:return have_result_?result_:available()>=32?peek(32):0;case 0x10002030:return available()>=32?peek(32):0;case 0x10002004:return busy_?0x80000000:0;case 0x10002034:return available()<32?0x80000000:0;case 0x10002010:return ctrl_|(size_/16)|(busy_?0x80000000:0);case 0x10002020:return bp_|((size_/16)<<8);default:throw std::out_of_range("IPU read");}}
    bool push(const B* src,unsigned n){if(n!=16||!can_push())throw std::out_of_range("IPU FIFO capacity");std::copy_n(src,n,fifo_.begin()+size_);size_+=n;return finish();}
    bool write(U a,U v){
        if(a==0x10002010){if(v&0x40000000){bool interrupted=busy_;*this={};return interrupted;}ctrl_=v&0x07f30000;return false;}
        if(a==0x10002000){if(busy_)throw std::out_of_range("IPU command while busy");
            if((v>>28)==0&&!(v&0x0fffff80)){size_=0;bp_=v&127;have_result_=false;return true;}
            if((v>>28)==9&&!(v&0x0e00fe00)){threshold_=v&0x01ff01ff;return true;}
            if((v&~63u)==0x40000000u||(v&~63u)==0x50000000u||(v&~63u)==0x58000000u||v==0x60000000u){command_=v;busy_=true;return finish();}
        }
        throw std::out_of_range("active IPU command unsupported: "+std::to_string(v));
    }
    B quant(unsigned bank,unsigned i)const{return quant_.at(bank).at(i);}
    B vq(unsigned i)const{return vq_.at(i);}
};
}

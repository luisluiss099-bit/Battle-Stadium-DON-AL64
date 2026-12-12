#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <algorithm>
namespace al64 {
// Bounded synchronous PIO implementation. No DMA or multitap/card backend yet.
class IopSio2 {
    using U=std::uint32_t;using B=std::uint8_t;
    std::array<U,16> queue_{};
    std::array<U,8> port_{};
    std::vector<B> tx_,rx_;
    std::size_t read_pos_=0;
    U ctrl_=0,stat_=0x1d100,istat_=0;
    void start(){
        std::size_t pos=0;std::vector<B> out;U status=0x1100;
        bool any=false;
        for(U cmd:queue_){
            if(!cmd)break;
            if(cmd&0x30)throw std::out_of_range("SIO2 DMA not implemented");
            const U tx=(cmd>>8)&0x1ff,rx=(cmd>>18)&0x1ff;
            if(!tx||tx>256||rx>256||pos+tx>tx_.size()||out.size()+rx>4096)throw std::out_of_range("SIO2 PIO length");
            // No physical peripherals are attached in this baseline. Do not
            // manufacture a successful card/multitap/controller response.
            out.insert(out.end(),rx,0xff);status=0x1d100;pos+=tx;any=true;
        }
        if(!any||pos!=tx_.size())throw std::out_of_range("SIO2 command queue/PIO mismatch");
        rx_=std::move(out);tx_.clear();read_pos_=0;stat_=status;istat_|=3;
    }
public:
    U control()const{return ctrl_;}
    bool pending_irq()const{return ((ctrl_&0x200)&&(istat_&1))||((ctrl_&0x100)&&(istat_&2));}
    static bool handles(U a){return a>=0x1f808200&&a<=0x1f808280;}
    U read(U a,unsigned n){
        if(a==0x1f808264&&n==1){if(read_pos_>=rx_.size())throw std::out_of_range("SIO2 RX empty");return rx_[read_pos_++];}
        if(n!=4||a&3)throw std::out_of_range("SIO2 register width");
        if(a<0x1f808240)return queue_.at((a-0x1f808200)/4);
        if(a<0x1f808260)return port_.at((a-0x1f808240)/4);
        switch(a){case 0x1f808268:return ctrl_;case 0x1f80826c:return stat_;case 0x1f808270:return 0xf;case 0x1f808274:return U(tx_.size()&511)|(U((rx_.size()-read_pos_)&511)<<16);case 0x1f808280:return istat_;default:throw std::out_of_range("SIO2 register read");}
    }
    void write(U a,U v,unsigned n){
        if(a==0x1f808260&&n==1){if(tx_.size()>=4096)throw std::out_of_range("SIO2 TX full");tx_.push_back(B(v));return;}
        if(n!=4||a&3)throw std::out_of_range("SIO2 register width");
        if(a<0x1f808240){queue_.at((a-0x1f808200)/4)=v;return;}
        if(a<0x1f808260){port_.at((a-0x1f808240)/4)=v;return;}
        if(a==0x1f808280){istat_&=~v;return;}
        if(a==0x1f808268){
            if((v&0xc)&&!(v&1)){tx_.clear();rx_.clear();read_pos_=0;istat_=0;stat_=0x1d100;}
            if(v&1)start();ctrl_=v&0xffeu;return;
        }
        throw std::out_of_range("SIO2 register write");
    }
};
}

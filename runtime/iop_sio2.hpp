#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <algorithm>
namespace al64 {
// Bounded synchronous PIO implementation. DMA support for disconnected peripherals only.
class IopSio2 {
    using U=std::uint32_t;using B=std::uint8_t;
    std::array<U,16> queue_{};
    std::array<U,8> port_{};
    std::vector<B> tx_,rx_,dma_tx_,dma_rx_;
    unsigned tx_block_=0,rx_block_=0,rx_count_=0;
    std::size_t read_pos_=0;
    U ctrl_=0,stat_=0x1d100,istat_=0;
    void start(){
        std::size_t pos=0,dp=0;std::vector<B> out,dout;bool any=false;
        for(U cmd:queue_){
            if(!cmd)break;
            const U tx=(cmd>>8)&511,rx=(cmd>>18)&511;
            if(!tx||tx>256||rx>256)throw std::out_of_range("SIO2 length");
            if(cmd&0x10){if(!tx_block_||tx>tx_block_||dp+tx_block_>dma_tx_.size())throw std::out_of_range("SIO2 TX DMA bounds");dp+=tx_block_;}
            else {if(pos+tx>tx_.size())throw std::out_of_range("SIO2 PIO TX bounds");pos+=tx;}
            if(cmd&0x20){if(!rx_block_||rx>rx_block_||dout.size()+rx_block_>rx_block_*rx_count_)throw std::out_of_range("SIO2 RX DMA bounds");dout.insert(dout.end(),rx_block_,0xff);}
            else {if(out.size()+rx>4096)throw std::out_of_range("SIO2 PIO RX bounds");out.insert(out.end(),rx,0xff);}
            any=true;
        }
        if(!any||pos!=tx_.size()||dp!=dma_tx_.size()||dout.size()!=rx_block_*rx_count_)throw std::out_of_range("SIO2 queue mismatch");
        rx_=std::move(out);dma_rx_=std::move(dout);tx_.clear();dma_tx_.clear();tx_block_=rx_block_=rx_count_=0;read_pos_=0;stat_=0x1d100;istat_|=3;
    }
public:
    void dma_input(const B* src,unsigned block,unsigned count){
        if(!block||!count||std::uint64_t(block)*count>4096||tx_block_)throw std::out_of_range("SIO2 DMA input");
        dma_tx_.assign(src,src+block*count);tx_block_=block;
    }
    void dma_output(unsigned block,unsigned count){
        if(!block||!count||std::uint64_t(block)*count>4096||rx_block_||!dma_rx_.empty())throw std::out_of_range("SIO2 DMA output");
        rx_block_=block;rx_count_=count;
    }
    std::vector<B> take_dma_output(){auto out=std::move(dma_rx_);dma_rx_.clear();return out;}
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
            if((v&0xc)&&!(v&1)){tx_.clear();rx_.clear();dma_tx_.clear();dma_rx_.clear();tx_block_=rx_block_=rx_count_=0;read_pos_=0;istat_=0;stat_=0x1d100;}
            if(v&1)start();ctrl_=v&0xffeu;return;
        }
        throw std::out_of_range("SIO2 register write");
    }
};
}

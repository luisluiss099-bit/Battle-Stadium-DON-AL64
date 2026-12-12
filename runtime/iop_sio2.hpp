#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <algorithm>
namespace al64 {
// Bounded synchronous PIO implementation. Single-port digital/analog controller and disconnected cards.
class IopSio2 {
    using U=std::uint32_t;using B=std::uint8_t;
    std::array<U,16> queue_{};
    std::array<U,8> port_{};
    std::vector<B> tx_,rx_,dma_tx_,dma_rx_;
    unsigned tx_block_=0,rx_block_=0,rx_count_=0;
    std::size_t read_pos_=0;
    U ctrl_=0,stat_=0x1d100,istat_=0;
    bool connected_=false,config_=false,analog_=false;
    std::uint16_t buttons_=0;
    std::array<B,4> sticks_{128,128,128,128};
    std::array<B,6> motors_{255,255,255,255,255,255};
    std::uint64_t polls_=0;
    bool pad_reply(U cmd,const B* in,U n,std::vector<B>& out,U rx){
        if(!connected_||(cmd&3)!=0||n<2||in[0]!=1)return false;
        auto set=[&](unsigned i,B v){if(i<rx)out[i]=v;};
        auto fill=[&](std::initializer_list<B> values){unsigned i=3;for(B v:values)set(i++,v);};
        const auto op=in[1];B mode=config_?0xf3:analog_?0x73:0x41;
        if(op!=0x42&&op!=0x43&&!config_)return false;
        set(0,0xff);set(1,mode);set(2,0x5a);
        if(op==0x42||(op==0x43&&!config_)){
            ++polls_;set(3,B(~buttons_));set(4,B(~buttons_>>8));
            if(analog_)for(unsigned i=0;i<4;++i)set(5+i,sticks_[i]);
        }else if(op==0x43)fill({0,0,0,0,0,0});
        else switch(op){
        case 0x41:if(analog_)fill({0xff,0xff,3,0,0,0x5a});else fill({0,0,0,0,0,0});break;
        case 0x44:if(n<5)return false;analog_=in[3]==1;fill({0,0,0,0,0,0});break;
        case 0x45:fill({3,2,B(analog_),2,1,0});break;
        case 0x46:if(n<4)return false;if(in[3]==0)fill({0,0,1,2,0,10});else fill({0,0,1,1,1,20});break;
        case 0x47:fill({0,0,2,0,1,0});break;
        case 0x4c:if(n<4)return false;fill({0,0,0,B(in[3]==0?4:7),0,0});break;
        case 0x4d:for(unsigned i=0;i<6;++i){set(3+i,motors_[i]);if(3+i<n)motors_[i]=in[3+i];}break;
        default:return false;
        }
        if(op==0x43&&n>=4)config_=in[3]==1;
        return true;
    }
    void start(){
        std::size_t pos=0,dp=0;std::vector<B> out,dout;bool any=false;U pad_ports=0,missing_ports=0;bool pad_transfer=false,any_connected=false;
        for(U cmd:queue_){
            if(!cmd)break;
            const U tx=(cmd>>8)&511,rx=(cmd>>18)&511;
            if(!tx||tx>256||rx>256)throw std::out_of_range("SIO2 length");
            const B* input=nullptr;
            if(cmd&0x10){if(!tx_block_||tx>tx_block_||dp+tx_block_>dma_tx_.size())throw std::out_of_range("SIO2 TX DMA bounds");input=dma_tx_.data()+dp;dp+=tx_block_;}
            else {if(pos+tx>tx_.size())throw std::out_of_range("SIO2 PIO TX bounds");input=tx_.data()+pos;pos+=tx;}
            std::vector<B> response(rx,0xff);bool present=pad_reply(cmd,input,tx,response,rx);if(!present)std::fill(response.begin(),response.end(),0xff);any_connected|=present;
            if(input[0]==1&&(cmd&3)<2){pad_transfer=true;pad_ports|=1u<<(cmd&1);if(!present)missing_ports|=1u<<(cmd&1);}
            if(cmd&0x20){if(!rx_block_||rx>rx_block_||dout.size()+rx_block_>rx_block_*rx_count_)throw std::out_of_range("SIO2 RX DMA bounds");dout.insert(dout.end(),response.begin(),response.end());dout.insert(dout.end(),rx_block_-rx,0xff);}
            else {if(out.size()+rx>4096)throw std::out_of_range("SIO2 PIO RX bounds");out.insert(out.end(),response.begin(),response.end());}
            any=true;
        }
        if(!any||pos!=tx_.size()||dp!=dma_tx_.size()||dout.size()!=rx_block_*rx_count_)throw std::out_of_range("SIO2 queue mismatch");
        rx_=std::move(out);dma_rx_=std::move(dout);tx_.clear();dma_tx_.clear();tx_block_=rx_block_=rx_count_=0;read_pos_=0;// PADMAN checks each physical port separately in a combined poll.
        stat_=pad_transfer?(0x1000u|(pad_ports==3?0x200u:0x100u)|(missing_ports?0xc000u:0u)|(missing_ports<<16)):(any_connected?0x1100u:0x1d100u);istat_|=3;
    }
public:
    void set_pad(bool connected,std::uint16_t buttons=0,std::array<B,4> sticks={128,128,128,128}){if(connected_!=connected){config_=analog_=false;motors_.fill(255);}connected_=connected;buttons_=buttons;sticks_=sticks;}
    std::uint64_t pad_polls()const{return polls_;}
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

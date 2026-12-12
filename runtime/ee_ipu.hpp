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
    struct Vlc {unsigned code,length;int value;};
    // H.262 Annex B syntax tables, represented as numeric prefix/value pairs.
    static constexpr Vlc mba_[]={
        {1,1,1},{3,3,2},{2,3,3},{3,4,4},{2,4,5},{3,5,6},{2,5,7},{7,7,8},{6,7,9},
        {11,8,10},{10,8,11},{9,8,12},{8,8,13},{7,8,14},{6,8,15},{23,10,16},{22,10,17},
        {21,10,18},{20,10,19},{19,10,20},{18,10,21},{35,11,22},{34,11,23},{33,11,24},
        {32,11,25},{31,11,26},{30,11,27},{29,11,28},{28,11,29},{27,11,30},{26,11,31},
        {25,11,32},{24,11,33},{15,11,34},{8,11,35}};
    static constexpr Vlc intra_[]={{1,1,1},{1,2,17}};
    static constexpr Vlc predicted_[]={{1,1,10},{1,2,2},{1,3,8},{3,5,1},{2,5,26},{1,5,18},{1,6,17}};
    static constexpr Vlc bidir_[]={{2,2,12},{3,2,14},{2,3,4},{3,3,6},{2,4,8},{3,4,10},{3,5,1},{2,5,30},{3,6,26},{2,6,22},{1,6,17}};
    static constexpr Vlc motion_[]={{1,1,0},{1,2,1},{1,3,2},{1,4,3},{3,6,4},{5,7,5},{4,7,6},{3,7,7},{11,9,8},{10,9,9},{9,9,10},{17,10,11},{16,10,12},{15,10,13},{14,10,14},{13,10,15},{12,10,16}};
    static constexpr Vlc dmv_[]={{0,1,0},{2,2,1},{3,2,-1}};
    template<std::size_t N> bool decode(const Vlc(&table)[N],unsigned skip,bool sign){
        if(available()<skip)return false;
        auto remaining=available()-skip;bool incomplete=false;
        for(auto entry:table){unsigned n=entry.length,probe=std::min(n,remaining);
            if(peek(probe,skip)!=(entry.code>>(n-probe)))continue;
            unsigned total=n+(sign&&entry.value!=0);
            if(remaining<total){incomplete=true;continue;}
            int value=entry.value;if(sign&&value&&peek(1,skip+n))value=-value;
            consume(skip+total);result_=(U(total)<<16)|(U(value)&65535);have_result_=true;busy_=false;return true;
        }
        if(incomplete)return false;
        consume(skip);result_=0;ctrl_|=0x4000;have_result_=true;busy_=false;return true;
    }
    bool decode_vlc(unsigned skip){
        switch((command_>>26)&3){
        case 0:return decode(mba_,skip,false);
        case 1:switch((ctrl_>>24)&7){case 1:return decode(intra_,skip,false);case 2:return decode(predicted_,skip,false);case 3:return decode(bidir_,skip,false);default:throw std::out_of_range("IPU picture type unsupported");}
        case 2:return decode(motion_,skip,true);
        case 3:return decode(dmv_,skip,false);
        }
        return false;
    }
    bool finish(){
        if(!busy_)return false;
        unsigned op=command_>>28,skip=command_&63;
        if(op==3)return decode_vlc(skip);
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
        if(a==0x10002010){if(v&0x40000000){bool interrupted=busy_;*this={};return interrupted;}ctrl_=(ctrl_&0xc000)|(v&0x07f30000);return false;}
        if(a==0x10002000){if(busy_)throw std::out_of_range("IPU command while busy");
            ctrl_&=~0xc000u;
            if((v>>28)==0&&!(v&0x0fffff80)){size_=0;bp_=v&127;have_result_=false;return true;}
            if((v>>28)==9&&!(v&0x0e00fe00)){threshold_=v&0x01ff01ff;return true;}
            if((v&~0x0c00003fu)==0x30000000u||(v&~63u)==0x40000000u||(v&~63u)==0x50000000u||(v&~63u)==0x58000000u||v==0x60000000u){command_=v;busy_=true;return finish();}
        }
        throw std::out_of_range("active IPU command unsupported: "+std::to_string(v));
    }
    B quant(unsigned bank,unsigned i)const{return quant_.at(bank).at(i);}
    B vq(unsigned i)const{return vq_.at(i);}
};
}

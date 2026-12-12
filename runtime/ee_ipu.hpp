#pragma once
#include <array>
#include "ee_mpeg.hpp"
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>
namespace al64 {
// IPU input FIFO, bit reservoir and table/fixed-length commands.
// MPEG-2 macroblock reconstruction and RAW16 output.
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
    static constexpr Vlc dc_y_[]={{4,3,0},{0,2,1},{1,2,2},{5,3,3},{6,3,4},{14,4,5},{30,5,6},{62,6,7},{126,7,8},{254,8,9},{510,9,10},{511,9,11}};
    static constexpr Vlc dc_c_[]={{0,2,0},{1,2,1},{2,2,2},{6,3,3},{14,4,4},{30,5,5},{62,6,6},{126,7,7},{254,8,8},{510,9,9},{1022,10,10},{1023,10,11}};
    static constexpr Vlc cbp_[]={{7,3,60},{13,4,4},{12,4,8},{11,4,16},{10,4,32},{19,5,12},{18,5,48},{17,5,20},{16,5,40},{15,5,28},{14,5,44},{13,5,52},{12,5,56},{11,5,1},{10,5,61},{9,5,2},{8,5,62},{15,6,24},{14,6,36},{13,6,3},{12,6,63},{23,7,5},{22,7,9},{21,7,17},{20,7,33},{19,7,6},{18,7,10},{17,7,18},{16,7,34},{31,8,7},{30,8,11},{29,8,19},{28,8,35},{27,8,13},{26,8,49},{25,8,21},{24,8,41},{23,8,14},{22,8,50},{21,8,22},{20,8,42},{19,8,15},{18,8,51},{17,8,23},{16,8,43},{15,8,25},{14,8,37},{13,8,26},{12,8,38},{11,8,29},{10,8,45},{9,8,53},{8,8,57},{7,8,30},{6,8,46},{5,8,54},{4,8,58},{7,9,31},{6,9,47},{5,9,55},{4,9,59},{3,9,27},{2,9,39},{1,9,0}};
    std::array<B,1024> raw_{};unsigned outpos_=0,outsize_=0;
    std::array<B,384> csc_in_{};unsigned csc_pos_=0,csc_left_=0;
    std::array<int,64> coeff_{};std::array<int,3> dc_{{128,128,128}};
    unsigned block_=0,position_=0,pattern_=0;bool macro_started_=false,block_started_=false;
    template<class T,std::size_t N> const T* prefix(const T(&table)[N])const{
        for(const auto& e:table){unsigned n;if constexpr(std::is_same_v<T,Vlc>)n=e.length;else n=e.len;if(available()>=n&&peek(n)==e.code)return &e;}return nullptr;
    }
    void store_block(){
        int sum=0;for(int v:coeff_)sum+=v;if(!(sum&1))coeff_[63]^=1;
        auto pixels=mpeg::idct(coeff_);bool field=command_&0x02000000;
        for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x){
            unsigned off=block_<4?((field?2*y+block_/2:y+8*(block_/2))*16+x+8*(block_%2)):256+64*(block_-4)+8*y+x;
            int v=pixels[y*8+x];U bits=U(v)&65535;raw_[2*off]=B(bits);raw_[2*off+1]=B(bits>>8);
        }
        ++block_;block_started_=false;position_=0;coeff_.fill(0);
    }
    bool block_decode(){
        bool intra=command_&0x08000000;unsigned precision=(ctrl_>>16)&3;
        if(ctrl_&0x800000)throw std::out_of_range("IPU MPEG1 BDEC unsupported");
        if(!macro_started_){unsigned skip=command_&63;if(available()<skip)return false;
            if(outpos_!=outsize_)throw std::out_of_range("IPU output not drained");
            consume(skip);raw_.fill(0);block_=position_=0;block_started_=false;coeff_.fill(0);
            if(command_&0x04000000)dc_.fill(128<<precision);
            pattern_=intra?63:64;macro_started_=true;
        }
        if(pattern_==64){auto cbp=prefix(cbp_);if(!cbp){if(available()<9)return false;throw std::out_of_range("IPU invalid CBP");}consume(cbp->length);pattern_=cbp->value;}
        ctrl_=(ctrl_&~0x3f00u)|(pattern_<<8);
        while(block_<6){
            if(!(pattern_&(32>>block_))){++block_;continue;}
            if(!block_started_){
                if(intra){auto d=block_<4?prefix(dc_y_):prefix(dc_c_);if(!d){if(available()<11)return false;throw std::out_of_range("IPU invalid DC code");}
                    unsigned n=d->value;if(available()<d->length+n)return false;int diff=0;if(n){diff=int(peek(n,d->length));if(diff<(1<<(n-1)))diff-=((1<<n)-1);}
                    consume(d->length+n);unsigned k=block_<4?0:block_-3;dc_[k]+=diff;coeff_[0]=std::clamp(dc_[k]*(8>>precision),-2048,2047);position_=1;
                }
                block_started_=true;
            }
            bool first=!intra&&position_==0;const mpeg::Ac* ac=nullptr;static constexpr mpeg::Ac first_ac{1,1,0,1};
            if(first&&available()&&peek(1)==1)ac=&first_ac;
            else{ac=intra&&(ctrl_&0x200000)?prefix(mpeg::b15):prefix(mpeg::b14);if(!ac)ac=prefix(mpeg::common);}
            if(!ac){if(available()<16)return false;throw std::out_of_range("IPU invalid AC code at block "+std::to_string(block_));}
            unsigned n=ac->len;int run=ac->run,level=ac->level;
            if(run==-1){consume(n);store_block();continue;}
            if(run==-2){if(available()<n+18)return false;run=peek(6,n);level=peek(12,n+6);if(level&2048)level-=4096;n+=18;if(!level||level==-2048)throw std::out_of_range("IPU invalid MPEG2 escape");}
            else{if(available()<n+1)return false;if(peek(1,n))level=-level;++n;}
            position_+=unsigned(run);if(position_>=64)throw std::out_of_range("IPU AC coefficient overflow");
            unsigned index=(ctrl_&0x100000?mpeg::alt:mpeg::zig)[position_];auto it=std::find(mpeg::zig.begin(),mpeg::zig.end(),index);unsigned weight=quant_[intra?0:1][it-mpeg::zig.begin()];
            int scale=(ctrl_&0x400000)?mpeg::nonlinear[(command_>>16)&31]:2*int((command_>>16)&31);
            int mag=std::abs(level);int value=intra?mag*int(weight)*scale/16:(2*mag+1)*int(weight)*scale/32;
            coeff_[index]=std::clamp(level<0?-value:value,-2048,2047);++position_;consume(n);
        }
        if(available()<8)return false;
        if(peek(8)==0){unsigned align=(8-bp_%8)%8;if(available()<align+24)return false;consume(align);ctrl_|=peek(24)==1?0x8000:0x4000;}
        outpos_=0;outsize_=768;macro_started_=false;busy_=false;have_result_=false;return true;
    }
    static int floor_div(int v,int d){return v>=0?v/d:-((-v+d-1)/d);}
    bool color_convert(){
        if(outpos_!=outsize_)return false;
        if(!csc_left_){busy_=false;return true;}
        while(csc_pos_<csc_in_.size()&&available()>=8){csc_in_[csc_pos_++]=B(peek(8));consume(8);}
        if(csc_pos_!=csc_in_.size())return false;
        const bool rgb16=command_&0x08000000,dither=command_&0x04000000;
        static constexpr int d[4][4]={{-8,0,-6,2},{4,-4,6,-2},{-5,3,-7,1},{7,-1,5,-3}};
        unsigned th0=threshold_&511,th1=(threshold_>>16)&511;
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){unsigned i=y*16+x,k=(y/2)*8+x/2;
            int yy=floor_div(149*(int(csc_in_[i])-16),64),cb=int(csc_in_[256+k])-128,cr=int(csc_in_[320+k])-128;
            auto clip=[](int half){return std::clamp(floor_div(half+1,2),0,255);};
            int r=clip(yy+floor_div(204*cr,64)),g=clip(yy-floor_div(50*cb,64)-floor_div(104*cr,64)),b=clip(yy+floor_div(258*cb,64));
            unsigned a=128,peak=std::max({r,g,b});if(peak<th0){r=g=b=0;a=0;}else if(peak<th1)a=64;
            if(rgb16){int bias=dither?d[y%4][x%4]:0;auto q=[&](int c){return std::clamp(2*c+bias,0,510)/16;};U v=U(q(r))|(U(q(g))<<5)|(U(q(b))<<10)|(a==64?0x8000u:0);raw_[2*i]=B(v);raw_[2*i+1]=B(v>>8);}
            else{raw_[4*i]=B(r);raw_[4*i+1]=B(g);raw_[4*i+2]=B(b);raw_[4*i+3]=B(a);}
        }
        csc_pos_=0;--csc_left_;outpos_=0;outsize_=rgb16?512:1024;
        if(!csc_left_){busy_=false;return true;}return false;
    }
    bool finish(){
        if(!busy_)return false;
        unsigned op=command_>>28,skip=command_&63;
        if(op==7)return color_convert();
        if(op==2)return block_decode();
        if(op==3)return decode_vlc(skip);
        if(op==4){if(available()<skip+32)return false;consume(skip);result_=peek(32);have_result_=true;busy_=false;return true;}
        unsigned n=op==5?64:32;if(available()<skip+n*8)return false;
        consume(skip);for(unsigned i=0;i<n;++i){B v=B(peek(8,i*8));if(op==5)quant_[(command_>>27)&1][i]=v;else vq_[i]=v;}
        consume(n*8);busy_=false;return true;
    }
public:
    static bool handles(U a){return a==0x10002000||a==0x10002004||a==0x10002010||a==0x10002020||a==0x10002030||a==0x10002034;}
    bool can_pop()const{return outpos_<outsize_;}
    bool pop(B* dst){if(!can_pop())throw std::out_of_range("IPU output FIFO empty");std::copy_n(raw_.begin()+outpos_,16,dst);outpos_+=16;return outpos_==outsize_&&busy_&&(command_>>28)==7?finish():false;}
    bool can_push()const{return size_+16<=fifo_.size();}
    U read(U a)const{switch(a){case 0x10002000:return have_result_?result_:available()>=32?peek(32):0;case 0x10002030:return available()>=32?peek(32):0;case 0x10002004:return busy_?0x80000000:0;case 0x10002034:return available()<32?0x80000000:0;case 0x10002010:return ctrl_|(size_/16)|(std::min(8u,(outsize_-outpos_)/16)<<4)|(busy_?0x80000000:0);case 0x10002020:return bp_|((size_/16)<<8);default:throw std::out_of_range("IPU read");}}
    bool push(const B* src,unsigned n){if(n!=16||!can_push())throw std::out_of_range("IPU FIFO capacity");std::copy_n(src,n,fifo_.begin()+size_);size_+=n;return finish();}
    bool write(U a,U v){
        if(a==0x10002010){if(v&0x40000000){bool interrupted=busy_;*this={};return interrupted;}ctrl_=(ctrl_&0xc000)|(v&0x07f30000);return false;}
        if(a==0x10002000){if(busy_)throw std::out_of_range("IPU command while busy");
            ctrl_&=~0xc000u;
            if((v>>28)==0&&!(v&0x0fffff80)){size_=0;bp_=v&127;have_result_=false;return true;}
            if((v>>28)==9&&!(v&0x0e00fe00)){threshold_=v&0x01ff01ff;return true;}
            if((v&~0x0c0007ffu)==0x70000000u){if(outpos_!=outsize_||bp_%8)throw std::out_of_range("IPU CSC state");command_=v;csc_pos_=0;csc_left_=v&2047;busy_=true;return finish();}
            if((v&~0x0e1f003fu)==0x20000000u||(v&~0x0c00003fu)==0x30000000u||(v&~63u)==0x40000000u||(v&~63u)==0x50000000u||(v&~63u)==0x58000000u||v==0x60000000u){command_=v;busy_=true;return finish();}
        }
        throw std::out_of_range("active IPU command unsupported: "+std::to_string(v));
    }
    B quant(unsigned bank,unsigned i)const{return quant_.at(bank).at(i);}
    B vq(unsigned i)const{return vq_.at(i);}
};
}

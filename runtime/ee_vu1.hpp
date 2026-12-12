#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
#include "ee_gs.hpp"
namespace al64 {
// Synchronous VU1 interpreter; MAC flags have fixed issue-pair latency.
// Full FMAC register hazards and scalar pipeline timing are not modeled.
class EeVu1 {
    using U=std::uint32_t;using H=std::uint16_t;
public:
    using Vec=std::array<U,4>;using Data=std::array<Vec,1024>;using Micro=std::array<U,4096>;
private:
    std::array<Vec,32> vf_{};std::array<H,16> vi_{};Vec acc_{};U imm_=0;
    H mac_=0;std::array<H,4> mac_pending_{};
    Vec vf(unsigned r)const{return r?vf_[r]:Vec{0,0,0,0x3f800000};}
    H vi(unsigned r)const{if(r>15)throw std::out_of_range("VU1 integer register");return r?vi_[r]:0;}
    void put(unsigned r,U v){if(r>15)throw std::out_of_range("VU1 integer destination");if(r)vi_[r]=H(v);}
    static int sx(U v,unsigned bits){return int(std::int64_t(v&((1u<<(bits-1))-1))-std::int64_t(v&(1u<<(bits-1))));}
    static double number(U v){unsigned e=(v>>23)&255;double m=e?std::ldexp(double(0x800000|(v&0x7fffff)),int(e)-150):0;return v>>31?-m:m;}
    static U pack(double v){U s=std::signbit(v)?0x80000000u:0;int e=0;double f=std::frexp(std::fabs(v),&e);if(!f||e+126<=0)return s;if(e+126>255)return s|0x7fffffff;return s|(U(e+126)<<23)|(U(std::ldexp(f,24))&0x7fffff);}
    static bool lane(unsigned m,unsigned k){return m&(8u>>k);}
    static void fail(const char* side,unsigned pc,U w){throw std::out_of_range(std::string("VU1 ")+side+" pc="+std::to_string(pc)+" word="+std::to_string(w));}
    void upper(U w,unsigned pc,const EeVu1& old){
        unsigned f=w&63,d=(w>>6)&31,s=(w>>11)&31,t=(w>>16)&31,m=(w>>21)&15;
        if(w&0x18000000)fail("debug unsupported",pc,w);
        if(f==63&&d==11)return;
        unsigned op=0,bc=4,dst=d;bool acc=false;
        if(f<28){op=f/4;bc=f&3;}
        else if(f>=40&&f<=47){constexpr unsigned ops[]={0,2,6,4,1,3,99,5};op=ops[f-40];}
        else if(f>=60&&d<=3){op=d;bc=f&3;acc=true;}
        else if(f>=60&&d==6){op=6;bc=f&3;acc=true;}
        else if(f>=60&&(d==4||d==5)){
            constexpr int shift[]={0,4,12,15};auto x=old.vf(s);if(t)for(unsigned k=0;k<4;++k)if(lane(m,k)){
                if(d==4)vf_[t][k]=pack(std::ldexp(double(sx(x[k],32)), -shift[f&3]));
                else{double n=std::trunc(std::ldexp(number(x[k]),shift[f&3]));vf_[t][k]=n<=-2147483648.0?0x80000000u:n>=2147483647.0?0x7fffffffu:U(std::int64_t(n));}}
            return;
        }else if(f>=60&&d==10&&f!=63){op=f==60?0:f==61?2:6;acc=true;}
        else if(f>=60&&d==11&&f<=61){op=f==60?1:3;acc=true;}
        else if(f==30||f==34||f==35||f==38||f==39||f==29||f==31){op=f==30?6:f==34?0:f==35?2:f==38?1:f==39?3:f==29?4:5;bc=5;}
        else fail("upper unsupported",pc,w);
        if(op>6)fail("upper unsupported",pc,w);
        auto x=old.vf(s),y=old.vf(t);Vec result=acc?old.acc_:old.vf(dst);
        H flags=0;
        for(unsigned k=0;k<4;++k)if(lane(m,k)){
            double a=number(x[k]),b=number(bc==5?imm_:y[bc==4?k:bc]),c=number(old.acc_[k]);
            double z=op==0?a+b:op==1?a-b:op==2?c+a*b:op==3?c-a*b:op==4?std::max(a,b):op==5?std::min(a,b):a*b;
            result[k]=pack(z);unsigned bit=8u>>k;
            if(result[k]>>31)flags|=H(bit<<4);
            if(z==0.0)flags|=H(bit);
            else if((result[k]&0x7fffffff)==0)flags|=H(bit|(bit<<8));
            else if((result[k]&0x7f800000)==0x7f800000)flags|=H(bit<<12);
        }
        if(op!=4&&op!=5)mac_pending_.back()=flags;
        if(acc)acc_=result;else if(dst)vf_[dst]=result;
    }
    static void kick(unsigned start,const Data& data,EeGs* gs){
        if(!gs)throw std::out_of_range("VU1 XGKICK without GS");
        std::vector<std::uint8_t> packet;packet.reserve(16384);
        unsigned count=0;
        auto append=[&](const Vec& v){for(U w:v)for(unsigned b=0;b<4;++b)packet.push_back(std::uint8_t(w>>(8*b)));};
        for(;;){
            if(count==1024)throw std::out_of_range("VU1 XGKICK missing EOP");
            const auto& tag=data[(start+count)&1023];append(tag);++count;
            unsigned loops=tag[0]&32767,format=(tag[1]>>26)&3,nreg=(tag[1]>>28)&15;if(!nreg)nreg=16;
            unsigned payload=format==0?loops*nreg:format==1?(loops*nreg+1)/2:loops;
            if(payload>1024-count)throw std::out_of_range("VU1 XGKICK packet bounds");
            for(unsigned j=0;j<payload;++j){append(data[(start+count)&1023]);++count;}
            if(tag[0]&0x8000)break;
        }
        gs->gif_packet(packet.data(),count);
    }
public:
    // A branch and E bit each take effect after one further instruction pair.
    unsigned run(unsigned pc,unsigned top,unsigned itop,Data& data,const Micro& code,EeGs* gs=nullptr){
        unsigned target=0;bool delayed=false,end=false;
        for(unsigned steps=0;steps<100000;++steps){
            if(pc>=2048)throw std::out_of_range("VU1 PC bounds");
            mac_=mac_pending_[0];for(unsigned i=0;i<3;++i)mac_pending_[i]=mac_pending_[i+1];
            U l=code[pc*2],u=code[pc*2+1];EeVu1 old=*this;bool jump=false;unsigned next=0;
            if(u>>31)imm_=l;
            upper(u,pc,old);
            if(!(u>>31)){
                unsigned op=l>>25,s=(l>>11)&31,t=(l>>16)&31,d=(l>>6)&31,m=(l>>21)&15,f=l&63;
                auto addr=[&](unsigned reg){return (unsigned(old.vi(reg))+sx(l&2047,11))&1023;};
                auto branch=[&](bool yes){if(yes){jump=true;next=(pc+1+sx(l&2047,11))&2047;}};
                auto load=[&](unsigned a){if(t)for(unsigned k=0;k<4;++k)if(lane(m,k))vf_[t][k]=data[a][k];};
                auto store=[&](unsigned a){auto x=old.vf(s);for(unsigned k=0;k<4;++k)if(lane(m,k))data[a][k]=x[k];};
                switch(op){
                case 0:load(addr(s));break;
                case 1:store(addr(t));break;
                case 4:if(!m||(m&(m-1)))fail("ILW mask",pc,l);for(unsigned k=0;k<4;++k)if(lane(m,k))put(t,data[addr(s)][k]);break;
                case 5:for(unsigned k=0;k<4;++k)if(lane(m,k))data[addr(s)][k]=old.vi(t);break;
                case 8:case 9:{U n=((l>>10)&0x7800)|(l&2047);put(t,op==8?old.vi(s)+n:old.vi(s)-n);break;}
                case 0x18:put(t,old.mac_==old.vi(s));break;
                case 0x1a:put(t,old.mac_&old.vi(s));break;
                case 0x1b:put(t,old.mac_|old.vi(s));break;
                case 0x20:branch(true);break;
                case 0x21:put(t,pc+2);branch(true);break;
                case 0x24:case 0x25:if(op==0x25)put(t,pc+2);jump=true;next=old.vi(s)&2047;break;
                case 0x28:branch(old.vi(s)==old.vi(t));break;
                case 0x29:branch(old.vi(s)!=old.vi(t));break;
                case 0x2c:branch(sx(old.vi(s),16)<0);break;
                case 0x2d:branch(sx(old.vi(s),16)>0);break;
                case 0x2e:branch(sx(old.vi(s),16)<=0);break;
                case 0x2f:branch(sx(old.vi(s),16)>=0);break;
                case 0x40:
                    if(f==0x30||f==0x31||f==0x34||f==0x35){U a=old.vi(s),b=old.vi(t);put(d,f==0x30?a+b:f==0x31?a-b:f==0x34?a&b:a|b);}
                    else if(f==0x32)put(t,old.vi(s)+sx(d,5));
                    else if(d==26&&(f==60||f==61))put(t,f==60?top:itop);
                    else if(d==27&&f==60)kick(old.vi(s)&1023,data,gs);
                    else if(d==12&&(f==60||f==61)){auto x=old.vf(s);if(t)for(unsigned k=0;k<4;++k)if(lane(m,k))vf_[t][k]=x[(k+(f==61))%4];}
                    else if(d==13&&f>=60){unsigned r=(f&1)?t:s;unsigned a=(old.vi(r)-(f>=62))&1023;if(f&1)store(a);else load(a);put(r,old.vi(r)+(f>=62?-1:1));}
                    else if(d==15&&f==60)put(t,old.vf(s)[(l>>21)&3]);
                    else if(d==15&&f==61){if(t)for(unsigned k=0;k<4;++k)if(lane(m,k))vf_[t][k]=U(sx(old.vi(s),16));}
                    else if(d==15&&f==62){if(!m||(m&(m-1)))fail("ILWR mask",pc,l);for(unsigned k=0;k<4;++k)if(lane(m,k))put(t,data[old.vi(s)&1023][k]);}
                    else if(d==15&&f==63){for(unsigned k=0;k<4;++k)if(lane(m,k))data[old.vi(s)&1023][k]=old.vi(t);}
                    else fail("lower special unsupported",pc,l);
                    break;
                default:fail("lower unsupported",pc,l);
                }
            }
            if(end){mac_=mac_pending_.back();mac_pending_.fill(mac_);return steps+1;}
            if(delayed&&jump)fail("branch in delay slot",pc,l);
            pc=delayed?target:((pc+1)&2047);delayed=jump;target=next;end=(u&0x40000000)!=0;
        }
        throw std::out_of_range("VU1 instruction budget");
    }
};
}

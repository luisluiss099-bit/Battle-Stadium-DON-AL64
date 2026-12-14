#include "ee_cpu.hpp"
#include <limits>
#include <cmath>
#include <cstring>
namespace al64 {
namespace {
using U32=std::uint32_t; using U64=std::uint64_t;
U64 sx32(U32 x){return U64(x) | ((x&0x80000000u)?0xffffffff00000000ULL:0);}
U64 sx16(U32 x){return U64(x&0xffffu) | ((x&0x8000u)?0xffffffffffff0000ULL:0);}
bool lt(U64 a,U64 b){return (a^(1ULL<<63))<(b^(1ULL<<63));}
// Diagnostic subset only: ordinary IEEE finite values, excluding subnormal
// inputs/results. Finite inexact arithmetic is approximated toward zero. EE flags and non-IEEE extrema are
// not modelled. Unsupported inputs stop before changing architectural state.
bool normal_or_zero(U32 x) {
    const U32 exponent=x&0x7f800000u;
    return exponent!=0x7f800000u && (exponent!=0 || !(x&0x007fffffu));
}
float as_float(U32 x){float f;std::memcpy(&f,&x,4);return f;}
U32 bits(float f){U32 x;std::memcpy(&x,&f,4);return x;}
bool arithmetic(U32 a,U32 b,U32 op,U32& result){
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    if(!normal_or_zero(a)||!normal_or_zero(b))return false;
    double x=as_float(a),y=as_float(b),z=0;
    switch(op){case 0:z=x+y;break;case 1:z=x-y;break;case 2:z=x*y;break;
        case 3:if(y==0)return false;z=x/y;break;default:return false;}
    if(!std::isfinite(z)||std::fabs(z)>std::numeric_limits<float>::max())return false;
    float f=static_cast<float>(z);
    if(std::fabs(double(f))>std::fabs(z))f=std::nextafter(f,0.0f);
    if(std::fabs(z)<std::numeric_limits<float>::min()){result=std::signbit(z)?0x80000000u:0u;return true;}
    if(!normal_or_zero(bits(f)))return false;
    result=bits(f);return true;
}
U64 satpair(U64 a,U64 b){
    U64 result=0;
    for(unsigned i=0;i<2;++i){U64 sum=U32(a>>(32*i))+U64(U32(b>>(32*i)));
        result|=(sum>0xffffffffULL?0xffffffffULL:sum)<<(32*i);}
    return result;
}
}
StepResult step(EeCpu& c,EeMemory& m){
    const U32 p=c.pc; U32 w=0;
    auto stop=[&](Stop s){return StepResult{s,p,w};};
    try {w=m.read32(p);} catch(const std::exception&){return stop(Stop::memory_fault);}
    const U32 op=w>>26,rs=(w>>21)&31,rt=(w>>16)&31,rd=(w>>11)&31,sa=(w>>6)&31,fn=w&63,imm=w&0xffff;
    const auto a=c.gpr[rs].lo,b=c.gpr[rt].lo;
    auto put=[&](U32 r,U64 x){if(r)c.gpr[r].lo=x;};
    bool branch=false,annul=false;U32 dest=0;
    const bool control=(op>=2&&op<=7)||(op>=20&&op<=23)||(op==1&&rt<=3)||(op==17&&rs==8&&rt<=3)||(op==0&&(fn==8||fn==9));
    if(c.delay&&control)return stop(Stop::branch_in_delay);
    auto jump=[&](U32 d){branch=true;dest=d;};
    auto cond=[&](bool t){jump(t?p+4+U32(sx16(imm)*4):p+8);};
    try {
        switch(op){
        case 0:
            switch(fn){
            case 0: if(rs)return stop(Stop::unsupported);put(rd,sx32(U32(b)<<sa));break;
            case 2: if(rs)return stop(Stop::unsupported);put(rd,sx32(U32(b)>>sa));break;
            case 3: if(rs)return stop(Stop::unsupported);put(rd,sx32((U32(b)>>sa)|((b&0x80000000u)&&sa?(0xffffffffu<<(32-sa)):0u)));break;
            case 4:if(sa)return stop(Stop::unsupported);put(rd,sx32(U32(b)<<(a&31)));break;
            case 6:if(sa)return stop(Stop::unsupported);put(rd,sx32(U32(b)>>(a&31)));break;
            case 7:{if(sa)return stop(Stop::unsupported);unsigned sh=a&31;put(rd,sx32((U32(b)>>sh)|((b&0x80000000u)&&sh?(0xffffffffu<<(32-sh)):0u)));break;}
            case 8: if(rt||rd||sa)return stop(Stop::unsupported);jump(U32(a));break;
            case 9: if(rt||sa)return stop(Stop::unsupported);put(rd,sx32(p+8));jump(U32(a));break;
            case 10:if(sa)return stop(Stop::unsupported);if(!b)put(rd,a);break;
            case 11:if(sa)return stop(Stop::unsupported);if(b)put(rd,a);break;
            case 12: return stop(Stop::syscall);
            case 15: if(rs||rt||rd||(sa!=0&&sa!=16))return stop(Stop::unsupported);break; // synchronous RAM-only reference
            case 0x10: if(rs||rt||sa)return stop(Stop::unsupported);put(rd,c.hi);break;
            case 0x11: if(rt||rd||sa)return stop(Stop::unsupported);c.hi=a;break;
            case 0x12: if(rs||rt||sa)return stop(Stop::unsupported);put(rd,c.lo);break;
            case 0x13: if(rt||rd||sa)return stop(Stop::unsupported);c.lo=a;break;
            case 0x18:case 0x19:{
                if(sa)return stop(Stop::unsupported);
                const auto signed_word=[](U32 v){return std::int64_t(v)-(v&0x80000000u?0x100000000LL:0);};
                U64 product=fn==0x18?U64(signed_word(U32(a))*signed_word(U32(b))):U64(U32(a))*U32(b);
                c.lo=sx32(U32(product));c.hi=sx32(U32(product>>32));put(rd,c.lo);break;
            }
            case 0x1a:case 0x1b:{
                if(sa||rd)return stop(Stop::unsupported);
                const U32 x=U32(a),y=U32(b);U32 q=0,r=0;
                if(fn==0x1b){q=y?x/y:0xffffffffu;r=y?x%y:x;}
                else{
                    const auto sw=[](U32 v){return std::int64_t(v)-(v&0x80000000u?0x100000000LL:0);};
                    q=y?U32(sw(x)/sw(y)):(x&0x80000000u?1u:0xffffffffu);
                    r=y?U32(sw(x)%sw(y)):x;
                }
                c.lo=sx32(q);c.hi=sx32(r);break;
            }
            case 0x21: if(sa)return stop(Stop::unsupported);put(rd,sx32(U32(a)+U32(b)));break;
            case 0x23: if(sa)return stop(Stop::unsupported);put(rd,sx32(U32(a)-U32(b)));break;
            case 0x24: if(sa)return stop(Stop::unsupported);put(rd,a&b);break;
            case 0x25: if(sa)return stop(Stop::unsupported);put(rd,a|b);break;
            case 0x26: if(sa)return stop(Stop::unsupported);put(rd,a^b);break;
            case 0x27: if(sa)return stop(Stop::unsupported);put(rd,~(a|b));break;
            case 0x2a: if(sa)return stop(Stop::unsupported);put(rd,lt(a,b));break;
            case 0x2b: if(sa)return stop(Stop::unsupported);put(rd,a<b);break;
            case 0x2d: if(sa)return stop(Stop::unsupported);put(rd,a+b);break;
            case 0x2f: if(sa)return stop(Stop::unsupported);put(rd,a-b);break;
            case 0x14:if(sa)return stop(Stop::unsupported);put(rd,b<<(a&63));break;
            case 0x16:if(sa)return stop(Stop::unsupported);put(rd,b>>(a&63));break;
            case 0x17:{if(sa)return stop(Stop::unsupported);unsigned sh=a&63;put(rd,(b>>sh)|((b>>63)&&sh?(~0ULL<<(64-sh)):0));break;}
            case 0x38:case 0x3c:if(rs)return stop(Stop::unsupported);put(rd,b<<(sa+(fn==0x3c?32:0)));break;
            case 0x3a:case 0x3e:if(rs)return stop(Stop::unsupported);put(rd,b>>(sa+(fn==0x3e?32:0)));break;
            case 0x3b:case 0x3f:{
                if(rs)return stop(Stop::unsupported);
                unsigned sh=sa+(fn==0x3f?32:0);
                put(rd,(b>>sh)|((b>>63)&&sh?(~0ULL<<(64-sh)):0));break;
            }
            default:return stop(Stop::unsupported);
            }break;
        case 1:
            if(rt<=3){
                const bool take=(rt&1)?!lt(a,0):lt(a,0);
                if(take||rt<2)cond(take);else annul=true;
            }else if(rt==0x18)c.sa_bits=U32((a^imm)&15)*8;
            else if(rt==0x19)c.sa_bits=U32((a^imm)&7)*16;
            else return stop(Stop::unsupported);
            break;
        case 16:
            if((w&0x7ff)==0&&(rd==12||rd==14||rd==30||rd==28||rd==29)){
                auto& value=rd==12?c.cop0_status:rd==14?c.cop0_epc:rd==28?c.cop0_taglo:rd==29?c.cop0_taghi:c.cop0_error_epc;
                if(rs==0)put(rt,sx32(value));
                else if(rs==4)value=U32(b);
                else return stop(Stop::unsupported);
            }else if(w==0x42000038u)c.cop0_status|=0x10000u;
            else if(w==0x42000039u)c.cop0_status&=~0x10000u;
            else if(w==0x42000018u){
                if(c.delay||!(c.cop0_status&6))return stop(Stop::unsupported);
                if(c.cop0_status&4){c.pc=c.cop0_error_epc;c.cop0_status&=~4u;}
                else{c.pc=c.cop0_epc;c.cop0_status&=~2u;}
                return stop(Stop::none);
            }else return stop(Stop::unsupported);
            break;
        case 17:
            if(rs==16){
                const U32 x=c.fpr[rd],y=c.fpr[rt];U32 result=0;
                if(fn==5||fn==6||fn==7){
                    if(rt)return stop(Stop::unsupported);
                    result=fn==5?(x&0x7fffffffu):fn==7?(x^0x80000000u):x;
                    c.fpr[sa]=result;
                }else if((fn==0x30||fn==0x32||fn==0x34||fn==0x36)&&!sa){
                    // EE compares exponent-255 values as extended finite magnitudes;
                    // exponent-zero values behave as signed zero, including denormals.
                    U32 a=x,b=y;if(!(a&0x7f800000u))a=0;if(!(b&0x7f800000u))b=0;
                    const auto key=[](U32 v){return (v&0x80000000u)?~v:(v^0x80000000u);};
                    bool yes=fn==0x32?a==b:fn==0x34?key(a)<key(b):fn==0x36?key(a)<=key(b):false;
                    c.fcr31=(c.fcr31&~(1u<<23))|(yes?(1u<<23):0);
                }else if(fn==0x24&&!rt){
                    if(!normal_or_zero(x))return stop(Stop::unsupported);
                    const double v=std::trunc(double(as_float(x)));
                    if(v<-2147483648.0||v>=2147483648.0)return stop(Stop::unsupported);
                    c.fpr[sa]=U32(static_cast<std::int64_t>(v));
                }else if(fn==4&&!rd){
                    if(!normal_or_zero(y)||(y&0x80000000u&&y!=0x80000000u))return stop(Stop::unsupported);
                    double z=std::sqrt(double(as_float(y&0x7fffffffu)));float f=static_cast<float>(z);
                    if(double(f)>z)f=std::nextafter(f,0.0f);c.fpr[sa]=bits(f);
                }else if(fn==0x28||fn==0x29){
                    if(!normal_or_zero(x)||!normal_or_zero(y))return stop(Stop::unsupported);
                    const auto a=as_float(x),b=as_float(y);c.fpr[sa]=a==b?(fn==0x28?x&y:x|y):(fn==0x28?(a>b?x:y):(a<b?x:y));
                }else if(fn==3&&!(y&0x7f800000u)){
                    // EE DIV.S by zero (exponent-zero divisor, denormals included): no trap,
                    // result is +/-max float with sign x^y; D|SD flags, or I|SI for 0/0.
                    if(!normal_or_zero(x))return stop(Stop::unsupported);
                    const bool zero_num=!(x&0x7f800000u);
                    c.fpr[sa]=((x^y)&0x80000000u)|0x7f7fffffu;
                    c.fcr31|=zero_num?((1u<<17)|(1u<<6)):((1u<<16)|(1u<<5));
                }else if(fn<=3){
                    if(!arithmetic(x,y,fn,result))return stop(Stop::unsupported);
                    c.fpr[sa]=result;
                }else if(fn>=0x1c&&fn<=0x1f){
                    U32 product=0;
                    if((fn>=0x1e&&sa)||!arithmetic(x,y,2,product)||!arithmetic(c.fpu_acc,product,fn&1,result))return stop(Stop::unsupported);
                    if(fn>=0x1e)c.fpu_acc=result;else c.fpr[sa]=result;
                }else if(fn>=0x18&&fn<=0x1a){
                    if(sa||!arithmetic(x,y,fn-0x18,result))return stop(Stop::unsupported);
                    c.fpu_acc=result;
                }else return stop(Stop::unsupported);
            }else if(rs==8&&rt<=3){
                const bool yes=((c.fcr31>>23)&1u)==(rt&1u);
                if(yes||rt<2)cond(yes);else annul=true;
            }else if(rs==20&&fn==0x20&&!rt){
                const U32 x=c.fpr[rd];const auto v=std::int64_t(x)-(x&0x80000000u?0x100000000LL:0);
                float f=static_cast<float>(v);if(std::fabs(double(f))>std::fabs(double(v)))f=std::nextafter(f,0.0f);
                c.fpr[sa]=bits(f);
            }else{
                if((w&0x7ff)!=0)return stop(Stop::unsupported);
                if(rs==4)c.fpr[rd]=U32(b);
                else if(rs==0)put(rt,sx32(c.fpr[rd]));
                else if(rs==6&&rd==31&&U32(b)==0)c.fcr31=0;
                else if(rs==2&&rd==31)put(rt,sx32(c.fcr31));
                else return stop(Stop::unsupported);
            }
            break;
        case 18:
            if(rs>=16){
                // Bounded VU0 macro-mode broadcast multiply/add, no microprogram or MAC flags.
                const auto read_vf=[&](unsigned i){return i?c.vf[i]:EeCpu::VuVec{0,0,0,0x3f800000};};
                const auto x=read_vf(rd),y=read_vf(rt);
                unsigned operation=0,bc=fn&3;bool accumulator=false;
                if(fn>=60){const auto f=sa*4+(fn&3);accumulator=true;
                    if(f>=24&&f<28){operation=0;bc=f&3;}
                    else if(f>=8&&f<12){operation=1;bc=f&3;}
                    else return stop(Stop::unsupported);
                }else if(fn>=8&&fn<12)operation=1;
                else if(fn>=24&&fn<28)operation=0;
                else return stop(Stop::unsupported);
                auto result=accumulator?c.vu_acc:read_vf(sa);
                for(unsigned i=0;i<4;++i)if(rs&(8u>>i)){
                    U32 mul=0,val=0;if(!arithmetic(x[i],y[bc],2,mul))return stop(Stop::unsupported);
                    if(operation){if(!arithmetic(c.vu_acc[i],mul,0,val))return stop(Stop::unsupported);}else val=mul;
                    result[i]=val;
                }
                if(accumulator)c.vu_acc=result;else if(sa)c.vf[sa]=result;break;
            }
            if(w&0x7fe)return stop(Stop::unsupported);
            if(rs==5){if(rd)c.vf[rd]={U32(b),U32(b>>32),U32(c.gpr[rt].hi),U32(c.gpr[rt].hi>>32)};}
            else if(rs==1){const auto v=rd?c.vf[rd]:EeCpu::VuVec{0,0,0,0x3f800000};if(rt)c.gpr[rt]={U64(v[0])|(U64(v[1])<<32),U64(v[2])|(U64(v[3])<<32)};}
            else if(rs==6&&rd==28)m.graphics().vu_reset(U32(b));
            else if(rs==2&&rd==28)put(rt,sx32(m.graphics().vu_control()));
            else if(rs==2&&rd==29)put(rt,0); // idle, no VU microprogram accepted
            else return stop(Stop::unsupported);
            break;
        case 2:jump(((p+4)&0xf0000000u)|((w&0x03ffffffu)<<2));break;
        case 3:put(31,sx32(p+8));jump(((p+4)&0xf0000000u)|((w&0x03ffffffu)<<2));break;
        case 4:cond(a==b);break;
        case 5:cond(a!=b);break;
        case 6:if(rt)return stop(Stop::unsupported);cond(a==0||lt(a,0));break;
        case 7:if(rt)return stop(Stop::unsupported);cond(a!=0&&!lt(a,0));break;
        case 9:put(rt,sx32(U32(a)+U32(sx16(imm))));break;
        case 10:put(rt,lt(a,sx16(imm)));break;
        case 11:put(rt,a<sx16(imm));break;
        case 12:put(rt,a&imm);break;
        case 13:put(rt,a|imm);break;
        case 14:put(rt,a^imm);break;
        case 15:if(rs)return stop(Stop::unsupported);put(rt,sx32(imm<<16));break;
        case 20:case 21:case 22:case 23:{
            if(op>=22&&rt)return stop(Stop::unsupported);
            const bool take=op==20?a==b:op==21?a!=b:op==22?(a==0||lt(a,0)):(a!=0&&!lt(a,0));
            if(take)cond(true);else annul=true;
            break;
        }
        case 25:put(rt,a+sx16(imm));break;
        case 26:case 27:case 34:case 38:{
            const U32 addr=U32(a+sx16(imm));const unsigned size=op<=27?8:4, offset=addr&(size-1);
            const U32 base=addr&~U32(size-1);const bool left=op==26||op==34;
            U64 result=b;
            for(unsigned i=0;i<size;++i){
                if((left&&i>offset)||(!left&&i<offset))continue;
                const unsigned dst=left?i+size-1-offset:i-offset;
                result=(result&~(0xffULL<<(dst*8)))|(U64(m.read8(base+i))<<(dst*8));
            }
            put(rt,size==4?sx32(U32(result)):result);break;
        }
        case 42:case 44:case 45:case 46:{
            const U32 addr=U32(a+sx16(imm));const unsigned size=(op==44||op==45)?8:4, offset=addr&(size-1);
            const U32 base=addr&~U32(size-1);const bool left=op==42||op==44;
            const unsigned begin=left?0:offset,end=left?offset+1:size;
            std::uint8_t bytes[8];
            for(unsigned i=begin;i<end;++i){const unsigned src=left?i+size-1-offset:i-offset;bytes[i-begin]=std::uint8_t(b>>(src*8));}
            // Merge stores only supported to ordinary RAM, not MMIO.
            U32 paddr=base;if(paddr>=0x80000000u&&paddr<0xc0000000u)paddr&=0x1fffffffu;
            if(U64(paddr)+size>ee_ram_size)return stop(Stop::memory_fault);
            m.write(base+begin,bytes,end-begin);break;
        }
        case 28:
            if((fn==0x18||fn==0x19)&&!sa){
                const auto sw=[](U32 v){return std::int64_t(v)-(v&0x80000000u?0x100000000LL:0);};
                U64 product=fn==0x18?U64(sw(U32(a))*sw(U32(b))):U64(U32(a))*U32(b);
                c.lo1=sx32(U32(product));c.hi1=sx32(U32(product>>32));put(rd,c.lo1);
            }else if((fn==0x1a||fn==0x1b)&&!sa&&!rd){
                const U32 x=U32(a),y=U32(b);U32 q=0,r=0;
                if(fn==0x1b){q=y?x/y:0xffffffffu;r=y?x%y:x;}
                else{const auto sw=[](U32 v){return std::int64_t(v)-(v&0x80000000u?0x100000000LL:0);};q=y?U32(sw(x)/sw(y)):(x&0x80000000u?1u:0xffffffffu);r=y?U32(sw(x)%sw(y)):x;}
                c.lo1=sx32(q);c.hi1=sx32(r);
            }else if((fn==0x10||fn==0x12)&&!rs&&!rt&&!sa)put(rd,fn==0x10?c.hi1:c.lo1);
            else if(fn==0x28&&sa==0x10){
                const auto h=satpair(c.gpr[rs].hi,c.gpr[rt].hi);
                const auto l=satpair(a,b);if(rd)c.gpr[rd]={l,h};
             }else if(fn==8&&(sa<=2||(sa>=4&&sa<=6)||(sa>=8&&sa<=10))){
                const unsigned width=sa<4?32:sa<8?16:8,kind=sa&3;
                const U64 mask=(1ULL<<width)-1,sign=1ULL<<(width-1);
                auto packed=[&](U64 x,U64 y){U64 z=0;for(unsigned i=0;i<64;i+=width){U64 a=(x>>i)&mask,b=(y>>i)&mask;U64 v=kind==0?a+b:kind==1?a-b:((a^sign)>(b^sign)?mask:0);z|=(v&mask)<<i;}return z;};
                auto lo=packed(a,b),hi=packed(c.gpr[rs].hi,c.gpr[rt].hi);if(rd)c.gpr[rd]={lo,hi};
            }else if(fn==9&&(sa==0x12||sa==0x13)){
                const auto h=sa==0x12?c.gpr[rs].hi&c.gpr[rt].hi:c.gpr[rs].hi^c.gpr[rt].hi;
                const auto l=sa==0x12?a&b:a^b;if(rd)c.gpr[rd]={l,h};
            }else if(fn==0x29&&(sa==0x12||sa==0x13)){
                const auto h=sa==0x12?c.gpr[rs].hi|c.gpr[rt].hi:~(c.gpr[rs].hi|c.gpr[rt].hi);
                const auto l=sa==0x12?a|b:~(a|b);if(rd)c.gpr[rd]={l,h};
            }else if(fn==0x29&&sa==27&&!rs){
                const U64 lo=(b&0xffffu)*0x0001000100010001ULL;
                const U64 hi=(c.gpr[rt].hi&0xffffu)*0x0001000100010001ULL;
                if(rd)c.gpr[rd]={lo,hi};
            }else if(fn==9&&sa==14){
                if(rd)c.gpr[rd]={b,a}; // PCPYLD
            }else if(fn==0x29&&sa==14){
                const U64 h=c.gpr[rt].hi,l=c.gpr[rs].hi;if(rd)c.gpr[rd]={l,h}; // PCPYUD
            }else if((fn==0x11||fn==0x13)&&!(w&0x001fffc0)){
                if(fn==0x11)c.hi1=a;else c.lo1=a;
            }else return stop(Stop::unsupported);
            break;
        case 30:{
            const U32 addr=U32(a+sx16(imm));if(addr&15)return stop(Stop::unsupported);
            const U64 lo=U64(m.read32(addr))|(U64(m.read32(addr+4))<<32);
            const U64 hi=U64(m.read32(addr+8))|(U64(m.read32(addr+12))<<32);
            if(rt)c.gpr[rt]={lo,hi};break;
        }
        case 54:case 62:{
            const U32 addr=U32(a+sx16(imm));if(addr&15)return stop(Stop::unsupported);
            if(op==54){EeCpu::VuVec v{};for(unsigned j=0;j<4;++j)v[j]=m.read32(addr+4*j);if(rt)c.vf[rt]=v;}
            else{const auto v=rt?c.vf[rt]:EeCpu::VuVec{0,0,0,0x3f800000};std::uint8_t data[16];for(unsigned j=0;j<16;++j)data[j]=std::uint8_t(v[j/4]>>((j%4)*8));m.write(addr,data,16);}
            break;
        }
        case 31:{
            const U32 addr=U32(a+sx16(imm));
            if(addr&15)return stop(Stop::unsupported);
            std::uint8_t data[16];
            for(unsigned j=0;j<8;++j){data[j]=std::uint8_t(b>>(j*8));data[j+8]=std::uint8_t(c.gpr[rt].hi>>(j*8));}
            m.write(addr,data,16);break;
        }
        case 55:{
            const U32 addr=U32(a+sx16(imm));
            if(addr&7)return stop(Stop::memory_fault);
            const U64 low=m.read32(addr),high=m.read32(addr+4);
            put(rt,low|(high<<32));break;
        }
        case 63:{
            const U32 addr=U32(a+sx16(imm));
            if(addr&7)return stop(Stop::memory_fault);
            std::uint8_t data[8];
            for(unsigned j=0;j<8;++j)data[j]=std::uint8_t(b>>(j*8));
            m.write(addr,data,8);break;
        }
        case 32:{const U32 v=m.read8(U32(a+sx16(imm)));put(rt,v&128?sx32(v|0xffffff00u):v);break;}
        case 33:case 37:{
            const U32 addr=U32(a+sx16(imm));if(addr&1)return stop(Stop::memory_fault);
            const U32 v=m.read8(addr)|(U32(m.read8(addr+1))<<8);
            put(rt,op==33?sx16(v):v);break;
        }
        case 36:put(rt,m.read8(U32(a+sx16(imm))));break;
        case 41:{
            const U32 addr=U32(a+sx16(imm));if(addr&1)return stop(Stop::memory_fault);
            const std::uint8_t bytes[]={std::uint8_t(b),std::uint8_t(b>>8)};
            m.write(addr,bytes,2);break;
        }
        case 47:
            // Unified uncached RAM: index tag reads expose an invalid cache line;
            // supported writeback/invalidation operations have no dirty data.
            if(rt==0x10){c.cop0_taglo=0;c.cop0_taghi=0;}
            else if(rt!=0x14&&rt!=0x18&&rt!=0x1a)return stop(Stop::unsupported);
            break;
        case 49:c.fpr[rt]=m.read32(U32(a+sx16(imm)));break;
        case 57:{
            const U32 addr=U32(a+sx16(imm)),v=c.fpr[rt];if(addr&3)return stop(Stop::memory_fault);
            const std::uint8_t bytes[]={std::uint8_t(v),std::uint8_t(v>>8),std::uint8_t(v>>16),std::uint8_t(v>>24)};
            m.write(addr,bytes,4);break;
        }
        case 40:{const auto byte=std::uint8_t(b);m.write(U32(a+sx16(imm)),&byte,1);break;}
        case 35:put(rt,sx32(m.read32(U32(a+sx16(imm)))));break;
        case 39:put(rt,m.read32(U32(a+sx16(imm))));break;
        case 43:{
            const U32 addr=U32(a+sx16(imm));if(addr&3)return stop(Stop::memory_fault);
            const std::uint8_t bytes[]={std::uint8_t(b),std::uint8_t(b>>8),std::uint8_t(b>>16),std::uint8_t(b>>24)};
            m.write(addr,bytes,4);break;
        }
        default:return stop(Stop::unsupported);
        }
    }catch(const std::exception&){return stop(Stop::memory_fault);}
    c.gpr[0]={};
    if(c.delay){c.pc=c.target;c.delay=false;}
    else if(annul)c.pc=p+8;
    else{c.pc=p+4;if(branch){c.delay=true;c.target=dest;}}
    return stop(Stop::none);
}
}

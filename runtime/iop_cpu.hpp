#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <stdexcept>
namespace al64 {
struct IopCpu {
    using U=std::uint32_t;
    std::array<U,32> r{};U pc=0,hi=0,lo=0,target=0,load_value=0;unsigned load_reg=0;bool delay=false;
    enum class Stop {none,opcode,bus,branch_delay};
    // Callbacks implement the IOP address space, including RAM and MMIO.
    using Read=std::function<U(U,unsigned)>;
    using Write=std::function<void(U,U,unsigned)>;
    Stop step(const Read& read,const Write& write){
        U w;try{w=read(pc,4);}catch(const std::exception&){return Stop::bus;}
        U op=w>>26,rs=(w>>21)&31,rt=(w>>16)&31,rd=(w>>11)&31,sa=(w>>6)&31,fn=w&63,imm=w&65535;
        U a=r[rs],b=r[rt],sx=imm|(imm&0x8000?0xffff0000u:0),dest=0,result=0,next_value=0;unsigned dst=0,next_load=0;bool branch=false;
        auto put=[&](unsigned i,U v){dst=i;result=v;};auto load=[&](unsigned i,U v){next_load=i;next_value=v;};
        auto jump=[&](U v){branch=true;dest=v;};auto cond=[&](bool yes){jump(yes?pc+4+sx*4:pc+8);};
        auto lt=[](U x,U y){return (x^0x80000000u)<(y^0x80000000u);};
        auto sar=[](U x,U n){return (x>>n)|((x&0x80000000u)&&n?(0xffffffffu<<(32-n)):0);};
        bool control=(op>=1&&op<=7)||(op==0&&(fn==8||fn==9));if(delay&&control)return Stop::branch_delay;
        try{switch(op){
        case 0:switch(fn){
            case 0:if(rs)return Stop::opcode;put(rd,b<<sa);break;
            case 2:if(rs)return Stop::opcode;put(rd,b>>sa);break;
            case 3:if(rs)return Stop::opcode;put(rd,sar(b,sa));break;
            case 4:if(sa)return Stop::opcode;put(rd,b<<(a&31));break;
            case 6:if(sa)return Stop::opcode;put(rd,b>>(a&31));break;
            case 7:if(sa)return Stop::opcode;put(rd,sar(b,a&31));break;
            case 8:if(rt||rd||sa)return Stop::opcode;jump(a);break;
            case 9:if(rt||sa)return Stop::opcode;put(rd,pc+8);jump(a);break;
            case 0x10:put(rd,hi);break;case 0x11:hi=a;break;case 0x12:put(rd,lo);break;case 0x13:lo=a;break;
            case 0x18:case 0x19:{if(rd||sa)return Stop::opcode;std::uint64_t v=fn==0x18?std::uint64_t(std::int64_t(std::int32_t(a))*std::int64_t(std::int32_t(b))):std::uint64_t(a)*b;lo=U(v);hi=U(v>>32);break;}
            case 0x1a:case 0x1b:{if(rd||sa)return Stop::opcode;
                if(!b){lo=fn==0x1a&&(a&0x80000000u)?1:0xffffffffu;hi=a;}
                else if(fn==0x1a){auto x=std::int64_t(std::int32_t(a)),y=std::int64_t(std::int32_t(b));lo=U(x/y);hi=U(x%y);}
                else{lo=a/b;hi=a%b;}break;}
            case 0x21:put(rd,a+b);break;case 0x23:put(rd,a-b);break;
            case 0x24:put(rd,a&b);break;case 0x25:put(rd,a|b);break;case 0x26:put(rd,a^b);break;case 0x27:put(rd,~(a|b));break;
            case 0x2a:put(rd,lt(a,b));break;case 0x2b:put(rd,a<b);break;default:return Stop::opcode;}
            break;
        case 1:if(rt>1)return Stop::opcode;cond(rt?!lt(a,0):lt(a,0));break;
        case 2:jump(((pc+4)&0xf0000000u)|((w&0x03ffffffu)<<2));break;
        case 3:put(31,pc+8);jump(((pc+4)&0xf0000000u)|((w&0x03ffffffu)<<2));break;
        case 4:cond(a==b);break;case 5:cond(a!=b);break;case 6:if(rt)return Stop::opcode;cond(a==0||lt(a,0));break;case 7:if(rt)return Stop::opcode;cond(a!=0&&!lt(a,0));break;
        case 9:put(rt,a+sx);break;case 10:put(rt,lt(a,sx));break;case 11:put(rt,a<sx);break;
        case 12:put(rt,a&imm);break;case 13:put(rt,a|imm);break;case 14:put(rt,a^imm);break;case 15:if(rs)return Stop::opcode;put(rt,imm<<16);break;
        case 32:case 36:{U v=read(a+sx,1);load(rt,op==32&&(v&128)?v|0xffffff00u:v);break;}
        case 33:case 37:{U v=read(a+sx,2);load(rt,op==33&&(v&32768)?v|0xffff0000u:v);break;}
        case 34:case 38:{
            U address=a+sx,off=address&3,word=read(address&~3u,4);
            U merged=(load_reg&&load_reg==rt)?load_value:b;
            const unsigned shift=op==34?(3-off)*8:off*8;
            if(op==34)merged=(merged&~(0xffffffffu<<shift))|(word<<shift);
            else merged=(merged&~(0xffffffffu>>shift))|(word>>shift);
            load(rt,merged);break;
        }
        case 35:load(rt,read(a+sx,4));break;
        case 42:case 46:{
            U address=a+sx,off=address&3,base=address&~3u;
            U phys=base>=0x80000000u&&base<0xc0000000u?base&0x1fffffffu:base;
            if(phys>=0x200000u)return Stop::bus;
            U word=read(base,4);const unsigned shift=op==42?(3-off)*8:off*8;
            if(op==42)word=(word&~(0xffffffffu>>shift))|(b>>shift);
            else word=(word&~(0xffffffffu<<shift))|(b<<shift);
            write(base,word,4);break;
        }
        case 40:write(a+sx,b,1);break;case 41:write(a+sx,b,2);break;case 43:write(a+sx,b,4);break;
        default:return Stop::opcode;
        }}catch(const std::exception&){return Stop::bus;}
        // The instruction immediately after a load observes the old register.
        if(load_reg&&load_reg!=dst)r[load_reg]=load_value;
        if(dst)r[dst]=result;r[0]=0;load_reg=next_load;load_value=next_value;
        if(delay){pc=target;delay=false;}else{pc+=4;if(branch){delay=true;target=dest;}}
        return Stop::none;
    }
};
}

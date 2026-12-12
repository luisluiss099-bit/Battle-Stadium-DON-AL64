#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
#include <map>
namespace al64 {
struct IopImport {std::string library;std::uint16_t version,ordinal;};
struct IopImage {
    std::uint32_t base=0,entry=0,gp=0;
    std::string name;
    std::vector<std::uint8_t> bytes;
    std::map<std::uint32_t,IopImport> imports;
};
// Sony IRX ELF32 relocatable executable; no guest data is built in.
inline IopImage relocate_irx(const std::vector<std::uint8_t>& file,std::uint32_t base){
    using U=std::uint32_t;using Q=std::uint64_t;using B=std::uint8_t;
    auto get=[](const std::vector<B>& v,std::size_t p,unsigned n){U x=0;for(unsigned i=0;i<n;++i)x|=U(v.at(p+i))<<(i*8);return x;};
    auto u=[&](std::size_t p){return get(file,p,4);};auto h=[&](std::size_t p){return get(file,p,2);};
    auto check=[](bool ok){if(!ok)throw std::runtime_error("invalid/unsupported IRX");};
    check(file.size()>=52&&u(0)==0x464c457f&&file[4]==1&&file[5]==1&&file[6]==1&&h(16)==0xff80&&h(18)==8&&u(20)==1&&h(40)==52&&!(base&15));
    const U ph=u(28),sh=u(32),pn=h(44),sn=h(48),entry=u(24);
    check(h(42)==32&&pn&&Q(ph)+Q(pn)*32<=file.size()&&h(46)==40&&sn&&Q(sh)+Q(sn)*40<=file.size());
    IopImage image;image.base=base;bool load=false,meta=false;U text=0;
    for(U i=0;i<pn;++i){const U p=ph+i*32,type=u(p),off=u(p+4),va=u(p+8),fs=u(p+16),ms=u(p+20);
        check(Q(off)+fs<=file.size());
        if(type==1){check(!load&&va==0&&fs<=ms&&ms&&Q(base)+ms<=0x200000&&entry%4==0&&Q(entry)+4<=fs&&(u(p+24)&1));image.bytes.resize(ms);std::copy_n(file.data()+off,fs,image.bytes.data());image.entry=base+entry;load=true;}
        else if(type==0x70000080u){check(!meta&&fs>=27&&u(off+4)==entry);text=u(off+12);check(Q(base)+u(off+8)<0x200000);image.gp=base+u(off+8);auto end=std::find(file.begin()+off+26,file.begin()+off+fs,0);check(end!=file.begin()+off+fs&&end!=file.begin()+off+26);image.name.assign(file.begin()+off+26,end);meta=true;}
    }
    check(load&&meta&&text<=image.bytes.size()&&Q(entry)+4<=text);
    auto word=[&](U p){check(!(p&3)&&Q(p)+4<=image.bytes.size());return get(image.bytes,p,4);};
    auto put=[&](U p,U v){for(unsigned i=0;i<4;++i)image.bytes.at(p+i)=B(v>>(i*8));};
    for(U i=0;i<sn;++i){U p=sh+i*40;if(u(p+4)!=9)continue;
        U off=u(p+16),size=u(p+20),target=u(p+28);check(u(p+36)==8&&size%8==0&&Q(off)+size<=file.size()&&target<sn);
        const U t=sh+target*40,start=u(t+12),len=u(t+20);check(u(t+8)&2);std::vector<U> pending;
        for(U j=0;j<size;j+=8){U addr=u(off+j),type=u(off+j+4);check(Q(addr)>=start&&Q(addr)+4<=Q(start)+len&&type<=6);U w=word(addr);
            switch(type){
            case 0:break;
            case 2:put(addr,w+base);break;
            case 4:{U dest=(w&0x03ffffffu)<<2;check(Q(base)+dest<0x10000000);put(addr,(w&0xfc000000u)|((dest+base)>>2));break;}
            case 5:check((w>>26)==15);pending.push_back(addr);break;
            case 6:{U lo=w&65535;U signedlo=lo|(lo&0x8000?0xffff0000u:0);for(U a:pending){U hi=word(a),full=((hi&65535)<<16)+signedlo+base;put(a,(hi&0xffff0000u)|((full+0x8000u)>>16));}pending.clear();put(addr,(w&0xffff0000u)|((lo+base)&65535));break;}
            default:check(false);
            }
        }
        check(pending.empty());
    }
    for(U p=0;Q(p)+20<=text;p+=4){if(word(p)!=0x41e00000u||word(p+4)!=0)continue;
        std::string lib;for(U j=0;j<8&&image.bytes[p+12+j];++j)lib+=char(image.bytes[p+12+j]);
        check(!lib.empty());const auto ver=static_cast<std::uint16_t>(word(p+8));
        U a=p+20;while(Q(a)+8<=text&&word(a)==0x03e00008u&&(word(a+4)&0xffff0000u)==0x24000000u){image.imports.emplace(base+a,IopImport{lib,ver,static_cast<std::uint16_t>(word(a+4))});a+=8;}
        check(a>p+20&&Q(a)+8<=text&&word(a)==0&&word(a+4)==0);p=a+4;
    }
    return image;
}
}

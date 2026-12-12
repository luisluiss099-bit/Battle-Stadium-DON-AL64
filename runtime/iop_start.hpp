#pragma once
#include "iop_cpu.hpp"
#include "iop_irx.hpp"
namespace al64 {
struct IopStartResult {
    enum class Stop {returned,import,bus,opcode,budget};
    Stop stop=Stop::budget;
    std::uint32_t pc=0, steps=0, result=0, sio2_control=0;
    std::string detail;
    std::map<std::string,std::uint32_t> libraries;
};
// Isolated startup trial: do not publish side effects or module IDs to EE.
// Registration and SIO2 control configuration are local to this trial.
inline IopStartResult trial_iop_start(const IopImage& image,unsigned limit=100000){
    using U=std::uint32_t;using B=std::uint8_t;
    IopStartResult out;
    std::vector<B> ram(0x200000);
    if(std::uint64_t(image.base)+image.bytes.size()>0x1f0000||image.base<0x10000)throw std::runtime_error("IOP trial layout");
    std::copy(image.bytes.begin(),image.bytes.end(),ram.begin()+image.base);
    IopCpu c;c.pc=image.entry;c.r[28]=image.gp;c.r[29]=0x1fffe0;c.r[31]=0xfffffff0;
    auto physical=[](U a){return a>=0x80000000&&a<0xc0000000?a&0x1fffffffu:a;};
    auto read=[&](U a,unsigned n){a=physical(a);if(a==0x1f808268&&n==4)return out.sio2_control;if(a&(n-1)||std::uint64_t(a)+n>ram.size())throw std::out_of_range("IOP bus");U v=0;for(unsigned i=0;i<n;++i)v|=U(ram[a+i])<<(8*i);return v;};
    auto write=[&](U a,U v,unsigned n){a=physical(a);if(a==0x1f808268&&n==4){out.sio2_control=v&0xfffu;return;}if(a&(n-1)||std::uint64_t(a)+n>ram.size())throw std::out_of_range("IOP bus");for(unsigned i=0;i<n;++i)ram[a+i]=B(v>>(8*i));};
    for(;out.steps<limit;++out.steps){
        out.pc=c.pc;
        if(c.pc==0xfffffff0){out.stop=IopStartResult::Stop::returned;out.result=c.r[2];return out;}
        if(auto it=image.imports.find(c.pc);it!=image.imports.end()){
            const auto& imp=it->second;
            if(imp.library=="loadcore"&&imp.ordinal==6&&!c.delay){
                const U table=c.r[4];
                try{
                    const auto end=std::uint64_t(image.base)+image.bytes.size();
                    if(table<image.base||std::uint64_t(table)+36>end||(table&3)||read(table,4)!=0x41c00000||read(table+4,4)!=0)throw std::runtime_error("bad export header");
                    std::string name;for(unsigned j=0;j<8;++j){char ch=char(read(table+12+j,1));if(!ch)break;name+=ch;}
                    if(name.empty()||out.libraries.count(name))throw std::runtime_error("duplicate/empty export name");
                    // Validate the four standard entry slots; retain the table
                    // address rather than guessing the remaining ordinal layout.
                    for(unsigned j=0;j<4;++j){U ptr=read(table+20+4*j,4);if(ptr&&(ptr<image.base||std::uint64_t(ptr)+4>end||(ptr&3)))throw std::runtime_error("bad export pointer");}
                    out.libraries.emplace(name,table);
                    if(c.load_reg&&c.load_reg!=2)c.r[c.load_reg]=c.load_value;
                    c.load_reg=0;c.r[2]=0;c.pc=c.r[31];continue;
                }catch(const std::exception& ex){out.stop=IopStartResult::Stop::bus;out.detail=ex.what();return out;}
            }
            out.stop=IopStartResult::Stop::import;out.detail=imp.library+":"+std::to_string(imp.ordinal);return out;
        }
        auto s=c.step(read,write);if(s!=IopCpu::Stop::none){out.stop=s==IopCpu::Stop::bus?IopStartResult::Stop::bus:IopStartResult::Stop::opcode;return out;}
    }
    out.pc=c.pc;return out;
}
}

#include "diagnostic.hpp"
#include "ee_kernel.hpp"
#include <sstream>
#include <memory>
#include <stdexcept>
namespace al64 {
std::string diagnose(const ReadAt& read,unsigned limit){
    if(!limit||limit>10000000)throw std::invalid_argument("Step limit outside 1..10000000");
    auto image=load_elf(read_game_elf(read));EeCpu cpu;cpu.pc=image.entry;EeKernel kernel(image.image_end,image.writable_bss,image.writable_load);
    std::shared_ptr<const IsoDisc> disc;
    std::uint8_t magic[4];read(0,magic,4);
    if(!(magic[0]==0x7f&&magic[1]=='E'&&magic[2]=='L'&&magic[3]=='F'))disc=std::make_shared<IsoDisc>(read);
    kernel.iop.emplace(disc);kernel.iop->start(image.memory);
    std::ostringstream log;
    log<<"AL64 native ARM64 diagnostic\nELF entry=0x"<<std::hex<<image.entry<<" end=0x"<<image.image_end
       <<std::dec<<" segments="<<image.segments<<"\n";
    unsigned calls=0;
    for(unsigned n=0;n<limit;++n){
        auto s=kernel_step(kernel,cpu,image.memory);
        if(s.stop==Stop::none)continue;
        if(s.stop==Stop::syscall){
            auto id=static_cast<std::uint32_t>(cpu.gpr[3].lo);
            const auto a=cpu.gpr[4].lo,b=cpu.gpr[5].lo,d=cpu.gpr[6].lo,ra=cpu.gpr[31].lo;
            auto k=handle_syscall(kernel,cpu,image.memory);
            if(calls++<64||k!=KernelResult::handled)
                log<<"syscall 0x"<<std::hex<<id<<" "<<syscall_name(id)<<" at 0x"<<s.pc
                   <<std::dec<<" status="<<static_cast<int>(k)<<" step="<<n
                   <<std::hex<<" a0=0x"<<a<<" a1=0x"<<b<<" a2=0x"<<d<<" ra=0x"<<ra<<"\n";
            if(k==KernelResult::handled)continue;
        }
        log<<"STOP step="<<std::dec<<n<<" reason="<<static_cast<int>(s.stop)
           <<" pc=0x"<<std::hex<<s.pc<<" opcode=0x"<<s.word<<" custom="<<kernel.custom_active<<"\n";
        if(kernel.iop&&!kernel.iop->last_error().empty())log<<kernel.iop->last_error()<<"\n";
        return log.str();
    }
    log<<"Step budget reached: "<<std::dec<<limit<<" PC=0x"<<std::hex<<cpu.pc<<"\n";
    return log.str();
}
}

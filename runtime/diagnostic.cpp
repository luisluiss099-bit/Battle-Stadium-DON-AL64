#include "diagnostic.hpp"
#include "ee_kernel.hpp"
#include <sstream>
#include <stdexcept>
namespace al64 {
std::string diagnose(const ReadAt& read,unsigned limit){
    if(!limit||limit>5000000)throw std::invalid_argument("Step limit outside 1..5000000");
    auto image=load_elf(read_game_elf(read));EeCpu cpu;cpu.pc=image.entry;EeKernel kernel(image.image_end);
    std::ostringstream log;
    log<<"AL64 native ARM64 diagnostic\nELF entry=0x"<<std::hex<<image.entry<<" end=0x"<<image.image_end
       <<std::dec<<" segments="<<image.segments<<"\n";
    unsigned calls=0;
    for(unsigned n=0;n<limit;++n){
        auto s=step(cpu,image.memory);
        if(s.stop==Stop::none)continue;
        if(s.stop==Stop::syscall){
            auto id=static_cast<std::uint32_t>(cpu.gpr[3].lo);
            auto k=handle_syscall(kernel,cpu,image.memory);
            if(calls++<64||k!=KernelResult::handled)
                log<<"syscall 0x"<<std::hex<<id<<" "<<syscall_name(id)<<" at 0x"<<s.pc
                   <<std::dec<<" status="<<static_cast<int>(k)<<" step="<<n<<"\n";
            if(k==KernelResult::handled)continue;
        }
        log<<"STOP step="<<std::dec<<n<<" reason="<<static_cast<int>(s.stop)
           <<" pc=0x"<<std::hex<<s.pc<<" opcode=0x"<<s.word<<"\n";
        return log.str();
    }
    log<<"Step budget reached: "<<std::dec<<limit<<" PC=0x"<<std::hex<<cpu.pc<<"\n";
    return log.str();
}
}

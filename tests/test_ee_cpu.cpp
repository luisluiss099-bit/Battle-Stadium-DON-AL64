#include "ee_cpu.hpp"
#include <stdexcept>
#include <iostream>
using namespace al64;
using U32=std::uint32_t;
void check(bool b){if(!b)throw std::runtime_error("CPU check failed");}
void word(EeMemory& m,U32 p,U32 v){const std::uint8_t b[]={std::uint8_t(v),std::uint8_t(v>>8),std::uint8_t(v>>16),std::uint8_t(v>>24)};m.write(p,b,4);}
U32 i(U32 op,U32 s,U32 t,U32 imm){return(op<<26)|(s<<21)|(t<<16)|(imm&65535);}
U32 r(U32 s,U32 t,U32 d,U32 fn){return(s<<21)|(t<<16)|(d<<11)|fn;}
int main(){
    EeMemory m; EeCpu c;c.pc=0x1000;c.gpr[1].hi=0x1234;
    word(m,0x1000,i(9,0,1,0xffff)); // addiu r1,r0,-1
    word(m,0x1004,i(9,0,0,1)); // writes to r0 ignored
    word(m,0x1008,i(43,0,1,0x200)); // sw
    word(m,0x100c,i(35,0,2,0x200)); // lw
    word(m,0x1010,i(4,1,2,2)); // beq target 0x101c
    word(m,0x1014,i(9,0,3,5)); // delay
    word(m,0x1018,i(9,0,3,9)); // skipped
    word(m,0x101c,i(5,1,2,3)); // bne not taken
    word(m,0x1020,i(9,0,4,7)); // delay
    word(m,0x1024,0xc); // syscall
    for(int n=0;n<8;++n)check(step(c,m).stop==Stop::none);
    check(c.pc==0x1024&&c.gpr[1].lo==~0ULL&&c.gpr[1].hi==0x1234&&c.gpr[0].lo==0);
    check(c.gpr[2].lo==~0ULL&&c.gpr[3].lo==5&&c.gpr[4].lo==7&&m.read32(0x200)==0xffffffffu);
    check(step(c,m).stop==Stop::syscall&&c.pc==0x1024);
    word(m,0x1024,i(35,0,2,1));check(step(c,m).stop==Stop::memory_fault&&c.pc==0x1024);
    word(m,0x1024,0xffffffff);check(step(c,m).stop==Stop::unsupported);
    // PADDUW saturates each lane independently, including aliased destination.
    c.gpr[5]={0x00000001ffffffffULL,0x8000000000000002ULL};
    c.gpr[6]={0x0000000200000001ULL,0x8000000000000003ULL};
    word(m,0x1024,(28u<<26)|(5u<<21)|(6u<<16)|(5u<<11)|(16u<<6)|0x28);
    check(step(c,m).stop==Stop::none&&c.gpr[5].lo==0x00000003ffffffffULL&&c.gpr[5].hi==0xffffffff00000005ULL);
    word(m,0x1028,(3u<<26)|(0x1100u>>2));word(m,0x102c,0);
    check(step(c,m).stop==Stop::none&&c.gpr[31].lo==0x1030&&c.delay);
    check(step(c,m).stop==Stop::none&&c.pc==0x1100);
    word(m,0x1100,r(31,0,0,8));word(m,0x1104,0);
    check(step(c,m).stop==Stop::none&&c.delay);
    check(step(c,m).stop==Stop::none&&c.pc==0x1030);
    c.gpr[7].lo=0x80000005u;
    word(m,0x1030,i(1,7,0x19,3));
    word(m,0x1034,i(1,7,0x18,3));
    word(m,0x1038,(17u<<26)|(4u<<21)|(7u<<16)|(12u<<11));
    word(m,0x103c,(17u<<26)|(8u<<16)|(12u<<11));
    check(step(c,m).stop==Stop::none&&c.sa_bits==96);
    check(step(c,m).stop==Stop::none&&c.sa_bits==48);
    check(step(c,m).stop==Stop::none&&c.fpr[12]==0x80000005u);
    check(step(c,m).stop==Stop::none&&c.gpr[8].lo==0xffffffff80000005ULL);
    std::cout<<"EE CPU checks passed\n";
}

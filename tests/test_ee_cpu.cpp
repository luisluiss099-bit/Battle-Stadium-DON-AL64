#include "ee_cpu.hpp"
#include <stdexcept>
#include <iostream>
#include <string>
using namespace al64;
using U32=std::uint32_t;
void check_at(bool b,int line){if(!b)throw std::runtime_error("CPU check failed at line "+std::to_string(line));}
#define check(b) check_at((b),__LINE__)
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
    word(m,0x1024,0x48000000);check(step(c,m).stop==Stop::unsupported); // COP2 not implemented
    // PADDUW saturates each lane independently, including aliased destination.
    c.gpr[5]={0x00000001ffffffffULL,0x8000000000000002ULL};
    c.gpr[6]={0x0000000200000001ULL,0x8000000000000003ULL};
    word(m,0x1024,(28u<<26)|(5u<<21)|(6u<<16)|(5u<<11)|(16u<<6)|0x28);
    check(step(c,m).stop==Stop::none&&c.gpr[5].lo==0x00000003ffffffffULL&&c.gpr[5].hi==0xffffffff00000005ULL);
    // Signed halfword min/max, then PPACB, matching the MPEG RAW16 clamp path.
    c.gpr[8]={0x0100ffff00ff0080ULL,0x7fff800001010000ULL};c.gpr[3]={0x00ff00ff00ff00ffULL,0x00ff00ff00ff00ffULL};
    word(m,0x2300,0x710341e8);word(m,0x2304,0x710041c8);c.pc=0x2300;
    check(step(c,m).stop==Stop::none&&c.gpr[8].lo==0x00ffffff00ff0080ULL&&c.gpr[8].hi==0x00ff800000ff0000ULL);
    check(step(c,m).stop==Stop::none&&c.gpr[8].lo==0x00ff000000ff0080ULL&&c.gpr[8].hi==0x00ff000000ff0000ULL);
    c.gpr[9]={0x0004000300020001ULL,0x0008000700060005ULL};word(m,0x2308,(28u<<26)|(9u<<21)|(8u<<16)|(9u<<11)|(27u<<6)|8u);
    check(step(c,m).stop==Stop::none&&c.gpr[9].lo==0xff00ff00ff00ff80ULL&&c.gpr[9].hi==0x0807060504030201ULL);
    // Noncanonical rs field in inline MPEG constant has no effect on DSRA32.
    c.pc=0x230c;c.gpr[31].lo=0x8000000000000000ULL;word(m,0x230c,0x00ff00ff);
    check(step(c,m).stop==Stop::none&&c.pc==0x2310&&c.gpr[0].lo==0);
    word(m,0x2310,(7u<<21)|(31u<<16)|(10u<<11)|(3u<<6)|0x3fu);
    check(step(c,m).stop==Stop::none&&c.gpr[10].lo==0xfffffffff0000000ULL);
    // Movie motion compensation: lane shifts, unpack and funnel shift with aliasing.
    c.pc=0x2314;c.gpr[25]={~0ULL,~0ULL};word(m,0x2314,0x7019cbf6);
    check(step(c,m).stop==Stop::none&&c.gpr[25].lo==0x0001000100010001ULL&&c.gpr[25].hi==c.gpr[25].lo);
    c.gpr[10]={0x0807060504030201ULL,0x100f0e0d0c0b0a09ULL};word(m,0x2318,0x700a4688);
    check(step(c,m).stop==Stop::none&&c.gpr[8].lo==0x0004000300020001ULL&&c.gpr[8].hi==0x0008000700060005ULL);
    c.gpr[8]={0x0706050403020100ULL,0x0f0e0d0c0b0a0908ULL};c.gpr[9]={0x1716151413121110ULL,0x1f1e1d1c1b1a1918ULL};c.sa_bits=8;
    word(m,0x231c,0x71084ee8); // QFSRV r9,r8,r8, aliased source halves
    check(step(c,m).stop==Stop::none&&c.gpr[9].lo==0x0807060504030201ULL&&c.gpr[9].hi==0x000f0e0d0c0b0a09ULL);
    // Three-operand MADD and MADDU, including both accumulator banks.
    c.pc=0x2320;c.lo=0xfffffffe;c.hi=0;c.gpr[3].lo=2;c.gpr[6].lo=3;c.gpr[4].hi=0x1234;
    word(m,0x2320,0x70662000);
    check(step(c,m).stop==Stop::none&&c.lo==4&&c.hi==1&&c.gpr[4].lo==4&&c.gpr[4].hi==0x1234);
    c.gpr[3].lo=~0ULL;c.gpr[6].lo=2;c.lo=0;c.hi=0;
    word(m,0x2324,0x70662000);check(step(c,m).stop==Stop::none&&c.lo==~1ULL&&c.hi==~0ULL&&c.gpr[4].lo==~1ULL);
    c.lo1=0;c.hi1=0;word(m,0x2328,0x70662021);
    check(step(c,m).stop==Stop::none&&c.lo1==~1ULL&&c.hi1==1&&c.hi==~0ULL);
    word(m,0x232c,0x70660020);check(step(c,m).stop==Stop::none&&c.lo1==0xfffffffffffffffcULL&&c.hi1==1&&c.gpr[0].lo==0);
    // PEXEW and PPACW, used for constructing post-movie vector packets.
    c.pc=0x2330;c.gpr[2]={0x2222222211111111ULL,0x4444444433333333ULL};
    word(m,0x2330,0x70021789);check(step(c,m).stop==Stop::none&&c.gpr[2].lo==0x2222222233333333ULL&&c.gpr[2].hi==0x4444444411111111ULL);
    c.gpr[3]={0x6666666655555555ULL,0x8888888877777777ULL};word(m,0x2334,0x704314c8);
    check(step(c,m).stop==Stop::none&&c.gpr[2].lo==0x7777777755555555ULL&&c.gpr[2].hi==0x1111111133333333ULL);
    c.gpr[8]={0x0004000300020001ULL,0x0008000700060005ULL};c.gpr[9]={0x000c000b000a0009ULL,0x0010000f000e000dULL};
    word(m,0x2338,(28u<<26)|(9u<<21)|(8u<<16)|(8u<<11)|(23u<<6)|8u);
    check(step(c,m).stop==Stop::none&&c.gpr[8].lo==0x0007000500030001ULL&&c.gpr[8].hi==0x000f000d000b0009ULL);
    c.pc=0x1028;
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
    auto cop=[&](U32 ft,U32 fs,U32 fd,U32 fn){return (17u<<26)|(16u<<21)|(ft<<16)|(fs<<11)|(fd<<6)|fn;};
    c.fpr[1]=0x3fc00000u;c.fpr[2]=0x40000000u;
    word(m,0x1040,cop(2,1,3,0)); // 1.5 + 2
    word(m,0x1044,cop(2,1,0,0x18)); // accumulator
    word(m,0x1048,cop(2,1,4,2)); // 1.5 * 2
    word(m,0x104c,cop(2,1,5,3)); // 1.5 / 2
    word(m,0x1050,cop(0,1,6,7)); // negate
    word(m,0x1054,0x0000040f); // SYNC variant
    word(m,0x1058,(17u<<26)|(6u<<21)|(31u<<11)); // CTC1 zero
    word(m,0x105c,i(31,0,5,0x300)); // SQ
    word(m,0x1060,i(40,0,7,0x310)); // SB
    for(int n=0;n<9;++n)check(step(c,m).stop==Stop::none);
    check(c.fpr[3]==0x40600000u&&c.fpu_acc==0x40600000u&&c.fpr[4]==0x40400000u);
    check(c.fpr[5]==0x3f400000u&&c.fpr[6]==0xbfc00000u);
    check(m.read32(0x300)==0xffffffffu&&m.read32(0x30c)==0xffffffffu&&m.read8(0x310)==5);
    c.fpr[2]=0;word(m,0x1064,cop(2,1,5,3));
    check(step(c,m).stop==Stop::none&&c.pc==0x1068&&c.fpr[5]==0x7fffffffu&&(c.fcr31&0x10020)==0x10020);
    c.pc=0x1064;
    c.fpr[2]=0x7f800000u;word(m,0x1064,cop(2,1,5,0));
    check(step(c,m).stop==Stop::none&&c.fpr[5]==0x7f800000u);
    c.pc=0x1064;c.fpr[2]=1;check(step(c,m).stop==Stop::none&&c.fpr[5]==0x3fc00000u);
    c.pc=0x1064;word(m,0x1064,i(31,0,5,0x301));check(step(c,m).stop==Stop::unsupported);
    c.pc=0x2000;c.delay=false;c.gpr[1].lo=1;c.gpr[2].lo=2;
    word(m,0x2000,i(20,1,2,2));word(m,0x2004,i(9,0,3,99));word(m,0x2008,r(1,0,3,10));
    check(step(c,m).stop==Stop::none&&c.pc==0x2008&&!c.delay);
    check(step(c,m).stop==Stop::none&&c.gpr[3].lo==1);
    word(m,0x200c,i(21,1,2,2));word(m,0x2010,r(2,1,4,11));word(m,0x2018,i(36,0,5,0x300));
    check(step(c,m).stop==Stop::none&&c.delay);
    check(step(c,m).stop==Stop::none&&c.pc==0x2018&&c.gpr[4].lo==2);
    check(step(c,m).stop==Stop::none&&c.gpr[5].lo==255);
    c.pc=0x2020;c.delay=false;c.gpr[1].lo=~0ULL;
    word(m,0x2020,i(1,1,0,2));word(m,0x2024,i(9,0,2,3));word(m,0x202c,i(1,1,3,2));word(m,0x2030,i(9,0,2,4));
    check(step(c,m).stop==Stop::none&&c.delay);
    check(step(c,m).stop==Stop::none&&c.pc==0x202c&&c.gpr[2].lo==3);
    check(step(c,m).stop==Stop::none&&c.pc==0x2034&&!c.delay&&c.gpr[2].lo==3);
    c.pc=0x2040;c.delay=false;c.gpr[1]={0x1234,0xabcd};
    word(m,0x2040,r(0,1,2,0x38)|(8u<<6));
    word(m,0x2044,(28u<<26)|(1u<<16)|(3u<<11)|(27u<<6)|0x29);
    word(m,0x2048,(28u<<26)|(3u<<21)|(3u<<16)|(4u<<11)|(14u<<6)|9u);
    word(m,0x204c,i(31,0,4,0x400));
    word(m,0x2050,i(30,0,5,0x400));
    check(step(c,m).stop==Stop::none&&c.gpr[2].lo==0x123400);
    check(step(c,m).stop==Stop::none&&c.gpr[3].lo==0x1234123412341234ULL&&c.gpr[3].hi==0xabcdabcdabcdabcdULL);
    check(step(c,m).stop==Stop::none&&c.gpr[4].lo==c.gpr[3].lo&&c.gpr[4].hi==c.gpr[3].lo);
    check(step(c,m).stop==Stop::none);
    check(step(c,m).stop==Stop::none&&c.gpr[5].lo==c.gpr[4].lo&&c.gpr[5].hi==c.gpr[4].hi);
    c.pc=0x2060;c.delay=false;c.gpr[1].lo=68;c.gpr[2].lo=0x8000000000000000ULL;
    word(m,0x2060,r(1,2,3,0x16));word(m,0x2064,r(1,2,4,0x17));word(m,0x2068,r(1,3,5,0x14));
    check(step(c,m).stop==Stop::none&&c.gpr[3].lo==0x0800000000000000ULL);
    check(step(c,m).stop==Stop::none&&c.gpr[4].lo==0xf800000000000000ULL);
    check(step(c,m).stop==Stop::none&&c.gpr[5].lo==c.gpr[2].lo);
    c.pc=0x2080;c.delay=false;c.gpr[1].lo=~1ULL;c.gpr[2].lo=3;
    word(m,0x2080,r(1,2,3,0x18));word(m,0x2084,r(1,2,0,0x1a));
    check(step(c,m).stop==Stop::none&&c.gpr[3].lo==~5ULL&&c.hi==~0ULL);
    check(step(c,m).stop==Stop::none&&c.lo==0&&c.hi==~1ULL);
    c.gpr[1].lo=0x80000000u;c.gpr[2].lo=~0ULL;
    word(m,0x2088,r(1,2,0,0x1a));
    check(step(c,m).stop==Stop::none&&c.lo==0xffffffff80000000ULL&&c.hi==0);
    c.gpr[1].lo=0x8001;
    word(m,0x208c,i(41,0,1,0x500));word(m,0x2090,i(33,0,2,0x500));word(m,0x2094,i(37,0,3,0x500));
    check(step(c,m).stop==Stop::none);check(step(c,m).stop==Stop::none&&c.gpr[2].lo==0xffffffffffff8001ULL);
    check(step(c,m).stop==Stop::none&&c.gpr[3].lo==0x8001);
    c.fpr[4]=0x3f800000;word(m,0x2098,i(57,0,4,0x504));word(m,0x209c,i(49,0,5,0x504));
    check(step(c,m).stop==Stop::none);check(step(c,m).stop==Stop::none&&c.fpr[5]==0x3f800000);
    c.pc=0x20c0;c.delay=false;c.gpr[1].lo=0x601;c.gpr[2].lo=0x0123456789abcdefULL;
    word(m,0x20c0,i(44,1,2,7));word(m,0x20c4,i(45,1,2,0));
    word(m,0x20c8,i(26,1,3,7));word(m,0x20cc,i(27,1,3,0));
    for(unsigned n=0;n<4;++n)check(step(c,m).stop==Stop::none);
    check(c.gpr[3].lo==c.gpr[2].lo&&m.read8(0x600)==0&&m.read8(0x609)==0);
    c.gpr[2].lo=0x87654321u;word(m,0x20d0,i(42,1,2,3));word(m,0x20d4,i(46,1,2,0));
    word(m,0x20d8,i(34,1,4,3));word(m,0x20dc,i(38,1,4,0));
    for(unsigned n=0;n<4;++n)check(step(c,m).stop==Stop::none);
    check(c.gpr[4].lo==0xffffffff87654321ULL);
    c.gpr[2].lo=0x202;word(m,0x20e0,(18u<<26)|(6u<<21)|(2u<<16)|(28u<<11));
    word(m,0x20e4,(18u<<26)|(2u<<21)|(3u<<16)|(28u<<11));
    check(step(c,m).stop==Stop::none);check(step(c,m).stop==Stop::none&&c.gpr[3].lo==0);
    c.pc=0x2100;c.delay=false;c.gpr[1]={0x0080ff0102030405ULL,0x1122334455667788ULL};c.gpr[2]={0x0101010101010101ULL,0x0101010101010101ULL};
    word(m,0x2100,(28u<<26)|(1u<<21)|(2u<<16)|(3u<<11)|(9u<<6)|8u);
    check(step(c,m).stop==Stop::none&&c.gpr[3].lo==0xff7ffe0001020304ULL&&c.gpr[3].hi==0x1021324354657687ULL);
    word(m,0x2104,(28u<<26)|(1u<<21)|(2u<<16)|(4u<<11)|(18u<<6)|9u);
    check(step(c,m).stop==Stop::none&&c.gpr[4].lo==0x0000010100010001ULL&&c.gpr[4].hi==0x0100010001000100ULL);
    c.pc=0x2120;c.delay=false;c.gpr[1]={0x00000000ffffffffULL,0x80000000ffffffffULL};c.gpr[2]={0x0000000100000001ULL,0x0000000100000001ULL};
    word(m,0x2120,(28u<<26)|(1u<<21)|(2u<<16)|(3u<<11)|(1u<<6)|8u);
    check(step(c,m).stop==Stop::none&&c.gpr[3].lo==0xfffffffffffffffeULL&&c.gpr[3].hi==0x7ffffffffffffffeULL);
    c.pc=0x2140;c.delay=false;c.fpr[1]=0xfffffffd;word(m,0x2140,(17u<<26)|(20u<<21)|(1u<<11)|(2u<<6)|0x20);
    word(m,0x2144,cop(0,2,3,0x24));word(m,0x2148,cop(2,2,0,0x32));word(m,0x214c,i(17,8,1,2));word(m,0x2150,0);
    check(step(c,m).stop==Stop::none&&c.fpr[2]==0xc0400000u);
    check(step(c,m).stop==Stop::none&&c.fpr[3]==0xfffffffd);
    check(step(c,m).stop==Stop::none&&(c.fcr31&(1u<<23)));
    check(step(c,m).stop==Stop::none&&c.delay);check(step(c,m).stop==Stop::none&&c.pc==0x2158);
    c.fpr[1]=0x3f800000;c.fpr[2]=0x40400000;word(m,0x2158,cop(2,1,3,3));
    check(step(c,m).stop==Stop::none&&c.fpr[3]==0x3eaaaaaa);
    c.cop0_taglo=0x1234;word(m,0x215c,i(47,0,0x10,0));word(m,0x2160,(16u<<26)|(2u<<16)|(28u<<11));
    check(step(c,m).stop==Stop::none&&c.cop0_taglo==0);check(step(c,m).stop==Stop::none&&c.gpr[2].lo==0);
    c.pc=0x2180;c.gpr[1].lo=0xfffffffffffffff9ULL;c.gpr[2].lo=3;c.lo=123;c.hi=456;
    word(m,0x2180,(28u<<26)|(1u<<21)|(2u<<16)|0x1a);word(m,0x2184,(28u<<26)|(1u<<21)|(2u<<16)|0x1b);
    check(step(c,m).stop==Stop::none&&c.lo1==0xfffffffffffffffeULL&&c.hi1==~0ULL&&c.lo==123&&c.hi==456);
    check(step(c,m).stop==Stop::none&&c.lo1==0x55555553&&c.hi1==0);
    c.gpr[2].lo=0;word(m,0x2188,(28u<<26)|(1u<<21)|(2u<<16)|0x1a);check(step(c,m).stop==Stop::none&&c.lo1==1&&c.hi1==0xfffffffffffffff9ULL);
    c.pc=0x21c0;c.delay=false;c.fpr[2]=0x40800000;word(m,0x21c0,cop(2,0,3,4));
    check(step(c,m).stop==Stop::none&&c.fpr[3]==0x40000000);
    c.fpr[2]=0xbf800000;word(m,0x21c4,cop(2,0,3,4));check(step(c,m).stop==Stop::none&&c.fpr[3]==0x3f800000&&(c.fcr31&0x20040)==0x20040);
    c.pc=0x2200;c.fpr[1]=0xbf800000;c.fpr[2]=0x40000000;
    word(m,0x2200,cop(2,1,3,0x28));word(m,0x2204,cop(2,1,4,0x29));
    check(step(c,m).stop==Stop::none&&c.fpr[3]==0x40000000);
    check(step(c,m).stop==Stop::none&&c.fpr[4]==0xbf800000);
    c.fpr[2]=0x9a400000;word(m,0x2208,cop(2,2,3,2));
    check(step(c,m).stop==Stop::none&&c.fpr[3]==0);
    c.pc=0x2240;c.gpr[1].lo=0x10000;
    for(unsigned j=0;j<4;++j)word(m,0x10000+4*j,0x40000000);
    word(m,0x2240,i(54,1,5,0));word(m,0x2244,i(54,1,1,0));
    word(m,0x2248,0x4bc129bc); // VMULAx.xyz ACC, vf5, vf1
    word(m,0x224c,(18u<<26)|(30u<<21)|(1u<<16)|(5u<<11)|(9u<<6)|8u);
    word(m,0x2250,i(62,1,9,16));
    for(unsigned j=0;j<5;++j)check(step(c,m).stop==Stop::none);
    check(m.read32(0x10010)==0x41000000&&m.read32(0x10018)==0x41000000&&m.read32(0x1001c)==0);
    c.gpr[7]={0x1234567890abcdefULL,0x1122334455667788ULL};
    word(m,0x2254,(18u<<26)|(5u<<21)|(7u<<16)|(3u<<11));word(m,0x2258,(18u<<26)|(1u<<21)|(8u<<16)|(3u<<11));
    check(step(c,m).stop==Stop::none&&step(c,m).stop==Stop::none&&c.gpr[7].lo==c.gpr[8].lo&&c.gpr[7].hi==c.gpr[8].hi);
    c.fpu_acc=0x3f800000;c.fpr[1]=0x40000000;c.fpr[2]=0x40400000;
    word(m,0x225c,cop(2,1,3,0x1c));check(step(c,m).stop==Stop::none&&c.fpr[3]==0x40e00000);
    // EE DIV.S special values and current/sticky flags, independent of host IEEE.
    c.pc=0x2260;c.fpr[1]=0x80000000;c.fpr[2]=1;c.fcr31=0;
    word(m,0x2260,cop(2,1,3,3));check(step(c,m).stop==Stop::none&&c.fpr[3]==0xffffffffu&&(c.fcr31&0x20040)==0x20040);
    c.fpr[1]=0x7f800000;c.fpr[2]=0x40000000;word(m,0x2264,cop(2,1,3,3));check(step(c,m).stop==Stop::none&&c.fpr[3]==0x7f000000&&(c.fcr31&0x3c000)==0&&(c.fcr31&0x40));
    c.fpr[1]=0x00800000;c.fpr[2]=0x40000000;word(m,0x2268,cop(2,1,3,3));check(step(c,m).stop==Stop::none&&c.fpr[3]==0&&(c.fcr31&0x4008)==0x4008);
    c.fpr[1]=0x7fffffff;c.fpr[2]=0x3f000000;word(m,0x226c,cop(2,1,3,3));check(step(c,m).stop==Stop::none&&c.fpr[3]==0x7fffffffu&&(c.fcr31&0x8010)==0x8010);
    c.pc=0x2270;c.fpr[2]=0x7f800000;word(m,0x2270,cop(2,0,3,4));check(step(c,m).stop==Stop::none&&c.fpr[3]==0x5f800000);
    c.fpr[2]=0x7fffffff;c.fpr[1]=0x3f800000;word(m,0x2274,cop(2,1,3,0x28));check(step(c,m).stop==Stop::none&&c.fpr[3]==0x7fffffff);
    word(m,0x2278,cop(0,2,3,0x24));check(step(c,m).stop==Stop::none&&c.fpr[3]==0x7fffffff);
    // ADDI sign-extension, branch delay execution and no writeback on overflow.
    c.pc=0x2280;c.delay=false;c.gpr[5]={0x7ffffffe,0x12345678};
    word(m,0x2280,i(8,5,5,1));word(m,0x2284,i(8,5,5,1));
    check(step(c,m).stop==Stop::none&&c.gpr[5].lo==0x7fffffff&&c.gpr[5].hi==0x12345678);
    check(step(c,m).stop==Stop::unsupported&&c.pc==0x2284&&c.gpr[5].lo==0x7fffffff);
    c.pc=0x2288;c.gpr[5].lo=0;word(m,0x2288,0x10000002);word(m,0x228c,i(8,5,5,0xffff));
    check(step(c,m).stop==Stop::none&&c.delay);check(step(c,m).stop==Stop::none&&c.pc==0x2294&&c.gpr[5].lo==~0ULL);
    std::cout<<"EE CPU checks passed\n";
}

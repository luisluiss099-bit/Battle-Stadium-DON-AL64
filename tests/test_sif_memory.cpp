#include "sif_memory.hpp"
#include <stdexcept>
#include <iostream>
using namespace al64;
void check(bool b){if(!b)throw std::runtime_error("SIF memory check failed");}
int main(){
    EeMemory ee;SifMemory sif;
    std::uint8_t data[]={1,2,3,4,5};
    ee.write(0x1000,data,5);
    check(sif.transfer(ee,SifDirection::ee_to_iop,{0x1000,0x200,5}));
    check(sif.read_iop(0x200)==1&&sif.read_iop(0x204)==5);
    check(sif.transfer(ee,SifDirection::iop_to_ee,{0x3000,0x200,5}));
    for(unsigned i=0;i<5;++i)check(ee.read8(0x3000+i)==data[i]);
    check(!sif.transfer(ee,SifDirection::ee_to_iop,{0xffffffffu,0x200,5}));
    check(!sif.transfer(ee,SifDirection::ee_to_iop,{0x1000,0x1fffff,5}));
    check(!sif.transfer(ee,SifDirection::iop_to_ee,{0x1ffffff,0x200,5}));
    check(!sif.transfer(ee,SifDirection::iop_to_ee,{0x3000,0x200,0}));
    check(sif.read_iop(0x200)==1&&sif.read_iop(0x1fffff)==0&&ee.read8(0x1ffffff)==0);
    check(sif.transfer(ee,SifDirection::ee_to_iop,{0x1000,0x1ffffb,5}));
    check(sif.read_iop(0x1fffff)==5);
    std::cout<<"SIF memory checks passed\n";
}

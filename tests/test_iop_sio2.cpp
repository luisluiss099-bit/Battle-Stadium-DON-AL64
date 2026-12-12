#include "iop_sio2.hpp"
#include <iostream>
using namespace al64;
void check(bool ok){if(!ok)throw std::runtime_error("SIO2 check failed");}
int main(){
    IopSio2 s;
    s.write(0x1f808200,(3u<<8)|(3u<<18)|0x40u,4);
    s.write(0x1f808260,0x21,1);s.write(0x1f808260,0x12,1);s.write(0x1f808260,0,1);
    s.write(0x1f808268,0x201,4);
    check(s.pending_irq()&&s.read(0x1f80826c,4)==0x1d100&&s.read(0x1f808274,4)==0x30000);
    for(unsigned i=0;i<3;++i)check(s.read(0x1f808264,1)==0xff);
    check(s.read(0x1f808274,4)==0);s.write(0x1f808280,3,4);check(!s.pending_irq());
    bool bad=false;try{s.read(0x1f808264,1);}catch(const std::out_of_range&){bad=true;}check(bad);
    s.write(0x1f808200,(1u<<8)|(1u<<18)|0x10,4);s.write(0x1f808260,0,1);
    bad=false;try{s.write(0x1f808268,1,4);}catch(const std::out_of_range&){bad=true;}check(bad&&!s.pending_irq());
    s.write(0x1f808268,0xc,4);check(s.read(0x1f808274,4)==0);
    std::cout<<"SIO2 disconnected PIO, IRQ and bounds passed\n";
}

#include "sif_memory.hpp"
namespace al64 {
bool SifMemory::transfer(EeMemory& ee,SifDirection direction,SifRange r){
    if(!r.length||std::uint64_t(r.ee)+r.length>ee_ram_size||
       std::uint64_t(r.iop)+r.length>iop_ram_size)return false;
    switch(direction){
    case SifDirection::ee_to_iop:
        for(std::uint32_t i=0;i<r.length;++i)iop_[r.iop+i]=ee.read8(r.ee+i);
        return true;
    case SifDirection::iop_to_ee:
        ee.write(r.ee,iop_.data()+r.iop,r.length);
        return true;
    }
    return false;
}
}

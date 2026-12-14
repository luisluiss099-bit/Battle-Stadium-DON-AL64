#pragma once
#include <cstdint>
#include <map>
#include <vector>
#include <algorithm>
namespace al64 {
using IopAllocations=std::map<std::uint32_t,std::uint32_t>;
// Shared non-overlapping guest/host allocation map, including reserved modules and stacks.
inline std::uint32_t iop_allocate(IopAllocations& allocations,std::vector<std::uint8_t>& ram,
    std::uint32_t size,std::uint32_t mode,std::uint32_t requested,std::uint32_t align=16){
    using U=std::uint32_t;using Q=std::uint64_t;
    constexpr U low=0x10000,high=0x200000;
    if(ram.size()!=high||!size||size>high-low||mode>2)return 0;
    auto up=[&](U v){return (v+align-1)&~(align-1);};
    size=up(size);U addr=low;
    if(mode==0){for(const auto& [base,len]:allocations){if(Q(addr)+size<=base)break;addr=up(base+len);}}
    else if(mode==1){U top=high;for(auto it=allocations.rbegin();it!=allocations.rend();++it){
        if(top>=size&&((top-size)&~(align-1))>=it->first+it->second)break;top=it->first;
    }if(top<low+size)return 0;addr=(top-size)&~(align-1);}
    else{addr=requested;if(addr&(align-1))return 0;}
    if(addr<low||Q(addr)+size>high)return 0;
    for(const auto& [base,len]:allocations)if(Q(addr)<Q(base)+len&&Q(base)<Q(addr)+size)return 0;
    allocations.emplace(addr,size);std::fill_n(ram.begin()+addr,size,0);return addr;
}
}

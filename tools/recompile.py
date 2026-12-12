#!/usr/bin/env python3
"""Independent, intentionally limited R5900 straight-line translator. No game data included."""
import argparse, struct, pathlib, json

def elf_entry(data):
    if len(data)<52 or data[:7]!=b'\x7fELF\x01\x01\x01' or struct.unpack_from('<HH',data,16)!=(2,8):
        raise ValueError('Expected executable ELF32 little-endian MIPS')
    entry,phoff=struct.unpack_from('<II',data,24)
    entsize,num=struct.unpack_from('<HH',data,42)
    if entsize<32 or phoff+entsize*num>len(data): raise ValueError('Invalid program headers')
    for i in range(num):
        typ,off,va,pa,fs,ms,flags,align=struct.unpack_from('<8I',data,phoff+i*entsize)
        if typ==1 and flags&1 and va<=entry<va+fs and fs<=ms and off+fs<=len(data):
            start=off+entry-va
            if entry%4 or start%4: raise ValueError('Unaligned entry')
            return entry,data[start:off+fs]
    raise ValueError('No executable entry segment')

PREAMBLE='''// Generated locally from the user's executable; do not distribute.
using U32 = unsigned int;
using U64 = unsigned long long;
static_assert(sizeof(U32)==4 && sizeof(U64)==8);
struct alignas(16) Reg { U32 w[4]; };
struct State { Reg gpr[32]; U64 hi,lo,hi1,lo1; U32 pc; };
static U64 low64(const Reg& r) { return U64(r.w[0]) | (U64(r.w[1])<<32); }
static U32 satadd(U32 a,U32 b) { U64 x=U64(a)+b; return x>0xffffffffULL?0xffffffffU:U32(x); }
extern "C" void entry_block(State* s) {
  s->gpr[0] = {};
'''
def translate(w):
    op=w>>26; rs=(w>>21)&31; rt=(w>>16)&31; rd=(w>>11)&31; sa=(w>>6)&31; fn=w&63
    if op==0x1c and fn==0x28 and sa==0x10: # PADDUW
        return 'PADDUW', (f'  for(unsigned i=0;i<4;++i) s->gpr[{rd}].w[i]=satadd(s->gpr[{rs}].w[i],s->gpr[{rt}].w[i]);' if rd else '  // write to zero ignored')
    if op in (0,0x1c) and fn in (0x11,0x13) and (w&0x001fffc0)==0:
        dest=('hi' if fn==0x11 else 'lo')+('1' if op else '')
        return ('MT'+dest.upper()),f'  s->{dest}=low64(s->gpr[{rs}]);'
    if w==0:return 'NOP','  // NOP'
    return None

def generate(data,limit=256):
    if not 1<=limit<=4096:raise ValueError('Invalid instruction limit')
    entry,code=elf_entry(data); lines=[PREAMBLE]; counts={}; n=0
    for (w,) in struct.iter_unpack('<I',code[:min(len(code)//4,limit)*4]):
        r=translate(w)
        if r is None:break
        name,line=r;counts[name]=counts.get(name,0)+1;lines.append(line);n+=1
    end=entry+4*n
    lines += [f'  s->pc = 0x{end:08x}U;', '}']
    nextword=struct.unpack_from('<I',code,n*4)[0] if n*4+4<=len(code) else None
    return '\n'.join(lines)+'\n',{'entry':hex(entry),'translated_instructions':n,'counts':counts,'next_pc':hex(end),'next_word':hex(nextword) if nextword is not None else None,'stop_reason':'limit' if n==limit else ('end' if nextword is None else 'unsupported instruction')}

def main():
    p=argparse.ArgumentParser();p.add_argument('elf',type=pathlib.Path);p.add_argument('output',type=pathlib.Path);p.add_argument('--limit',type=int,default=256);a=p.parse_args()
    src,report=generate(a.elf.read_bytes(),a.limit);a.output.write_text(src);print(json.dumps(report,indent=2))
if __name__=='__main__':main()

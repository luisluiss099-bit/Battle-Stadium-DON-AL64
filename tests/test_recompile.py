import pathlib,sys,struct,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from recompile import generate,translate

def elf(words):
    b=bytearray(0x80);b[:7]=b'\x7fELF\x01\x01\x01';struct.pack_into('<HHIIIIIHHHHHH',b,16,2,8,1,0x1000,52,0,0,52,32,1,0,0,0)
    struct.pack_into('<8I',b,52,1,0x80,0x1000,0x1000,len(words)*4,len(words)*4,5,4)
    return b+struct.pack('<'+'I'*len(words),*words)
class Tests(unittest.TestCase):
    def test_padduw(self):
        w=(0x1c<<26)|(2<<21)|(3<<16)|(4<<11)|(16<<6)|0x28
        name,line=translate(w);self.assertEqual(name,'PADDUW');self.assertIn('satadd(s->gpr[2].w[i],s->gpr[3].w[i])',line)
    def test_special(self):
        self.assertEqual(translate((3<<21)|0x11),('MTHI','  s->hi=low64(s->gpr[3]);'))
    def test_stop(self):
        _,r=generate(elf([0,0xffffffff,0]));self.assertEqual(r['translated_instructions'],1);self.assertEqual(r['next_pc'],'0x1004')
    def test_invalid(self):
        with self.assertRaises(ValueError):generate(b'bad')
    def test_limit(self):
        _,r=generate(elf([0,0]),1);self.assertEqual(r['stop_reason'],'limit')
if __name__=='__main__':unittest.main()

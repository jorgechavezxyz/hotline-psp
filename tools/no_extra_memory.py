"""no_extra_memory.py EBOOT.PBP...: clears MEMSIZE in a program's description. Tests only (run_ppsspp.sh, SMALL=1): the emulator gives the extra memory of later models to every model that asks, a real PSP-1000 has none to give."""
import struct,sys
for f in sys.argv[1:]:
    b=bytearray(open(f,'rb').read());s=struct.unpack_from('<I',b,8)[0];assert b[s:s+4]==b'\0PSF',f;k,d,n=struct.unpack_from('<3I',b,s+8)
    for i in range(n):
        q=s+20+16*i;a,_,_,_,o=struct.unpack_from('<HHIII',b,q);e=b.index(0,s+k+a)
        if b[s+k+a:e]==b'MEMSIZE' and struct.unpack_from('<I',b,s+d+o)[0]:struct.pack_into('<I',b,s+d+o,0);open(f,'wb').write(b)

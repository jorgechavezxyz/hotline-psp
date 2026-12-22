"""pack_prx.py in.prx out.prx: the program gzipped inside a "~PSP" header, as psp-packer writes it for programs started from the memory stick. Needs custom firmware (as any homebrew does): it recognises the tag at 0x130 and unpacks instead of decrypting.
Fields as in Dark_AleX's psp-packer; ARK-4's core/systemctrl/src/cryptography.c lists the tags."""
import gzip,hashlib,struct,sys
def pack(e):
    e=bytearray(e);assert e[:4]==b'\x7fELF'
    entry,ph,sh=struct.unpack_from('<3I',e,0x18);phn,_,shn,names=struct.unpack_from('<4H',e,0x2c)
    S=[struct.unpack_from('<8I',e,ph+32*i) for i in range(min(phn,2))];info=S[0][3]&0x7fffffff      # p_type offset vaddr paddr filesz memsz flags align; the first one's paddr is where the module info is
    struct.pack_into('<H',e,info,0x200)                                                            # memory stick program
    sec=[struct.unpack_from('<10I',e,sh+40*i) for i in range(shn)];N=sec[names][4];bss=[s[5] for s in sec if e[N+s[0]:N+s[0]+5]==b'.bss\0'];assert len(bss)==1
    z=gzip.compress(bytes(e),9,mtime=0);h=bytearray(0x150);put=lambda at,f,*v:struct.pack_into('<'+f,h,at,*v)
    h[:4]=b'~PSP';put(4,'2H',0x200,1);h[8:0x26]=e[info+2:info+32];put(0x26,'2B',1,len(S));put(0x28,'5I',len(e),len(z)+0x150,entry,S[0][3],bss[0])
    for i,s in enumerate(S):put(0x3c+2*i,'H',s[7]&0xffff);put(0x44+4*i,'I',s[2]);put(0x54+4*i,'I',s[5])
    put(0x7c,'I',0x0d);put(0xb0,'2I',len(z),0x80);put(0xd0,'I',0xadf305f0);put(0x130,'I',0x7316308c)
    key=b''.join(hashlib.sha256(z+bytes([i])).digest() for i in range(4))                           # psp-packer: random bytes. These stay the same for the same program
    h[0x80:0xb0]=key[:48];h[0xc0:0xd0]=key[48:64];h[0x12c:0x130]=key[64:68];h[0x134:0x150]=key[68:96]
    return bytes(h)+z
if __name__=='__main__':
    a=open(sys.argv[1],'rb').read();b=pack(a);open(sys.argv[2],'wb').write(b);print('program %.2f MB, packed %.2f MB'%(len(a)/1e6,len(b)/1e6))

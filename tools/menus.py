#!/usr/bin/env python3
# menus.py OUT.hmr PART...: a recording for the timings of tools/pspmodel (its checksums are not valid). Parts: ROOM:STEPS go to that room and stay there; pause: pause, move in the menu and go on; @FILE:STEPS the first steps of another recording.
# Prints the step where each part begins.
import struct,sys
def read(f):
    d=open(f,'rb').read(); n=struct.unpack('<i',d[4:8])[0]; at=8; o=[]
    for s in range(1,n+1):
        h=struct.unpack_from('<hhBBh',d,at); at+=8; k=d[at:at+h[3]]; at+=h[3]+(4 if s%60==0 else 0); o.append((h[0],h[1],h[2],k,h[4]))
    return o
def write(f,o):
    d=bytearray(b'HMR1'+struct.pack('<i',len(o)))
    for s,(x,y,b,k,r) in enumerate(o,1):
        d+=struct.pack('<hhBBh',x,y,b,len(k),r)+bytes(k)
        if s%60==0: d+=bytes(4)
    open(f,'wb').write(d)
if __name__=='__main__':
    o=[];x,y=300,150
    def go(n,k=(),r=-1,name=None):
        if name: print('%d:%s'%(len(o)+1,name),end=' ')
        for i in range(n): o.append((x,y,0,bytes(k) if not i else b'',r if not i else -1))
    for a in sys.argv[2:]:
        if a[0]=='@': f,n=a[1:].rsplit(':',1); o+=read(f)[:int(n)]; x,y=o[-1][:2]; go(4)
        elif a=='pause': go(40,[27],name='pause'); go(10,[83]); go(10,[87]); go(60,[27],name='go on')
        else: r,n=map(int,a.split(':')); go(n,r=r,name='room%d'%r)
    write(sys.argv[1],o); print(len(o),'steps')

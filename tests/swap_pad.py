"""swap_pad.py in.txt out.txt: stick and D-pad of a button script changed over. Played with LAYOUT=dpad it must go exactly like the first one with LAYOUT=modern"""
import sys
U,R,D,L=0x10,0x20,0x40,0x80
T=[(int(a),int(b),int(k,16),int(x),int(y)) for a,b,k,x,y in(l.split() for l in open(sys.argv[1]))];E=sorted({t for q in T for t in q[:2]});out=[]
for a,b in zip(E,E[1:]):
    k,x,y=0,128,128
    for q in T:
        if q[0]<=a<q[1]:k|=q[2];x,y=q[3:]                      # as psp_main.cpp reads overlapping lines
    d=k&(U|R|D|L);assert d in(0,U,R,D,L),'two D-pad directions at once';k&=~(U|R|D|L)
    if x>200:k|=R
    if x<56:k|=L
    if y>200:k|=D
    if y<56:k|=U
    if k or d:out.append('%d %d %x %d %d'%(a,b,k,{R:255,L:0}.get(d,128),{D:255,U:0}.get(d,128)))
open(sys.argv[2],'w').write('\n'.join(out+['%d %d 0 128 128'%(E[-2],E[-1]),'0 0 0 0 0'])+'\n')

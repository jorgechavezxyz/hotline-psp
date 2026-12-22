# time in refreshes (16.68 ms). paint step: CPU, then wait for the next refresh. skipped step: CPU, wait only if ahead
import re,math
new=open('runtime/psp_main.cpp').read();assert 'row <= tryAt' in new
def sim(paint,skip,spikes,n,fix):
    t=0.0;due=0;painted=True;row=0;tryAt=2;clean=0;sk=0;last=0
    for k in range(n):
        v=int(t);
        if v-due>4:due=v
        late=v-due>=1
        if not fix:p=(not painted) or not late
        elif not painted or not late:
            if painted:row=0
            p=True;clean+=1
            if clean>20:tryAt=2
        else:
            clean=0;row+=1
            if row<=tryAt:p=False
            else:due=v;row=0;tryAt=min(tryAt*4,256);p=True
        painted=p;sk+=not p;c=(paint if p else skip)+(25 if k in spikes else 0);t+=c/16.68
        if p:t=math.floor(t)+1
        due+=1
        if not p and t<due:t=float(due)
    return sk,t/n
for name,a in (('lower floor, one late step',(13.5,8.5,{50})),('lower floor, a late step each 100',(13.5,8.5,set(range(50,2000,100)))),('too slow to paint every step',(19,8,set()))):
    for f in(0,1):s,sp=sim(*a,2000,f);print(f"{name}: {'new' if f else 'old'} skipped {s} of 2000, game speed {100/sp:.1f}%")

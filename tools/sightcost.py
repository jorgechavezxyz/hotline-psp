"""Count collision tests for one enemy sight check, original method vs a wall grid, on real rooms.
Models scrCollisionLineExt (3 px steps, three place_meeting calls, no early out) with bounding boxes only."""
import sys,glob,os,math,xml.etree.ElementTree as ET
G=sys.argv[1];O={};S={}
for p in glob.glob(G+'/objects/*.gmx'):
    r=ET.parse(p).getroot();O[os.path.basename(p)[:-11]]=(r.findtext('spriteName'),r.findtext('parentName'))
for p in glob.glob(G+'/sprites/*.gmx'):
    r=ET.parse(p).getroot();S[os.path.basename(p)[:-11]]=[int(r.findtext(k)) for k in('xorig','yorigin','bbox_left','bbox_right','bbox_top','bbox_bottom','width','height')]
def isa(o,t):
    while o in O:
        if o==t:return 1
        o=O[o][1]
    return 0
print('room / enemies in range / tests per check original / grid cells / view: instances, tiles, max')
tot=[0,0]
for rm in sys.argv[2:]:
    r=ET.parse(G+'/rooms/%s.room.gmx'%rm).getroot();I=[]
    for i in r.iter('instance'):
        o=i.get('objName');s=S.get(O.get(o,('',''))[0]);x,y=float(i.get('x')),float(i.get('y'))
        I.append((o,x,y,s))
    pl=[i for i in I if isa(i[0],'objPlayer')] ;en=[i for i in I if any(isa(i[0],k) for k in('objEnemy','objEnemyIdle','objEnemyFat','objDog','objEnemyPatrol','objEnemyMelee')) or i[0].startswith('objEnemy')]
    sets=[sum(isa(i[0],t) for i in I) for t in('objSolid','objDoorV','objWallSoftH','objGlassPanelH','objGlassPanelV','objFurniture')]
    a=b=n=0;P=[(e[1],e[2]) for e in en]
    for e in en:
        for px,py in P:
            d=math.hypot(px-e[1],py-e[2])
            if 0<d<220:
                k=round(d/3);n+=1;a+=k*sum(sets);b+=(abs(int(px//16)-int(e[1]//16))+abs(int(py//16)-int(e[2]//16))+1)
    W,H=int(r.findtext('width')),int(r.findtext('height'));T=[(int(t.get('x')),int(t.get('y'))) for t in r.iter('tile')];mi=mt=0
    for vx in range(0,max(1,W-479),32):
        for vy in range(0,max(1,H-269),32):
            mi=max(mi,sum(vx-32<i[1]<vx+512 and vy-32<i[2]<vy+302 for i in I));mt=max(mt,sum(vx-16<t[0]<vx+480 and vy-16<t[1]<vy+270 for t in T))
    print('  %-20s enemies %2d  avg tests %7d -> %4.1f cells (%dx)  view max inst %d tiles %d'%(rm,len(en),a/max(n,1),b/max(n,1),a/max(b,1),mi,mt))

"""lifts.py [program]: ride every lift of the hotel-like floors up and down, walking off after each ride as a player would; each ride must end in the other room and stay there"""
import subprocess,sys,re,os,tempfile
H=sys.argv[1] if len(sys.argv)>1 else 'build/hm'; bad=0
for a,b in (('rmPhoneHomEntrance','rmPhoneHomUpstairs'),('rmPhoneHomEntranceBiker','rmPhoneHomUpstairsBiker')):
    for n in (0,1):
        t=['100 goto '+a,'160 clear','170 clear','200 on objElevator %d'%n]
        # ride up takes about 100 steps, the picture fades in, then walk right; down again, walk left
        t+=['330 down D','480 up D','900 info','905 clear','910 clear','920 done','940 on objElevator %d'%n,'1070 down A','1220 up A','1700 info','1710 end']
        p=tempfile.mktemp(); open(p,'w').write('\n'.join(t)+'\n'); o=subprocess.run([H,'data/pack','--fast','--unlock','--trace','--script',p],capture_output=True,text=True); o=o.stdout+o.stderr; os.remove(p)
        r=re.findall(r'now in (\w+)',o); r=r[r.index(a):] if a in r else r; at=re.findall(r'step (?:900|1700) room (\w+)',o); ok=r==[a,b,a] and at==[b,a]; bad+=not ok; print('ok  ' if ok else 'BAD ',a,'lift',n,'rooms:',' '.join(r))
print('4 lifts,',bad,'failed'); sys.exit(bad>0)

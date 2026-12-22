"""Does the translated C++ do exactly what the GML says?  A separate, untyped GML interpreter runs every script and event
from random starting states and must agree with the C++ on every changed variable and every engine call.
usage: equiv.py <gmx project> <gen dir> <test binary> [seeds]"""
import sys,os,struct,zlib,math,ctypes,ctypes.util,subprocess,collections,multiprocessing as mp
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));import gml,project,gml2cpp as g
NUM=[0,1,2,3,-1,0,1,.5,20,100,45.25,-4,100001,100002,7,.1];TXT=['','a','12','x y'];LIMIT=3000;ALEN=12
BASE='x y xprevious yprevious xstart ystart hspeed vspeed speed direction gravity gravity_direction friction depth solid visible persistent sprite_index mask_index image_index image_speed image_xscale image_yscale image_angle image_alpha image_blend path_index path_position path_speed path_scale path_orientation path_endaction'.split()
DEF=dict(gravity_direction=270.,visible=1.,sprite_index=-1.,mask_index=-1.,image_speed=1.,image_xscale=1.,image_yscale=1.,image_alpha=1.,image_blend=16777215.,path_index=-1.,path_scale=1.)
CORE=set(__import__('re').findall(r'^(?:__attribute__\(\(weak\)\) )?(?:float|Str|Var) (\w+)\(',open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../runtime/core.cpp')).read(),8))
def f32(v):
    try:return struct.unpack('f',struct.pack('f',v))[0]
    except OverflowError:return math.copysign(math.inf,v)
def plan(t):                                              # per unit: self object, world objects, constants seen in the code
    P=t.p;out=[]
    oi=lambda n:t.res[n][1]
    for u in P.units:
        seen=set();st=[u];objs=[];nc=[];sc=[]
        while st:
            v=st.pop()
            if v.name in seen:continue
            seen.add(v.name)
            for x in gml.walk(v.ast):
                if x[0]=='num':nc.append(f32(x[1]))
                elif x[0]=='str' and len(x[1])<40:sc.append(x[1])
                elif x[0]=='id' and x[1] in t.res:
                    k,i=t.res[x[1]]
                    if k=='object':objs.append(i)
                    nc.append(float(i))
                elif x[0]=='call' and x[1] in t.S:st.append(t.S[x[1]])
        so=oi(u.obj) if u.obj in P.obj else oi('objPlayerMouse')
        o=list(dict.fromkeys(objs))[:60];nc=list(dict.fromkeys(nc))[:64];sc=[s for s in dict.fromkeys(sc) if '\n' not in s][:32]
        out.append((u,so,o,nc,sc))
    return out
def emit(t,out):
    q=lambda s:'"%s"'%s.replace('\\','\\\\').replace('"','\\"');cr=lambda s:zlib.crc32(s.encode())
    L=['#include "game.h"','#include "../../tests/equiv.h"']
    for n,(r,a,me) in sorted(t.B.items()):
        if n in CORE or n=='external_call' or n+'_' in CORE:continue
        ps=['Instance*','Instance*'] if me else[]
        ps+=[{'F':'float','S':'const Str&','A':'const Str&','V':'const Var&'}[x]+' a%d'%i for i,x in enumerate(a)]
        L.append('%s %s(%s){ call("%s"); %s return ret%s(); }'%(g.CT[r],n,','.join(ps),n,' '.join('arg(a%d);'%i for i in range(len(a))),r))
    L.append('void fields(Instance* i,Visit& v){')
    for k in sorted(k for k in t.T if k[0]=='i'):L.append('  v("%s",%uu,i->%s);'%(k[1],cr(k[1]),t.slot.get(k[1],'v_'+k[1])))
    L+=['  %s'%' '.join('v("%s",%uu,i->%s);'%(b,cr(b),b) for b in BASE),'}','void globals(Visit& v){']
    for k in sorted(k for k in t.T if k[0]=='g'):L.append('  v("g:%s",%uu,G.v_%s);'%(k[1],cr('g:'+k[1]),k[1]))
    for n in sorted(g.GB):L.append('  v("r:%s",%uu,R.%s);'%(n,cr('r:'+n),n))
    for n in sorted(g.GA):L.append('  v.eight("r:%s",%uu,R.%s);'%(n,cr('r:'+n),n))
    L.append('}')
    for n in sorted(g.IFUN):L.append('float InstanceBase::%s(){ return unitF(mix(%uu+(uint32_t)(int)id*977u+seed*7919u)); }'%(n,cr(n)))
    rows=[]
    for i,(u,so,o,nc,sc) in enumerate(plan(t)):
        L.append('static const short o%d[]={%s}; static const float n%d[]={%s}; static const char* const s%d[]={%s};'%(i,','.join(map(str,o+[-1])),i,','.join('%.9g'%x if '.' in '%.9g'%x or 'e' in '%.9g'%x else'%d'%x for x in nc+[0]),i,','.join(map(q,sc+['']))))
        fn={'script':'s','event':'e','room':'rc','inst':'ic'}[u.kind]+'_'+u.name
        if u.kind=='script':b='show("ret",%s(%s));'%(fn,','.join(['a','b']+['init%s(%uu)'%(t.vt(('p',u.name,k)),cr('arg%d'%k)) for k in range(u.nargs)]))
        else:b=fn+'(a,b);'
        rows.append('{"%s",%d,o%d,n%d,%d,s%d,%d,[](Instance* a,Instance* b){%s}},'%(fn,so,i,i,len(nc),i,len(sc),b))
    L+=['const Test TESTS[]={']+rows+['};','const int NTESTS=%d;'%len(rows)];open(out+'/../equiv_gen.cpp','w').write('\n'.join(L)+'\n')
class Brk(Exception):pass
class Cont(Exception):pass
class Exit(Exception):pass
class Limit(Exception):pass
lm=ctypes.CDLL(ctypes.util.find_library('m') or None)
for n in('sinf','cosf','atan2f','sqrtf','fmodf'):getattr(lm,n).restype=ctypes.c_float;getattr(lm,n).argtypes=[ctypes.c_float]*(2 if n in('atan2f','fmodf') else 1)
FM=ctypes.CDLL(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../build/libfmath.dylib'))   # checked on its own by math_check()
for n,a in(('rt_sind',[ctypes.c_float,ctypes.c_int]),('rt_sinr',[ctypes.c_float]),('rt_atan2d',[ctypes.c_float]*2)):getattr(FM,n).restype=ctypes.c_float;getattr(FM,n).argtypes=a
def math_check():
    import random;R=random.Random(1);e=[0,0,0]
    for _ in range(300000):
        d=f32(R.uniform(-720,720));q=R.randint(0,1);e[0]=max(e[0],abs(FM.rt_sind(d,q)-(math.cos if q else math.sin)(math.radians(d))))
        x=f32(R.uniform(-50,50));e[1]=max(e[1],abs(FM.rt_sinr(x)-math.sin(x)))
        y,x=f32(R.uniform(-900,900)),f32(R.uniform(-900,900));e[2]=max(e[2],abs(FM.rt_atan2d(y,x)-math.degrees(math.atan2(y,x))))
    ex=[FM.rt_sind(90.*k,0) for k in range(5)]==[0,1,0,-1,0];ok=e[0]<3e-7 and e[1]<3e-7 and e[2]<4e-5 and ex
    print('Own maths vs exact: worst sine error %.1e, radians %.1e, angle %.1e degrees, quarter turns exact: %s -> %s'%(*e,ex,'OK' if ok else'BAD'));return ok
def mix(h):
    h&=0xffffffff;h^=h>>15;h=h*0x2c1b3c6d&0xffffffff;h^=h>>12;h=h*0x297a2d39&0xffffffff;return h^h>>15
def fmt(v):
    d=float(v)
    if math.isnan(d) or math.isinf(d):return'nan' if d!=d else'inf' if d>0 else'-inf'
    r=round(d);return'%d'%r if r==d else'%.2f'%d
def num(v):
    if isinstance(v,str):
        import re;m=re.match(r'\s*[-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?',v);return f32(float(m[0])) if m else 0.
    return v
def txt(v):return v if isinstance(v,str) else fmt(v)
def I(v):
    v=num(v)
    return 0 if v!=v else max(-2147483648,min(2147483647,int(v) if abs(v)<1e18 else(2147483647 if v>0 else -2147483648)))
def rnd(v):return v if math.isinf(v) or v!=v else float(round(v))
def T(v):return num(v)>.5
def show(v):
    if isinstance(v,str):return'"%s"'%v
    return'nan' if v!=v else'%08x'%struct.unpack('I',struct.pack('f',v+0.))[0]
class Inst:
    def __init__(s,w,obj,x=None,y=None):
        s.id=float(w.nid);w.nid+=1;s.obj=obj;s.fresh=x is not None;s.v={};s.al=[-1.]*12;s.dead=False;s.active=True;s.has=set();s.n=len(w.live)
        s.d=dict(DEF)
        if s.fresh:
            o=w.objdef(obj);s.d.update(x=x,y=y,xprevious=x,yprevious=y,xstart=x,ystart=y,sprite_index=o[0],mask_index=o[1],depth=o[2],solid=o[3],visible=o[4],persistent=o[5])
class World:
    def __init__(w,t,cov):
        w.t=t;w.P=t.p;w.cov=cov;w.oi={n:i for i,n in enumerate(w.P.res['object'])};w.on=w.P.res['object']
        w.isa={}
        for n in w.on:
            for a in w.P.chain(n):w.isa.setdefault(w.oi[a],set()).add(w.oi[n])
    def objdef(w,o):
        q=w.P.obj[w.on[o]];r=lambda n:float(w.t.res[n][1]) if n in w.t.res and w.t.res[n][0]=='sprite' else -1.
        return r(q['sprite']),r(q['mask']),float(q['depth']),float(q['solid']),float(q['visible']),float(q['persistent'])
    # starting values
    def val(w,h,ty):
        if ty=='V':return w.val(h>>1,'S') if h&1 else w.val(h>>1,'F')
        A,B=(TXT,w.sc) if ty=='S' else(NUM,w.nc)
        if B and h&1:return B[(h>>1)%len(B)]
        v=A[(h>>1)%len(A)];return v if ty=='S' else f32(v)
    def start(w,name,ty,n,i=0):return w.val(mix(zlib.crc32(name.encode())+n*977+w.seed*7919+i*131),ty)
    def run(w,pl,seed):
        u,so,objs,w.nc,w.sc=pl;w.seed=seed;w.nid=100001;w.live=[];w.out=[];w.ticks=0;w.calls=0;w.ifs=0;w.rs=0x12345678;w.lists=[];w.G={}
        for o in[so,so]+objs:w.live.append(Inst(w,o))
        a,b=w.live[0],w.live[1];r=None
        try:
            if u.kind=='script':r=w.script(u,[w.start('arg%d'%k,w.t.vt(('p',u.name,k)),0) for k in range(u.nargs)],a,b)
            else:w.unit(u,[],a,b)
        except Limit:w.out.append('limit');r=None
        if r is not None:w.out.append('ret '+show(r))
        def dump(store,pre,n,arr,ty,blank):
            for k in sorted(store):
                nm,v=k,store[k]
                if isinstance(v,dict):
                    L=v['n'];t0=ty(k);old=0 if blank else ALEN if arr(k)==1 else 8
                    if L!=old:w.out.append('%s%s len %d'%(pre,nm,L))
                    for i in sorted(x for x in v if x!='n' and isinstance(x,int)):
                        o=w.zero(t0) if blank or i>=old else w.start(k,t0,n,i)
                        if show(v[i])!=show(o):w.out.append('%s%s[%d] %s'%(pre,nm,i,show(v[i])))
                else:
                    o=(DEF.get(k,0.) if k in BASE else w.zero(ty(k))) if blank else w.start(k,ty(k),n)
                    if show(v)!=show(o):w.out.append('%s%s %s'%(pre,nm,show(v)))
        for i in w.live:
            pre='#%d.'%i.n
            if i.dead:w.out.append(pre+'dead')
            if not i.active:w.out.append(pre+'off')
            for k,v in enumerate(i.al):
                if v!=-1:w.out.append('%salarm[%d] %s'%(pre,k,show(v)))
            s=dict(i.v)
            if i.fresh:
                for k in BASE:s.setdefault(k,i.d.get(k,0.))
            dump(s,pre,i.n+1,lambda k:1,lambda k:'F' if k in BASE else w.t.vt(('i',k)),i.fresh)
        dump(w.G,'',0,lambda k:1 if k[0]=='g' else 8,lambda k:w.t.vt(('g',k[2:])) if k[0]=='g' else g.GB.get(k[2:],'F'),False)
        return w.out
    def zero(w,ty):return'' if ty=='S' else 0.
    def tick(w):
        w.ticks+=1
        if w.ticks>LIMIT:raise Limit
    def script(w,u,args,me,ot):
        ty=w.t.vt(('r',u.name))
        try:
            if False:pass
            r=w.unit(u,args,me,ot)
        except Exit:r=None
        return w.zero(ty) if r is None else r
    def unit(w,u,args,me,ot):
        w.tick();F=dict(u=u,a=args,l={},r=None)
        try:w.st(u.ast,F,me,ot)
        except Exit:pass
        return F['r']
    # instances
    def find(w,t,me,ot):
        t=I(t)
        if t==-1:return me
        if t==-2:return ot
        for i in w.live:
            if not i.dead and i.active and(i.id==t if t>=100000 else t==-3 or t>=0 and i.obj in w.isa.get(t,())):return i
    def group(w,t,me,ot):
        k=I(t)
        if k<0 and k!=-3 or k>=100000:i=w.find(t,me,ot);return[i] if i else[]
        return[i for i in w.live if not i.dead and i.active and(k==-3 or i.obj in w.isa.get(k,()))]
    def loop(w,t,me,ot):
        L=w.group(t,me,ot)
        for i in L:
            if not i.dead and(i.active or len(L)==1):yield i
    def blank(w):
        i=Inst.__new__(Inst);i.id=-4.;i.obj=0;i.fresh=True;i.v={};i.al=[-1.]*12;i.d=dict(DEF);i.n=-1;i.dead=True;i.has=set();return i
    # variables
    def getf(w,i,n):
        if n=='id':return i.id
        if n=='object_index':return float(i.obj)
        if n in g.IFUN:return w.val(mix(zlib.crc32(n.encode())+(int(i.id)&0xffffffff)*977+w.seed*7919),'F')
        if n not in i.v:
            if n in BASE:i.v[n]=i.d.get(n,0.) if i.fresh else w.start(n,'F',i.n+1)
            else:i.v[n]=w.mk('i',n,i.n+1,i.fresh)
        return i.v[n]
    def mk(w,k,n,idx,blank=False,pre=''):
        ty=w.t.vt((k,n))
        if(k,n) in w.t.arr:
            if blank:return{'n':0}
            return dict({j:w.start(pre+n,ty,idx,j) for j in range(ALEN)},n=ALEN)
        return w.zero(ty) if blank else w.start(pre+n,ty,idx)
    def getg(w,n):
        k='g:'+n
        if k not in w.G:w.G[k]=w.mk('g',n,0,False,'g:')
        return w.G[k]
    def getr(w,n):
        k='r:'+n
        if k not in w.G:w.G[k]=dict({j:w.start(k,'F',0,j) for j in range(8)},n=8) if n in g.GA else w.start(k,g.GB[n],0)
        return w.G[k]
    def setb(w,i,n,v):
        v=num(v);b=lambda k:w.getf(i,k)
        def cart():i.v['hspeed']=w.ldx(b('speed'),b('direction'));i.v['vspeed']=w.ldy(b('speed'),b('direction'))
        def polar():
            h,s=b('hspeed'),b('vspeed');i.v['speed']=lm.sqrtf(f32(f32(h*h)+f32(s*s)))
            if i.v['speed']:i.v['direction']=w.pdir(0.,0.,h,s)
        if n=='direction':
            v=lm.fmodf(v,360.);v=f32(v+360) if v<0 else v
        i.v[n]=v
        if n in('speed','direction'):cart()
        elif n in('hspeed','vspeed'):polar()
    def tidy(w,v):n=rnd(v);return n if f32(abs(f32(v-n)))<f32(.0001) else v
    def ldx(w,l,d):return w.tidy(f32(l*FM.rt_sind(d,1)))
    def ldy(w,l,d):return w.tidy(f32(-l*FM.rt_sind(d,0)))
    def pdir(w,a,b,c,d):
        x,y=f32(c-a),f32(d-b)
        if x==0:return 270. if y>0 else 90. if y<0 else 0.
        r=FM.rt_atan2d(-y,x);r=f32(r+360) if r<0 else r;return 0. if r>=360 else r
    def rand(w):
        s=w.rs;s^=s<<13&0xffffffff;s^=s>>17;s^=s<<5&0xffffffff;w.rs=s;return s>>1
    # where a name lives: (container, key, type key)
    def slot(w,e,F,me,ot,write=False):
        k=e[0];u=F['u']
        if k=='id':
            n=e[1]
            if n in u.loc:
                ty=('l',u.name,n)
                if n not in F['l']:F['l'][n]={'n':0} if ty in w.t.arr else w.zero(w.t.vt(ty))
                return F['l'],n,ty
            if n.startswith('argument') and n[8:].isdigit() and u.kind=='script':
                a=int(n[8:]);
                while len(F['a'])<=a:F['a'].append(w.zero(w.t.vt(('p',u.name,len(F['a'])))))
                return F['a'],a,('p',u.name,a)
            if n in w.t.everyg:w.getg(n);return w.G,'g:'+n,('g',n)
            if n in g.GB or n in g.GA:w.getr(n);return w.G,'r:'+n,None
            w.getf(me,n);return me.v,n,('i',n)
        if e[1]==('id','global'):w.getg(e[2]);return w.G,'g:'+e[2],('g',e[2])
    def owner(w,e,F,me,ot):
        if e==('id','self'):return me
        if e==('id','other'):return ot
        return w.find(w.ex(e,F,me,ot),me,ot) or w.blank()
    def aget(w,v,ix,ty):
        i=I(ix[0]) if len(ix)==1 else(I(ix[1]) if I(ix[0])==0 else(I(ix[0]),I(ix[1])))
        return v.get(i,w.zero(ty)) if not isinstance(i,int) or 0<=i<v['n'] else w.zero(ty)
    def ex(w,e,F,me,ot):
        v=w.ex1(e,F,me,ot);return float(v) if isinstance(v,(bool,int)) else v
    def ex1(w,e,F,me,ot):
        k=e[0];X=lambda a:w.ex(a,F,me,ot);t=w.t
        if k=='num':return f32(e[1])
        if k=='str':return e[1]
        if k=='id':
            n=e[1]
            if n in F['u'].loc or n in t.everyg or n.startswith('argument') and n!='argument':
                c,q,ty=w.slot(e,F,me,ot);v=c[q];return w.aget(v,[0.],t.vt(ty)) if isinstance(v,dict) else v
            if n=='self':return me.id
            if n=='other':return ot.id
            if n in g.CONST:return f32(g.CONST[n])
            if n in t.res:return float(t.res[n][1])
            v=w.getr(n) if n in g.GB or n in g.GA else w.getf(me,n)
            return(v[0] if n in g.GA else w.aget(v,[0.],t.vt(('i',n)))) if isinstance(v,dict) else v
        if k=='dot':
            if e[1]==('id','global'):v=w.getg(e[2]);ty=('g',e[2])
            else:v=w.getf(w.owner(e[1],F,me,ot),e[2]);ty=('i',e[2])
            return w.aget(v,[0.],t.vt(ty)) if isinstance(v,dict) else v
        if k=='idx':
            b=e[1]
            if e[3]=='|':return w.blt('ds_list_find_value',[X(b),X(e[2][0])],me,ot)
            if b==('id','argument'):c,q,_=w.slot(('id','argument%d'%e[2][0][1]),F,me,ot);return c[q]
            if b==('id','alarm') or b[0]=='dot' and b[2]=='alarm':
                i=me if b[0]=='id' else w.owner(b[1],F,me,ot);j=I(X(e[2][0]));return i.al[j if 0<=j<12 else 0]
            if b[0]=='id' and b[1] in g.GA:j=I(X(e[2][0]));return w.getr(b[1])[j if 0<=j<8 else 0]
            if b[0]=='dot' and b[1]!=('id','global'):v=w.getf(w.owner(b[1],F,me,ot),b[2]);ty=('i',b[2])
            else:c,q,ty=w.slot(b,F,me,ot);v=c[q]
            return w.aget(v,[X(i) for i in e[2]],t.vt(ty))
        if k=='un':
            if e[1]=='!':return not T(X(e[2]))
            v=num(X(e[2]));return -v if e[1]=='-' else v if e[1]=='+' else float(~I(v))
        if k in('pre','postinc'):
            o=num(X(e[2]));w.put(e[2],f32(o+1),F,me,ot);return o if k=='postinc' else f32(o+1)
        if k=='bin':
            o=e[1];a=X(e[2])
            if o=='&&':return T(a) and T(X(e[3]))
            if o=='||':return T(a) or T(X(e[3]))
            return w.op(o,a,X(e[3]))
        if k=='call':return w.call(e,F,me,ot)
        raise Exception(e)
    def op(w,o,a,b):
        s,q=isinstance(a,str),isinstance(b,str)
        if o=='^^':return T(a)!=T(b)
        if o=='+' and(s or q):return txt(a)+txt(b)
        def same():
            if s!=q:return False
            return a==b if s else a==b or f32(abs(f32(a-b)))<=f32(1e-5)
        if o=='==':return same()
        if o=='!=':return not same()
        if s and q and o in('<','>','<=','>='):return{'<':a<b,'>':a>b,'<=':a<=b,'>=':a>=b}[o]
        a,b=num(a),num(b);E=f32(1e-5)
        if o=='<':return f32(b-a)>E
        if o=='>':return f32(a-b)>E
        if o=='<=':return not f32(a-b)>E
        if o=='>=':return not f32(b-a)>E
        if o=='+':return f32(a+b)
        if o=='-':return f32(a-b)
        if o=='*':return f32(a*b)
        if o in('/','div'):
            v=0. if b==0 else f32(a/b);return v if o=='/' or math.isinf(v) or v!=v else float(math.trunc(v))
        if o=='mod':return 0. if b==0 else lm.fmodf(a,b)
        x,y=I(a),I(b);return f32({'&':lambda:x&y,'|':lambda:x|y,'^':lambda:x^y,'<<':lambda:ctypes.c_int32(x<<(y&31)).value,'>>':lambda:x>>(y&31)}[o]())
    def call(w,e,F,me,ot):
        n=e[1];t=w.t;u=F['u']
        if n=='event_inherited':
            p=w.P.obj[u.obj]['parent'] if u.obj and u.ev else None
            for x in(w.P.chain(p) if p else()):
                if u.ev in w.P.obj[x]['ev']:w.unit(w.P.obj[x]['ev'][u.ev],[],me,ot);break
            return 0.
        if n=='array_length_1d':
            c,q,_=w.slot(e[2][0],F,me,ot);return c[q]['n']
        if n=='variable_local_exists':return e[2][0][1] in me.has
        if n=='external_define':return 0.
        A=[w.ex(a,F,me,ot) for a in(e[2][:t.S[n].nargs] if n in t.S else e[2])]
        if n in t.S:return w.script(t.S[n],A,me,ot)
        if n=='choose':return A[w.rand()%len(A)]
        if n=='external_call':return 0.
        s=t.B[n][1];return w.blt(n,[num(a) if k=='F' else a if k=='V' else txt(a) for a,k in zip(A,s)],me,ot)
    def blt(w,n,A,me,ot):
        if n not in CORE and n+'_' not in CORE:
            w.calls+=1;w.out.append(' '.join([n]+[show(a) for a in A]));r=w.t.B[n][0];return w.val(mix(w.calls*977+w.seed*31337),r)
        a=A[0] if A else None;Z=lambda i:I(A[i])
        def lst(i):return w.lists[int(i)] if 0<=i<len(w.lists) and w.lists[int(i)] is not None else None
        def clamp(v,p,q):return p if v<p else q if v>q else v
        if n=='abs':return abs(a)
        if n in('ceil','floor'):return a if math.isinf(a) or a!=a else float(getattr(math,n)(a))
        if n=='round':return rnd(a)
        if n=='frac':return f32(a-(a if math.isinf(a) else math.trunc(a)))
        if n=='sign':return 1. if a>0 else -1. if a<0 else 0.
        if n=='sin':return FM.rt_sinr(a)
        if n=='sqr':return f32(a*a)
        if n=='sqrt':return 0. if a<0 else lm.sqrtf(a)
        if n=='clamp':return clamp(*A)
        if n=='random':return f32((w.rand()>>7)*2.**-24*a)
        if n=='lengthdir_x':return w.ldx(*A)
        if n=='lengthdir_y':return w.ldy(*A)
        if n=='point_direction':return w.pdir(*A)
        if n=='point_distance':x,y=f32(A[2]-a),f32(A[3]-A[1]);return lm.sqrtf(f32(f32(x*x)+f32(y*y)))
        if n=='merge_color':
            o=0
            for s in(0,8,16):p,q=float(I(a)>>s&255),float(I(A[1])>>s&255);o|=(I(f32(p+f32(f32(q-p)*A[2])))<<s)&0xffffffff
            return f32(ctypes.c_int32(o).value)
        if n=='make_color_hsv':
            h=f32(f32(clamp(a,0.,255.)*6)/255);s=f32(clamp(A[1],0.,255.)/255);v=clamp(A[2],0.,255.);i=int(h);f=f32(h-i);i=0 if i>=6 else i
            p=f32(v*f32(1-s));q=f32(v*f32(1-f32(s*f)));t=f32(v*f32(1-f32(s*f32(1-f))));c=[(v,t,p),(q,v,p),(p,v,t),(p,q,v),(t,p,v),(v,p,q)][i];return float(round(c[0])|round(c[1])<<8|round(c[2])<<16)
        if n=='real':return num(a)
        if n=='string':return a
        if n=='chr':return chr(I(a)&255).split('\0')[0]
        if n=='ord':return float(a.encode('latin1','replace')[0]) if a else 0.
        if n=='string_length':return float(len(a))
        if n=='string_copy':i,c=max(1,Z(1)),Z(2);return'' if i>len(a) or c<=0 else a[i-1:i-1+c]
        if n=='string_count':return float(A[1].count(a)) if a else 0.
        if n=='string_digits':return''.join(c for c in a if c in'0123456789')
        if n=='string_lower':return a.lower()
        if n=='string_upper':return a.upper()
        if n=='string_replace':return a.replace(A[1],A[2],1) if A[1] else a
        if n=='event_perform':w.out.append('event #%d %d %d'%(me.n,Z(0),Z(1)));return 0.
        if n=='instance_create':
            if A[2]<0 or A[2]>=len(w.on):return -4.
            i=Inst(w,I(A[2]),A[0],A[1]);w.live.append(i);w.out.append('event #%d 0 0'%i.n);return i.id
        if n=='instance_destroy':
            if not me.dead:w.out.append('event #%d 1 0'%me.n);me.dead=True
            return 0.
        if n=='instance_exists':return w.find(a,w.nobody,w.nobody) not in(None,w.nobody)
        if n=='instance_number':return float(len([i for i in w.group(a,w.nobody,w.nobody) if i is not w.nobody])) if I(a)>=0 or I(a)==-3 else 0.
        if n=='instance_find':L=w.group(a,None,None) if 0<=I(a)<100000 or I(a)==-3 else[];return L[Z(1)].id if 0<=Z(1)<len(L) else -4.
        if n=='instance_nearest':
            b,r=1e30,-4.
            for i in(w.group(A[2],None,None) if 0<=I(A[2])<100000 or I(A[2])==-3 else[]):
                p,q=f32(w.getf(i,'x')-a),f32(w.getf(i,'y')-A[1]);d=f32(f32(p*p)+f32(q*q))
                if d<f32(b):b,r=d,i.id
            return r
        if n=='instance_activate_all':
            for i in w.live:i.active=True
            return 0.
        if n=='instance_deactivate_all':
            for i in w.live:
                if not(T(a) and i is me):i.active=False
            return 0.
        if n=='instance_deactivate_object':
            for i in w.loop(a,me,ot):i.active=False
            return 0.
        if n=='object_get_parent':q=w.P.obj[w.on[I(a)]]['parent'] if 0<=a<len(w.on) else None;return float(w.oi[q]) if q else -1.
        if n=='motion_add':me.v['hspeed']=f32(w.getf(me,'hspeed')+w.ldx(A[1],a));w.setb(me,'vspeed',f32(w.getf(me,'vspeed')+w.ldy(A[1],a)));return 0.
        if n=='ds_list_create':
            for i,l in enumerate(w.lists):
                if l is None:w.lists[i]=[];return float(i)
            w.lists.append([]);return float(len(w.lists)-1)
        if n.startswith('ds_list_'):
            l=lst(a);q=n[8:]
            if l is None:l=[]
            if q=='destroy':
                if lst(a) is not None:w.lists[int(a)]=None
            elif q=='add':l.append(A[1])
            elif q=='clear':l.clear()
            elif q=='size':return float(len(l))
            elif q=='delete':
                if 0<=A[1]<len(l):del l[Z(1)]
            elif q=='find_value':return l[Z(1)] if 0<=A[1]<len(l) else 0.
            elif q=='shuffle':
                for m in range(len(l),1,-1):j=w.rand()%m;l[m-1],l[j]=l[j],l[m-1]
            elif q=='sort':
                up=T(A[1]);ky=lambda v:(isinstance(v,str),v);l.sort(key=ky,reverse=not up)
            return 0.
        R=w.P.res
        if n=='room_exists':return 0<=a<len(R['room'])
        if n=='sprite_exists':return 0<=a<len(R['sprite'])
        if n in('room_get_name','sprite_get_name','sound_get_name'):L=R[n.split('_')[0]];return L[I(a)] if 0<=a<len(L) else'<undefined>'
        if n=='external_free':return 0.
        raise Exception('interpreter lacks '+n)
    nobody=None
    def put(w,L,v,F,me,ot,op=None,rhs=None):
        """assign; when op is given, combine the old value with rhs"""
        t=w.t
        def new(old):
            if op is None:return v
            x=rhs()
            if op=='+' and(isinstance(old,str) or isinstance(x,str)):return txt(old)+txt(x)
            return float(w.op(op,num(old),num(x)))
        base=L[1] if L[0]=='idx' else L
        if L[0]=='idx' and base==('id','argument'):return w.put(('id','argument%d'%L[2][0][1]),v,F,me,ot,op,rhs)
        n=base[-1];own=base[1] if base[0]=='dot' and base[1]!=('id','global') else None
        islocal=base[0]=='id' and(n in F['u'].loc or n.startswith('argument') or n in t.everyg)
        glob=base[0]=='dot' and own is None
        tg=[me] if own is None or own==('id','self') else[ot] if own==('id','other') else w.loop(w.ex(own,F,me,ot),me,ot)
        for i in tg:
            if own is not None and own[1] not in('self','other') or own is not None and own[0]!='id':w.tick() if False else None
            if islocal or glob or base[0]=='id' and(n in g.GB or n in g.GA):c,q,ty=w.slot(base,F,me,ot)
            elif n in t.res or n in g.CONST:return
            elif n=='alarm':
                j=I(w.ex(L[2][0],F,me,ot));j=j if 0<=j<12 else 0;i.al[j]=num(new(i.al[j]));continue
            elif n in g.IB:
                if n in g.IFUN or n in('id','object_index'):return
                w.setb(i,n,new(w.getf(i,n)));continue
            else:w.getf(i,n);c,q,ty=i.v,n,('i',n);i.has.add(n)
            cur=c[q]
            if ty is None:
                if q=='r:room':v2=num(new(cur));w.out.append('room '+show(v2));continue
                if isinstance(cur,dict):
                    j=I(w.ex(L[2][0],F,me,ot)) if L[0]=='idx' else 0;j=j if 0<=j<8 else 0;cur[j]=num(new(cur[j]))
                else:x=new(cur);c[q]=txt(x) if g.GB[n]=='S' else num(x)
            elif L[0]=='idx':
                ix=[w.ex(a,F,me,ot) for a in L[2]];z=new(w.aget(cur,ix,t.vt(ty)))
                if len(ix)==1 or I(ix[0])==0:
                    j=I(ix[-1])
                    if 0<=j<32000:
                        for m in range(cur['n'],j):cur[m]=w.zero(t.vt(ty))
                        cur['n']=max(cur['n'],j+1);cur[j]=z
                else:cur[(I(ix[0]),I(ix[1]))]=z
            elif isinstance(cur,dict):
                if isinstance(v,dict):c[q]=dict(v)
                else:c[q]={'n':1,0:new(w.aget(cur,[0.],t.vt(ty)))}
            else:c[q]=new(cur)
    def st(w,s,F,me,ot):
        w.cov.add(id(s));k=s[0];X=lambda a:w.ex(a,F,me,ot)
        if k=='block':
            for x in s[1]:w.st(x,F,me,ot)
        elif k=='asg':
            if s[1]=='=':
                E=s[3];v=None
                if E[0] in('id','dot') and s[2][0]!='idx' and w.t.base(F['u'],E) in w.t.arr and w.t.base(F['u'],s[2]) in w.t.arr:
                    if E[0]=='dot' and E[1]!=('id','global'):v=w.getf(w.owner(E[1],F,me,ot),E[2])
                    else:c,q,_=w.slot(E,F,me,ot);v=c[q]
                else:v=X(E)
                w.put(s[2],v,F,me,ot)
            else:w.put(s[2],None,F,me,ot,s[1][0],lambda:X(s[3]))
        elif k in('var','globalvar'):
            for n,e in s[1]:
                if e:w.put(('id',n),X(e),F,me,ot)
        elif k=='call':X(s)
        elif k=='if':
            c=T(X(s[1]));w.ifs+=1
            if w.seed%2 and mix(w.ifs*977+w.seed*104729)%2:c=not c
            if c:w.st(s[2],F,me,ot)
            elif s[3]:w.st(s[3],F,me,ot)
        elif k=='with':
            for i in w.loop(X(s[1]),me,ot):
                w.tick()
                try:w.st(s[2],F,i,me)
                except Cont:pass
                except Brk:break
        elif k in('while','do','repeat','for'):
            if k=='for':w.st(s[1],F,me,ot)
            c=int(rnd(max(-1e9,min(1e9,num(X(s[1])))))) if k=='repeat' else 0
            while 1:
                if k=='while' and not T(X(s[1])) or k=='for' and not T(X(s[2])) or k=='repeat' and c<=0:break
                c-=1;w.tick()
                try:w.st(s[4] if k=='for' else s[1] if k=='do' else s[2],F,me,ot)
                except Cont:pass
                except Brk:break
                if k=='for' and s[3]:w.st(s[3],F,me,ot)
                if k=='do' and T(X(s[2])):break
        elif k=='switch':
            v=X(s[1]);j=None
            for i,(c,_) in enumerate(s[2]):
                if c and w.op('==',v,X(c)):j=i;break
            if j is None:j=next((i for i,(c,_) in enumerate(s[2]) if c is None),None)
            if j is not None:
                try:
                    for _,b in s[2][j:]:
                        for x in b:w.st(x,F,me,ot)
                except Brk:pass
        elif k=='break':raise Brk
        elif k=='continue':raise Cont
        elif k=='exit':raise Exit
        elif k=='return':F['r']=X(s[1]);raise Exit
        else:raise Exception(k)
def work(a):
    lo,hi,seeds,binf=a;w=World(TR,set());bad=[];n=0
    p=subprocess.run([binf,str(lo),str(hi),str(seeds)],capture_output=True);got=p.stdout.decode('utf-8','replace').split('\x1e')
    if p.returncode:bad.append(('CRASH %d-%d'%(lo,hi),0,'exit %d'%p.returncode,p.stderr.decode('utf-8','replace')[-300:]))
    for i in range(lo,hi):
        for s in range(seeds):
            n+=1;c=got[n-1].strip('\n').split('\n') if n-1<len(got) else['(no output)'];
            try:m=w.run(PL[i],s)
            except RecursionError:m=['(recursion)']
            m=[x for l in m for x in l.split('\n')];c=c[1:]
            if sorted_tail(m)!=sorted_tail(c):
                x,y=sorted_tail(m),sorted_tail(c);d=next((j for j,(p1,q1) in enumerate(zip(x,y)) if p1!=q1),min(len(x),len(y)));bad.append((PL[i][0].kind+' '+PL[i][0].name,s,'GML: '+' | '.join(x[d:d+2]),'C++: '+' | '.join(y[d:d+2])))
    return n,bad,{k for k in w.cov}
def sorted_tail(l):                                       # calls in order first, then variables in name order
    a=[x for x in l if not x.startswith(('#','g:','r:'))];return a+sorted(x for x in l if x.startswith(('#','g:','r:')))
def main():
    global TR,PL
    good=math_check()
    sys.setrecursionlimit(20000);P=project.Project(sys.argv[1]);TR=g.Tr(P)
    for u in P.units:TR.unit(u)                           # settles types of never-assigned names, as the translator does
    PL=plan(TR);seeds=int(sys.argv[4]) if len(sys.argv)>4 else 6;N=len(PL);st=60
    with mp.get_context('fork').Pool(int(os.environ.get("JOBS","8"))) as pool:R=pool.map(work,[(i,min(N,i+st),seeds,sys.argv[3]) for i in range(0,N,st)],1)
    bad=[b for r in R for b in r[1]];cov=set().union(*(r[2] for r in R));al={id(x) for u in P.units for x in gml.walk(u.ast) if x[0] in('asg','if','with','while','do','repeat','for','switch','break','continue','exit','return')}
    print('%d runs of %d pieces, %d differ (in %d pieces). Statements exercised: %d of %d (%.0f%%)'%(sum(r[0] for r in R),N,len(bad),len({b[0] for b in bad}),len(al&cov),len(al),100*len(al&cov)/len(al)))
    if '--missed' in sys.argv:
        m=collections.Counter();tot=collections.Counter()
        for u in P.units:
            for x in gml.walk(u.ast):
                if id(x) in al:tot[u.name]+=1;m[u.name]+=id(x) not in cov
        print('never reached, most first:',', '.join('%s %d/%d'%(n,c,tot[n]) for n,c in m.most_common(25)))
    seen=set()
    for b in bad:
        if b[0] not in seen and len(seen)<25:seen.add(b[0]);print('  ',b[0],'seed',b[1],'\n     ',b[2][:230],'\n     ',b[3][:230])
    return 1 if bad or not good else 0
if __name__=='__main__':sys.exit(main())

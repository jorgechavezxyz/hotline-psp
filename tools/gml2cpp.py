"""Translate a GameMaker: Studio 1.x project to C++.  usage: gml2cpp.py <gmx project> <out dir>
The output is derived from the game: never publish it."""
import sys,os,re,collections,zlib,glob
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));import gml,project
# English game text -> id in the localization table, for literals that are shown. A few strings that are used as keys stay English.
LOCMAP={};NO_LOC=set()
def load_loc_map():
    path=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),'data','lang','loc.bin')
    if not os.path.exists(path): return
    import extract_languages as EL
    n,langs=EL.load_loc(path)
    en=next((l[2] for l in langs if l[0]=='en'),None)
    if en is None: return
    by={}
    for i,s in enumerate(en):
        if s: by.setdefault(s.strip(),[]).append(i)
    for s,ids in by.items():
        if len(ids)==1: LOCMAP[s]=ids[0]; continue
        best=ids[0]; bs=-1
        for c in ids:
            sc=0
            for code,name,ss in langs:
                t=ss[c] if c<len(ss) else ''
                if not t: continue
                sc+=sum(1 for j in ids if j<len(ss) and ss[j]==t)
            if sc>bs: bs=sc; best=c
        LOCMAP[s]=best
    # literal differences between the gmx source and the table
    for a,b in [('...HEAVY BLOW FOR THE RUSO-','...HEAVY BLOW FOR THE RUSSO-'),('Crazy..? What you need to','Crazy...? What you need to'),('ruso-american coalition...','russo-american coalition...'),('PLEASE BE discreet!','PLEASE BE DISCRETE!'),('Who is leaving messages','Who are leaving messages'),('Raging bull','Raging Bull')]:
        if b in LOCMAP: LOCMAP[a]=LOCMAP[b]
def load_no_loc():
    root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)));g=os.path.join(root,'data','gmx')
    def lit(s): return s.replace('\\"','"').replace('\\n','\n')
    for f in glob.glob(g+'/scripts/*.gml')+glob.glob(g+'/objects/*.gmx'):
        try: t=open(f,encoding='utf-8-sig',errors='replace').read()
        except: continue
        for m in re.finditer(r'ds_list_add\s*\(\s*global\.bonuslist\s*,\s*"((?:[^"\\]|\\.)*)"',t): NO_LOC.add(lit(m.group(1)))
        for m in re.finditer(r'string_count\s*\(\s*"((?:[^"\\]|\\.)*)"',t): NO_LOC.add(lit(m.group(1)))
        if os.path.basename(f)=='scrCompileBonusList.gml':
            for m in re.finditer(r'"((?:[^"\\]|\\.)*)"',t): NO_LOC.add(lit(m.group(1)))
    NO_LOC.add('x combo'); NO_LOC.add('X combo')
load_loc_map();load_no_loc()
CONST={'true':1,'false':0,'noone':-4,'all':-3,'pi':3.14159265,
 'c_black':0,'c_white':0xffffff,'c_aqua':0xffff00,'c_fuchsia':0xff00ff,'c_gray':0x808080,'c_yellow':0x00ffff,'c_red':0x0000ff,'c_maroon':0x000080,'c_dkgray':0x404040,'c_orange':0x40a0ff,'c_ltgray':0xc0c0c0,'c_lime':0x00ff00,'c_teal':0x808000,'c_navy':0x800000,'c_purple':0x800080,'c_blue':0xff0000,'c_green':0x008000,'c_olive':0x008080,'c_silver':0xc0c0c0,
 'bm_normal':0,'bm_add':1,'bm_max':2,'bm_subtract':3,'fa_left':0,'fa_center':1,'fa_right':2,'fa_top':0,'fa_middle':1,'fa_bottom':2,'pr_trianglestrip':5,'ty_real':0,'ty_string':1,'dll_cdecl':0,'dll_stdcall':1,
 'mb_left':1,'mb_right':2,'mb_middle':3,'vk_shift':16,'vk_control':17,'vk_enter':13,'vk_escape':27,'vk_space':32,'vk_left':37,'vk_up':38,'vk_right':39,'vk_down':40,'vk_anykey':1,'vk_nokey':0,
 'ev_create':0,'ev_destroy':1,'ev_alarm':2,'ev_step':3,'ev_collision':4,'ev_keyboard':5,'ev_mouse':6,'ev_other':7,'ev_draw':8,'ev_keypress':9,'ev_keyrelease':10,'ev_step_normal':0,'ev_step_begin':1,'ev_step_end':2,
 'ev_global_left_button':50,'ev_global_right_button':51,'ev_global_middle_button':52,'ev_global_left_press':53,'ev_global_right_press':54,'ev_global_middle_press':55,'ev_global_left_release':56,'ev_global_right_release':57,'ev_user0':10}
IB=set('x y xprevious yprevious xstart ystart id object_index gravity gravity_direction friction solid visible persistent sprite_index mask_index image_index image_speed image_xscale image_yscale image_angle image_alpha image_blend path_index path_position path_speed path_scale path_orientation path_endaction hspeed vspeed speed direction depth bbox_left bbox_right bbox_top bbox_bottom sprite_width sprite_height sprite_xoffset sprite_yoffset image_number'.split())
ISET=set('hspeed vspeed speed direction depth x y image_xscale image_yscale image_angle sprite_index mask_index visible image_index image_speed image_alpha image_blend'.split());IFUN=set('bbox_left bbox_right bbox_top bbox_bottom sprite_width sprite_height sprite_xoffset sprite_yoffset image_number'.split())
GB={k:'F' for k in 'room room_width room_height room_speed room_persistent room_first room_last mouse_x mouse_y current_time current_year current_month current_day current_hour current_minute current_second fps score lives health keyboard_key keyboard_lastkey mouse_button view_enabled view_current background_showcolor background_color cursor_sprite'.split()};GB.update(working_directory='S',keyboard_string='S',keyboard_lastchar='S',room_caption='S')
GSET={'room'};GA=set('view_xview view_yview view_wview view_hview view_xport view_yport view_wport view_hport view_angle view_visible view_object view_hborder view_vborder background_visible background_index background_x background_y background_xscale background_yscale background_alpha background_blend'.split())
PURE=set('abs ceil floor frac round sign sin sqr sqrt clamp lengthdir_x lengthdir_y point_direction point_distance make_color_hsv merge_color real string chr ord string_copy string_count string_digits string_length string_lower string_upper string_replace instance_exists instance_number sprite_get_number array_length_1d'.split())
def load_builtins():
    B={}
    for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'builtins.txt')):
        if l[0]!='#':
            for d in l.strip().split('|'):r,n,a=d.split();B[n]=(r,a.lstrip('@').replace('-',''),a[0]=='@')
    return B
def join(a,b):return b if a is None else a if b is None or a==b else 'V'
CT={'F':'float','S':'Str','V':'Var'}
def octal(s):return ''.join('\\%03o'%ord(c) if ord(c)<32 else c for c in s)      # button characters
class Tr:
    def __init__(t,p):
        t.p=p;t.B=load_builtins();t.T={};t.arr=set();t.warn=collections.Counter();t.res={}
        for k in('sprite','sound','background','font','object','room','script'):
            for i,n in enumerate(p.res[k]):t.res.setdefault(n,(k,i))
        t.S={u.name:u for u in p.units if u.kind=='script'};t.exists=set();t.slot={};t.use=collections.defaultdict(collections.Counter);gv=collections.defaultdict(set)
        for u in p.units:
            u.loc={n for x in gml.walk(u.ast) if x[0]=='var' for n,_ in x[1]};u.gv=set();u.nargs=0
            for x in gml.walk(u.ast):
                if x[0]=='globalvar':u.gv|={n for n,_ in x[1]}
                if x[0]=='id' and re.fullmatch(r'argument\d+',x[1]):u.nargs=max(u.nargs,int(x[1][8:])+1)
                if x[0]=='idx' and x[1]==('id','argument'):
                    if x[2][0][0]=='num':u.nargs=max(u.nargs,int(x[2][0][1])+1)
                    else:t.w('argument[] with a computed index in '+u.name)
                if x[0]=='call' and x[1]=='variable_local_exists':t.exists.add(x[2][0][1])
        t.everyg={n for u in p.units for n in u.gv if n.startswith('iSteam')}
        for u in p.units:u.loc|=u.gv-t.everyg            # other globalvars are only scratch space inside one script
        t.infer()
    def w(t,m):t.warn[m]+=1
    # ---- names
    def key(t,u,n):
        if n in u.loc:return('l',u.name,n)
        m=re.fullmatch(r'argument(\d+)',n)
        if m and u.kind=='script':return('p',u.name,int(m[1]))
        if n in t.everyg:return('g',n)
        if n in CONST or n in t.res or n in IB or n in GB or n in GA or n in('self','other','global','alarm'):return None
        return('i',n)
    def base(t,u,e):                                      # variable key behind an lvalue or read, else None
        if e[0]=='id':return t.key(u,e[1])
        if e[0]=='dot':
            if e[1]==('id','global'):return('g',e[2])
            return None if e[2] in IB or e[2]=='alarm' else('i',e[2])
        if e[0]=='idx':return('p',u.name,int(e[2][0][1])) if e[1]==('id','argument') and e[2][0][0]=='num' and u.kind=='script' else t.base(u,e[1])
    def ty(t,u,e):
        k=e[0]
        if k=='num':return'F'
        if k=='str':return'S'
        if k in('un','pre','postinc'):return'F'
        if k=='bin':
            if e[1]!='+':return'F'
            a,b=t.ty(u,e[2]),t.ty(u,e[3])
            return join(a,b)
        if k=='call':
            if e[1] in t.S:return t.T.get(('r',e[1]))
            if e[1]=='choose':
                r=None
                for x in e[2]:r=join(r,t.ty(u,x))
                return r
            return t.B[e[1]][0] if e[1] in t.B else'F'
        if k=='idx' and e[3]=='|':return'V'
        b=t.base(u,e)
        if b:return t.T.get(b)
        n=e[1] if k=='id' else None
        return GB.get(n,'F') if n else'F'
    def infer(t):
        for u in t.p.units:
            for x in gml.walk(u.ast):
                if x[0]=='idx' and x[3]!='|' and t.base(u,x) and x[1]!=('id','argument'):t.arr.add(t.base(u,x))
                if x[0]=='call' and x[1]=='array_length_1d':t.arr.add(t.base(u,x[2][0]))
        t.arr={a for a in t.arr if a[0]!='p'}
        while 1:
            ch=False
            def up(k,v):
                nonlocal ch
                n=join(t.T.get(k),v)
                if n!=t.T.get(k):t.T[k]=n;ch=True
            for u in t.p.units:
                for x in gml.walk(u.ast):
                    if x[0]=='asg':
                        b=t.base(u,x[2])
                        if b and not(x[2][0]=='idx' and x[2][3]=='|'):up(b,t.ty(u,x[3]))
                    elif x[0]=='var' or x[0]=='globalvar':
                        for n,e in x[1]:
                            if e:up(('l',u.name,n),t.ty(u,e))
                    elif x[0]=='call' and x[1] in t.S:
                        for i,a in enumerate(x[2]):up(('p',x[1],i),t.ty(u,a))
                    elif x[0]=='return' and u.kind=='script':up(('r',u.name),t.ty(u,x[1]))
            if not ch:break
    def vt(t,k):return t.T.get(k) or'F'
    # ---- expressions: return (code, type); type B is a C++ bool
    def cv(t,c,a,b):
        if a==b or(a=='B' and b=='F'):return c if a==b else'(float)(%s)'%c
        if b=='A':return c if a=='S' else'(%s).text()'%c if a=='V' else'str(%s)'%(c if a!='B' else'(float)(%s)'%c)
        if b=='B':return{'F':'T(%s)','V':'T((%s).num())','S':'T(real(%s))'}[a]%c
        if b=='V':return'Var(%s)'%(c if a!='B' else'(float)(%s)'%c)
        if a=='V':return'(%s).%s'%(c,'num()' if b=='F' else'text()')
        if a=='S':t.w('text used as a number');return'real(%s)'%c
        t.w('number used as text');return'str(%s)'%(c if a!='B' else'(float)(%s)'%c)
    def ex(t,u,e,to=None):
        c,a=t.ex0(u,e)
        return t.cv(c,a,to) if to else(c,a)
    def impure(t,e):return any(x[0] in('pre','postinc') or x[0]=='call' and x[1] not in PURE for x in gml.walk(e))
    def seq(t,parts,fn):                                  # force left-to-right evaluation, the same on every compiler
        if not any(i for _,i,_ in parts) or sum(not re.fullmatch(r'-?[\d.]+f|\(float\)r_\w+|Str\("[^"]*"\)|Str\(\)',c) for c,_,_ in parts)<2:return fn([c for c,_,_ in parts])
        t.n+=1;o=[];ns=[]
        for i,(c,_,ty) in enumerate(parts):ns.append('q%d_%d'%(t.n,i));o.append('%s %s=%s;'%(ty,ns[-1],c))
        return'({%s %s;})'%(' '.join(o),fn(ns))
    def ix(t,u,e):
        c=t.ex(u,e,'F');return str(int(e[1])) if e[0]=='num' else'(int)(%s)'%c
    def ixn(t,u,e,n):
        c=t.ix(u,e);return c if e[0]=='num' and 0<=e[1]<n else'chk(%s,%d)'%(c,n)
    def inst(t,u,e):                                      # expression -> Instance&
        if e==('id','self'):return t.me+'->'
        if e==('id','other'):return t.ot+'->'
        return'inst(%s,%s,%s)->'%(t.ex(u,e,'F'),t.me,t.ot)
    def ref(t,u,k,own=None):
        if k[0]=='l':return'l_'+k[2]
        if k[0]=='p':return'a%d'%k[2]
        if k[0]=='g':return'G.v_'+k[1]
        t.use[k[1]][u.name]+=1;return(own or t.me+'->')+t.slot.get(k[1],'v_'+k[1])
    def ex0(t,u,e):
        k=e[0]
        if k=='num':
            v=e[1];return(('%d.0f'%v if v==int(v) and abs(v)<1e15 else'%.9gf'%v if '.' in '%.9g'%v or 'e' in '%.9g'%v else'%.9g.0f'%v),'F')
        if k=='str':
            s=e[1]; lit=octal(s.replace('\\','\\\\').replace('"','\\"').replace('\r','').replace('\n','\\n'))
            key=s.strip().strip('#').strip(); skip=u.name=='scrGetMessageFrench' or key in NO_LOC or s.strip() in NO_LOC
            if not skip and key in LOCMAP: return ('locS(%d,"%s")'%(LOCMAP[key],lit),'S')
            if not skip and ('\b' in s or re.search(r'%[A-Z_]{3,}%',s)): return ('locS(-1,"%s")'%lit,'S')
            return ('Str("%s")'%lit,'S')
        if k=='un':
            if e[1]=='!':return('!%s'%t.par(t.ex(u,e[2],'B')),'B')
            c=t.par(t.ex(u,e[2],'F'));return('(float)~(int)'+c if e[1]=='~' else e[1]+c,'F')
        if k in('pre','postinc'):
            t.w('++ inside an expression');return('%s(%s)'%('postinc' if k=='postinc' else'preinc',t.lv(u,e[2])),'F')
        if k=='bin':return t.bin(u,e)
        if k=='call':return t.call(u,e)
        if k=='idx':
            if e[3]=='|':return('ds_list_find_value(%s,%s)'%(t.ex(u,e[1],'F'),t.ex(u,e[2][0],'F')),'V')
            if e[1]==('id','argument') and u.kind=='script':b=t.base(u,e);return(t.ref(u,b),t.vt(b))
            n=e[1][1] if e[1][0]=='id' else None
            if n in GA:return('R.%s[%s]'%(n,t.ixn(u,e[2][0],8)),'F')
            if n=='alarm':return('%s->alarm[%s]'%(t.me,t.ixn(u,e[2][0],12)),'F')
            if e[1][0]=='dot' and e[1][2]=='alarm':return('%salarm[%s]'%(t.inst(u,e[1][1]),t.ixn(u,e[2][0],12)),'F')
            b=t.base(u,e)
            if not b:raise Exception('index of %r'%(e,))
            own=t.inst(u,e[1][1]) if e[1][0]=='dot' and b[0]=='i' else None
            return('%s.get(%s)'%(t.ref(u,b,own),','.join(t.ix(u,i) for i in e[2])),t.vt(b))
        own=None
        if k=='dot':
            n=e[2]
            if e[1]==('id','global'):b=('g',n)
            else:
                own=t.inst(u,e[1])
                if n in IFUN:return(own+n+'()','F')
                if n in IB:return(own+n,'F')
                b=('i',n)
        else:
            n=e[1]
            if n=='self':return(t.me+'->id','F')
            if n=='other':return(t.ot+'->id','F')
            b=t.key(u,n)
            if not b:
                if n in CONST:return('%s.0f'%CONST[n] if n!='pi' else'3.14159265f','F')
                if n in t.res:return('(float)r_'+n,'F')
                if n in IFUN:return(t.me+'->'+n+'()','F')
                if n in IB:return(t.me+'->'+n,'F')
                if n in GA:return('R.%s[0]'%n,'F')
                if n in GB:return('R.'+n,GB[n])
                raise Exception('name '+n)
        if b not in t.T:
            t.w('never assigned: '+b[-1] if b[0]!='p' else'argument never passed')
            if b[0]=='i':t.T[b]='F'
            if b[0]=='g':t.T[b]='F'
        c=t.ref(u,b,own);return(c+'.get(0)' if b in t.arr else c,t.vt(b))
    def par(t,c):return c if re.fullmatch(r'[\w.]+',c) else'(%s)'%c
    def bin(t,u,e):
        o,a,b=e[1:];im=t.impure(a) or t.impure(b)
        if o in('&&','||','^^'):
            x,y=t.par(t.ex(u,a,'B')),t.par(t.ex(u,b,'B'));return('%s%s%s'%(x,'!=' if o=='^^' else o,y),'B')
        (x,p),(y,q)=t.ex(u,a),t.ex(u,b);S='S'
        if o=='+' and(p in'SV' or q in'SV'):
            r=S if p==q==S else'V';x,y=t.cv(x,p,r),t.cv(y,q,r);return(t.seq([(x,im,CT[r]),(y,im,CT[r])],lambda v:'%s+%s'%tuple(v)),r)
        if o in('==','!='):
            if p in'SV' or q in'SV':
                r=S if p==q==S else'V';x,y=t.cv(x,p,r),t.cv(y,q,r);return(t.seq([(x,im,CT[r]),(y,im,CT[r])],lambda v:'(%s)%s(%s)'%(v[0],o,v[1])),'B')
            x,y=t.cv(x,p,'F'),t.cv(y,q,'F');return(t.seq([(x,im,'float'),(y,im,'float')],lambda v:('eq(%s,%s)' if o=='==' else'!eq(%s,%s)')%tuple(v)),'B')
        if p==q==S and o in('<','>','<=','>='):return('(%s)%s(%s)'%(x,o,y),'B')
        if o in('<','>','<=','>=') and 'V' in(p,q) and p not in('F','B') and q not in('F','B'):      # may both be text at run time
            x,y=t.cv(x,p,'V'),t.cv(y,q,'V');return(t.seq([(x,im,'Var'),(y,im,'Var')],lambda v:('' if o in'<>' else'!')+'lt(%s,%s)'%(tuple(v) if o in('<','>=') else(v[1],v[0]))),'B')
        x,y=t.cv(x,p,'F'),t.cv(y,q,'F');f={'<':'lt(%s,%s)','>':'lt(%s,%s)','<=':'!lt(%s,%s)','>=':'!lt(%s,%s)','div':'idiv(%s,%s)','mod':'fmod_(%s,%s)','/':'div_(%s,%s)'}.get(o)
        def mk(v):
            a,b=v
            if o in('>','<='):a,b=b,a
            if f:return f%(a,b)
            if o in('&','|','^','<<','>>'):return'(float)((int)%s%s(int)%s)'%(t.par(a),o,t.par(b))
            return'%s%s%s'%(t.par(a),o,t.par(b))
        return(t.seq([(x,im,'float'),(y,im,'float')],mk),'B' if o in('<','>','<=','>=') else'F')
    def call(t,u,e):
        n,A=e[1],e[2]
        if n=='event_inherited':
            q=t.p.obj[u.obj]['parent'] if u.obj else None;v=t.handler(q,u.ev) if q and u.ev else None
            if not u.ev:t.w('event_inherited outside an event')
            return(('%s(%s,%s)'%(v,t.me,t.ot) if v else'(void)0'),'N')
        if n=='array_length_1d':return('%s.len()'%t.ref(u,t.base(u,A[0])),'F')
        if n=='variable_local_exists':return('%s->h_%s'%(t.me,A[0][1]),'B')
        if n in t.S:
            s=t.S[n];sig=[t.vt(('p',n,i)) for i in range(s.nargs)];pr=[]
            for i,a in enumerate(A):
                if i<len(sig):pr.append((t.ex(u,a,sig[i]),t.impure(a),CT[sig[i]]))
                elif t.impure(a):t.w('dropped extra argument with side effects: '+n)
            z={'F':'0.0f','S':'Str()','V':'Var()'};pr+=[(z[x],False,CT[x]) for x in sig[len(pr):]]
            return(t.seq(pr,lambda v:'s_%s(%s)'%(n,','.join([t.me,t.ot]+v))),t.vt(('r',n)))
        if n=='choose':
            ty=t.ty(u,e) or'F'
            pr=[(t.ex(u,a,ty),t.impure(a),CT[ty]) for a in A];return(t.seq(pr,lambda v:'choose<%s>({%s})'%(CT[ty],','.join(v))),ty)
        if n=='external_define':return('0.0f','F')
        if n not in t.B:raise Exception('function '+n)
        r,sig,me=t.B[n]
        if sig=='*':sig='V'*len(A)
        if len(sig)!=len(A):raise Exception('%s takes %d arguments, given %d'%(n,len(sig),len(A)))
        pr=[(t.ex(u,a,s),t.impure(a),{'A':'Str'}.get(s) or CT[s]) for a,s in zip(A,sig)]
        f=(lambda v:'external_call({%s})'%','.join(v)) if n=='external_call' else lambda v:'%s(%s)'%(n+'_' if n in('abs','ceil','floor','round','sin','sqrt','random') else n,','.join(([t.me,t.ot] if me else[])+v))
        return(t.seq(pr,f),r)
    def lv(t,u,e):                                        # assignable float reference
        c=t.ex(u,e)[0];return re.sub(r'\.get\((.*)\)$',r'.at(\1)',c)
    # ---- statements
    def handler(t,o,ev):
        for x in t.p.chain(o):
            if ev in t.p.obj[x]['ev']:return'e_'+t.p.obj[x]['ev'][ev].name
    def st(t,u,s,I):
        k=s[0];P='  '*I;o=t.out
        if k=='block':
            for x in s[1]:t.st(u,x,I)
        elif k=='asg':t.asg(u,s,P)
        elif k in('var','globalvar'):
            for n,e in s[1]:
                if e:t.asg(u,('asg','=',('id',n),e),P)
        elif k=='call':o.append(P+t.ex(u,s)[0]+';')
        elif k=='if':
            o.append('%sif(IFC(%s)){'%(P,t.ex(u,s[1],'B')));t.st(u,s[2],I+1)
            if s[3]:o.append(P+'}else{');t.st(u,s[3],I+1)
            o.append(P+'}')
        elif k=='while':o.append('%swhile(%s){ TICK;'%(P,t.ex(u,s[1],'B')));t.st(u,s[2],I+1);o.append(P+'}')
        elif k=='do':
            c=t.ex(u,s[2],'B');o.append(P+'do{ TICK;');t.st(u,s[1],I+1);o.append('%s}while(!(%s));'%(P,c))
        elif k=='repeat':t.n+=1;v='n%d'%t.n;o.append('%sfor(int %s=iround(%s);%s>0;%s--){ TICK;'%(P,v,t.ex(u,s[1],'F'),v,v));t.st(u,s[2],I+1);o.append(P+'}')
        elif k=='for':
            t.st(u,s[1],I);sv=t.out;t.out=[]
            if s[3]:t.st(u,s[3],0)
            step=' '.join(t.out);t.out=sv;t.n+=1
            t.out.append('%sfor(bool f%d=true;;f%d=false){ if(!f%d){ %s } if(!(%s)) break; TICK;'%(P,t.n,t.n,t.n,step,t.ex(u,s[2],'B')));t.st(u,s[4],I+1);t.out.append(P+'}')
        elif k=='with':
            t.n+=1;n=t.n;m,q=t.me,t.ot
            o.append('%sfor(With w%d(%s,%s,%s);Instance* m%d=w%d.next();){ TICK;'%(P,n,'%s'%({'self':m+'->id','other':q+'->id'}.get(s[1][1]) if s[1][0]=='id' and s[1][1] in('self','other') else t.ex(u,s[1],'F')),m,q,n,n))
            t.me,t.ot='m%d'%n,m;t.st(u,s[2],I+1);t.me,t.ot=m,q;o.append(P+'}')
        elif k=='switch':
            t.n+=1;v='c%d'%t.n;c,a=t.ex(u,s[1]);a='F' if a=='B' else a;ts=[t.ty(u,x) or'F' for x,_ in s[2] if x];r=a
            for x in ts:r=join(r,x)
            z='-1';i=len(s[2])
            for x,_ in reversed(s[2]):
                i-=1
                if x:
                    y=t.ex(u,x,r);z=('eq(%s,%s)' if r=='F' else'%s==(%s)')%(v,y)+'?%d:'%i+z
            for i,(x,_) in enumerate(s[2]):
                if x is None:z=re.sub(r'-1$',str(i),z)
            o.append('%s{ %s %s=%s; switch(%s){'%(P,CT[r],v,t.cv(c,a,r) if a!=r else c,z))
            for i,(_,b) in enumerate(s[2]):
                o.append('%scase %d:'%(P,i))
                for x in b:t.st(u,x,I+1)
                if i==len(s[2])-1:o.append(P+'  ;')
            o.append(P+'}}')
        elif k in('break','continue'):o.append(P+k+';')
        elif k=='exit':o.append(P+('return %s;'%{'F':'0.0f','S':'Str()','V':'Var()'}[t.vt(('r',u.name))] if u.kind=='script' else'return;'))
        elif k=='return':
            if u.kind=='script':o.append('%sreturn %s;'%(P,t.ex(u,s[1],t.vt(('r',u.name)))))
            else:t.w('return with a value in an event');o.append(P+'return;')
        else:raise Exception(k)
    def asg(t,u,s,P):
        op,L,E=s[1:];o=t.out
        def val(cur,ty):                                  # new value, given code that reads the old one
            if op=='=':return t.ex(u,E,ty)
            ys=t.ex(u,E)
            if op=='+=' and ty!='F':return'%s+%s'%(cur,t.cv(ys[0],ys[1],ty))
            y=t.par(t.cv(ys[0],ys[1],'F'))
            if ty=='V':return'Var(%s%s%s)'%('(%s).num()'%cur,op[0],y)
            if op[0] in'&|^':return'(float)((int)%s%s(int)%s)'%(cur,op[0],y)
            return'div_(%s,%s)'%(cur,y) if op=='/=' else'%s%s%s'%(cur,op[0],y)
        if L[0]=='idx' and L[3]=='|':raise Exception('list write')
        n=L[1] if L[0]=='id' else L[2] if L[0]=='dot' and L[1]!=('id','global') else None
        if L[0]=='idx' and L[1][0]=='dot' and L[1][1]!=('id','global'):own=L[1][1]
        elif L[0]=='dot' and L[1]!=('id','global'):own=L[1]
        else:own=None
        if L[0]=='id' and t.key(u,n) is None:
            if n in t.res or n in CONST:t.w('assignment to a constant: '+n);return
            if n in GSET:o.append('%sR.set_%s(%s);'%(P,n,val('R.'+n,'F')));return
            if n in GB:o.append('%sR.%s=%s;'%(P,n,val('R.'+n,GB[n])));return
            if n in GA:o.append('%sR.%s[0]=%s;'%(P,n,val('R.%s[0]'%n,'F')));return
        close='';m=None
        if own is not None and own not in(('id','self'),('id','other')):          # objFoo.x = v writes to every objFoo
            t.n+=1;m='m%d'%t.n;ty=t.vt(t.base(u,L)) if t.base(u,L) else'F'
            if op=='=':
                v='v%d'%t.n;o.append('%s{ %s %s=%s; for(With w%d(%s,%s,%s);Instance* %s=w%d.next();){'%(P,CT[ty],v,t.ex(u,E,ty),t.n,t.ex(u,own,'F'),t.me,t.ot,m,t.n))
            else:v=None;o.append('%s{ for(With w%d(%s,%s,%s);Instance* %s=w%d.next();){'%(P,t.n,t.ex(u,own,'F'),t.me,t.ot,m,t.n))
            close=' }}';w=m+'->'
        else:v=None;w=t.ot+'->' if own==('id','other') else t.me+'->'
        if n in IB:
            if n in IFUN or n in('id','object_index'):t.w('write to read-only '+n);return
            q=v or val(w+n,'F');o.append('%s%s%s%s;%s'%(P,w,'set_%s(%s)'%(n,q) if n in ISET else n+'=',''if n in ISET else q,close));return
        if L[0]=='idx':
            an=L[1][1] if L[1][0]=='id' else L[1][2]
            if L[1][0]=='id' and an in GA:c='R.%s[%s]'%(an,t.ixn(u,L[2][0],8));o.append('%s%s=%s;'%(P,c,val(c,'F')));return
            if an=='alarm' and L[1]!=('dot',('id','global'),'alarm'):c='%salarm[%s]'%(w,t.ixn(u,L[2][0],12));o.append('%s%s=%s;%s'%(P,c,v or val(c,'F'),close));return
        b=t.base(u,L)
        if b is None:raise Exception('assign %r'%(L,))
        c=t.ref(u,b,w);ty=t.vt(b)
        if L[0]=='idx' and L[1]!=('id','argument'):
            if any(t.impure(i) for i in L[2]):
                t.n+=1;ks=['k%d_%d'%(t.n,i) for i in range(len(L[2]))];o.append('%s{ %s'%(P,' '.join('int %s=%s;'%(a,t.ix(u,i)) for a,i in zip(ks,L[2]))));close=' }'+close
            else:ks=[t.ix(u,i) for i in L[2]]
            x=','.join(ks);o.append('%s%s.set(%s,%s);%s'%(P,c,v or val('%s.get(%s)'%(c,x),ty),x,close))
        elif b in t.arr:
            src=t.base(u,E) if op=='=' and E[0] in('id','dot') else None
            if src in t.arr and t.vt(src)==ty:o.append('%s%s=%s;%s'%(P,c,t.ref(u,src,t.inst(u,E[1]) if E[0]=='dot' and src[0]=='i' else None),close))
            else:o.append('%s%s.fill(%s);%s'%(P,c,v or val(c+'.get(0)',ty),close))
        else:o.append('%s%s=%s;%s'%(P,c,v or val(c,ty),close))
        if b[0]=='i' and b[1] in t.exists:o.append('%s%sh_%s=true;'%(P,w if not close else t.me+'->',b[1]))
    def sig(t,u):
        if u.kind=='script':return'%s s_%s(%s)'%(CT[t.vt(('r',u.name))],u.name,','.join(['Instance* self','Instance* other']+['%s a%d'%(CT[t.vt(('p',u.name,i))],i) for i in range(u.nargs)]))
        return'void %s_%s(Instance* self,Instance* other)'%({'event':'e','room':'rc','inst':'ic'}[u.kind],u.name)
    def unit(t,u):
        t.out=[];t.n=0;t.me,t.ot='self','other';t.st(u,u.ast,1);body=t.out
        d=[]
        for n in sorted(u.loc):
            k=('l',u.name,n);ty=CT[t.vt(k)];d.append('Arr<%s> l_%s;'%(ty,n) if k in t.arr else'%s l_%s%s;'%(ty,n,'=0' if ty=='float' else''))
        r=['  return %s;'%{'F':'0.0f','S':'Str()','V':'Var()'}[t.vt(('r',u.name))]] if u.kind=='script' else[]
        return'\n'.join([t.sig(u)+'{ TICK;']+(['  '+' '.join(d)] if d else[])+body+r+['}',''])
def main():
    p=project.Project(sys.argv[1]);out=sys.argv[2];os.makedirs(out,exist_ok=True)
    for e in p.errs:print('PARSE',e)
    t=Tr(p);code=[];fail=[]
    for u in p.units:                                     # first pass: who uses which field
        try:t.unit(u)
        except Exception:pass
    owner={u.name:o for o in p.obj for u in p.obj[o]['ev'].values()}
    HOT=24;iv0=sorted(k[1] for k in t.T if k[0]=='i');cold=[]
    for n in iv0:
        if len(t.use[n])>=HOT:continue
        c=collections.Counter()
        for x,m in t.use[n].items():c[owner.get(x,'~script')]+=m
        cold.append((min(c,key=lambda k:(-c[k],k)) if c else'~',n))
    chunks=[];cold.sort()                                 # rarely used fields live in blocks made on first use, grouped by object
    for i in range(0,len(cold),20):chunks.append([n for _,n in cold[i:i+20]])
    for i,q in enumerate(chunks):
        for n in q:t.slot[n]='c%d().v_%s'%(i,n)
    t.warn.clear()
    for u in p.units:
        try:code.append((u.kind+u.name,t.unit(u)))
        except Exception as x:
            if '--trace' in sys.argv:raise
            fail.append((u.name,str(x)))
    print('%d of %d pieces translated'%(len(code),len(p.units)));[print('  FAILED',f) for f in fail]
    iv=sorted(k for k in t.T if k[0]=='i');gv=sorted(k for k in t.T if k[0]=='g')
    fld=lambda k:('Arr<%s> v_%s;' if k in t.arr else'%s v_%s{};')%(CT[t.vt(k)],k[1])
    h=['// generated by tools/gml2cpp.py from the game: never publish','#pragma once','#include "rt.h"','#include <new>']
    for n,(k,i) in t.res.items():h.append('enum { r_%s=%d };'%(n,i))
    owned=lambda ks:[k for k in ks if k in t.arr or CT[t.vt(k)]!='float']
    own=lambda T,ks:'  bool owns() const { return %s; } void own(const %s& o){ %s }'%('||'.join('v_%s.owned()'%k[1] for k in owned(ks)) or 'false',T,' '.join('new(&v_%s) decltype(v_%s)(o.v_%s);'%((k[1],)*3) for k in owned(ks)))      # after a plain memory copy: the fields that hold memory of their own get a real copy
    for i,q in enumerate(chunks):h+=['struct Cold%d : Pooled<Cold%d> {'%(i,i)]+['  '+fld(('i',n)) for n in q]+[own('Cold%d'%i,[('i',n) for n in q]),'};']
    R_=range(len(chunks))
    h+=['struct Instance : InstanceBase, Pooled<Instance> {']+['  '+fld(k) for k in iv if k[1] not in t.slot]+['  Cold%d* p%d=nullptr; Cold%d& c%d(){ if(!p%d)p%d=new Cold%d(); return *p%d; }'%((i,)*8) for i in R_]+[
        '  Instance(){}','  Instance(const Instance& o):InstanceBase(o)%s%s%s{}'%(''.join(',v_%s(o.v_%s)'%(k[1],k[1]) for k in iv if k[1] not in t.slot),''.join(',p%d(o.p%d?new Cold%d(*o.p%d):nullptr)'%((i,)*4) for i in R_),''.join(',h_%s(o.h_%s)'%(n,n) for n in sorted(t.exists))),
        '  Instance& operator=(const Instance& o){ if(this!=&o){ this->~Instance(); new(this) Instance(o); } return *this; }','  ~Instance(){ %s }'%' '.join('delete p%d;'%i for i in R_),'  template<class F> void blocks(F f) const { f(this,sizeof *this); %s }'%' '.join('if(p%d)f(p%d,sizeof *p%d);'%((i,)*3) for i in R_),'  template<class F> void slots(F f){ %s }'%' '.join('f(p%d);'%i for i in R_),own('Instance',[k for k in iv if k[1] not in t.slot])]+['  bool h_%s=false;'%n for n in sorted(t.exists)]+['};','struct Globals {']+['  '+fld(k) for k in gv]+['};','extern Globals G;','#include "rt_inst.h"']+[t.sig(u)+';' for u in p.units]
    def wr(n,s):
        f=out+'/'+n
        if not os.path.exists(f) or open(f).read()!=s:open(f,'w').write(s)
    wr('game.h','\n'.join(h)+'\n');N=32;parts=[[] for _ in range(N)]                 # a piece always lands in the same file, so an edit rebuilds only that file
    for n,c in code:parts[zlib.crc32(n.encode())%N].append(c)
    for i,q in enumerate(parts):wr('g%02d.cpp'%i,'#include "game.h"\n'+'\n'.join(q))
    ev=lambda k:t.res[k[1]][1] if k[0]==4 and k[1] in t.res else int(k[1]) if k[0]!=4 else -1
    d=['#include "game.h"','Globals G;','const EventDef EVENTS[]={']
    tab=[]
    for i,o in enumerate(p.res['object']):
        seen={}
        for x in p.chain(o):
            for k,u in p.obj[x]['ev'].items():seen.setdefault(k,u)
        for k,u in sorted(seen.items(),key=lambda z:(z[0][0],str(z[0][1]))):
            if ev(k)>=0:tab.append('{%d,%d,%d,e_%s},'%(i,k[0],ev(k),u.name))
            else:t.w('event on a missing object: '+str(k))
    d+=tab+['};','const int NEVENTS=%d;'%len(tab),'const ObjectDef OBJECTS[]={']
    rid=lambda n,k:t.res[n][1] if n in t.res and t.res[n][0]==k else -1
    for o in p.res['object']:
        q=p.obj[o];d.append('{"%s",%d,%d,%d,%d,%d,%d,%d},'%(o,rid(q['sprite'],'sprite'),rid(q['parent'],'object') if q['parent'] else -1,rid(q['mask'],'sprite'),q['depth'],q['solid'],q['visible'],q['persistent']))
    d+=['};','const int NOBJECTS=%d;'%len(p.res['object'])]
    ri={n:i for i,n in enumerate(p.res['room'])}
    d+=['const CodeDef ROOMCODE[]={']+['{%d,-1,rc_%s},'%(ri[n],r['code'].name) for n,r in p.rooms.items() if r['code']]
    d+=['{%d,%d,ic_%s},'%(ri[n],i,u.name) for n,r in p.rooms.items() for i,(x,u) in enumerate(r['ins']) if u]+['{-1,-1,nullptr}};']
    for k in('sprite','sound','room'):d+=['const char* const NAMES_%s[]={'%k+','.join('"%s"'%n for n in p.res[k])+'};','const int N_%s=%d;'%(k,len(p.res[k]))]
    wr('tables.cpp','\n'.join(d)+'\n')
    pr=['// generated from tools/builtins.txt','#pragma once'];
    for n,(r,a,me) in sorted(t.B.items()):
        if n=='external_call':continue
        nn=n+'_' if n in('abs','ceil','floor','round','sin','sqrt','random') else n
        pr.append('%s %s(%s);'%(CT[r],nn,','.join((['Instance*','Instance*'] if me else[])+[{'F':'float','S':'const Str&','A':'const Str&','V':'const Var&'}[x] for x in a])))
    st=['#include "game.h"','#include <cstdio>'];z={'F':'0','S':'Str()','V':'Var()'}
    for l in pr[2:]:
        r,rest=l.split(' ',1);n=rest[:rest.index('(')]
        st.append('__attribute__((weak)) %s{ static bool w; if(!w){w=true;fprintf(stderr,"[todo] %s\\n");} return %s; }'%(l[:-1],n,z[{v:k for k,v in CT.items()}[r]]))
    wr('api_todo.cpp','\n'.join(st)+'\n')
    wr('api.h','\n'.join(pr)+'\n')
    if '--tests' in sys.argv:import equiv;equiv.emit(t,out)
    print('instance fields %d (%d arrays), globals %d, text %d, mixed %s'%(len(iv),sum(k in t.arr for k in iv),len(gv),sum(v=='S' for k,v in t.T.items() if k[0] in'ig'),sorted(k[1] for k,v in t.T.items() if v=='V' and k[0] in'ig')))
    for m,n in t.warn.most_common(60):print('  note x%d: %s'%(n,m))
if __name__=='__main__':main()

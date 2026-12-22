"""GameMaker 7/8/Studio-1 GML lexer and parser -> tuple AST. Stdlib only."""
import re
KW={'if','else','while','do','until','repeat','for','with','switch','case','default','break','continue','exit','return','var','globalvar','begin','end','then','and','or','xor','not','div','mod'}
TOK=re.compile(r'''(?P<ws>\s+|//[^\n]*|/\*.*?(?:\*/|\Z)|\#(?:region|endregion|define)[^\n]*)|(?P<num>\$[0-9A-Fa-f]+|0x[0-9A-Fa-f]+|\d+\.?\d*|\.\d+)|(?P<str>"[^"]*"|'[^']*')|(?P<id>[A-Za-z_]\w*)|(?P<op>\+\+|--|<<|>>|<=|>=|<>|==|!=|:=|\+=|-=|\*=|/=|&=|\|=|\^=|&&|\|\||\^\^|[-+*/=<>!~&|^(){}\[\],.;:?@#%])''',re.S)
class GMLError(Exception):pass
def lex(s):
    i=0;o=[]
    while i<len(s):
        m=TOK.match(s,i)
        if not m:raise GMLError('lex line %d: %r'%(s.count('\n',0,i)+1,s[i:i+20]))
        k=m.lastgroup;v=m.group()
        if k!='ws':
            if k=='id' and v in KW:k='kw'
            if v in('begin','{'):k,v='op','{'
            elif v in('end','}'):k,v='op','}'
            o.append((k,v,s.count('\n',0,i)+1))
        i=m.end()
    o.append(('eof','',s.count('\n')+1));return o
LV=[({'&&':'&&','and':'&&','||':'||','or':'||','^^':'^^','xor':'^^'}),({'=':'==','==':'==','!=':'!=','<>':'!=','<':'<','>':'>','<=':'<=','>=':'>=',':=':'=='}),({'&':'&','|':'|','^':'^'}),({'<<':'<<','>>':'>>'}),({'+':'+','-':'-'}),({'*':'*','/':'/','div':'div','mod':'mod','%':'mod'})]
ASG={'=','==',':=','+=','-=','*=','/=','&=','|=','^='}
class P:
    def __init__(s,src):s.t=lex(src);s.i=0
    @property
    def c(s):return s.t[s.i]
    def is_(s,v):return s.c[1]==v and s.c[0] in('op','kw')
    def eat(s,v):
        if s.is_(v):s.i+=1;return True
        return False
    def need(s,v):
        if not s.eat(v):raise GMLError('line %d: want %r got %r'%(s.c[2],v,s.c[1]))
    def program(s):
        b=[]
        while s.c[0]!='eof':
            if s.eat('}'):raise GMLError('line %d: stray }'%s.c[2])
            x=s.stmt()
            if x:b.append(x)
        return('block',b)
    def block(s):
        b=[]
        while not s.eat('}'):
            if s.c[0]=='eof':raise GMLError('eof in block')
            x=s.stmt()
            if x:b.append(x)
        return('block',b)
    def body(s):
        while s.eat(';'):pass
        return s.stmt() or('block',[])
    def stmt(s):
        k,v,ln=s.c
        if s.eat(';'):return None
        if s.eat('{'):return s.block()
        if k=='kw':
            s.i+=1
            if v=='if':
                c=s.expr();s.eat('then');a=s.stmt() or('block',[])
                while s.is_(';') and s.t[s.i+1][1]=='else':s.i+=1
                return('if',c,a,s.body() if s.eat('else') else None)
            if v in('while','repeat','with'):
                e=s.expr();s.eat('do');return(v,e,s.body())
            if v=='do':
                b=s.body();s.eat(';');s.need('until');return('do',b,s.expr())
            if v=='for':
                s.need('(');a=s.stmt();s.eat(';');c=s.expr();s.eat(';');st=None if s.is_(')') else s.stmt();s.eat(';');s.need(')');return('for',a,c,st,s.body())
            if v=='switch':
                e=s.expr();s.need('{');cs=[]
                while not s.eat('}'):
                    if s.eat('case'):cs.append([s.expr(),[]]);s.need(':')
                    elif s.eat('default'):cs.append([None,[]]);s.need(':')
                    else:
                        x=s.stmt()
                        if x:cs[-1][1].append(x)
                return('switch',e,cs)
            if v in('var','globalvar'):
                ns=[]
                while s.c[0]=='id':
                    n=s.c[1];s.i+=1;ns.append((n,s.expr() if s.eat('=') or s.eat(':=') else None))
                    if not s.eat(','):break
                return(v,ns)
            if v in('break','continue','exit'):return(v,)
            if v=='return':return('return',s.expr())
            raise GMLError('line %d: unexpected %r'%(ln,v))
        if k=='op' and v in('++','--'):s.i+=1;return('asg',v[0]+'=',s.post(),('num',1.0))
        e=s.post();o=s.c[1]
        if s.c[0]=='op' and o in ASG:
            s.i+=1;return('asg','=' if o in('=','==',':=') else o,e,s.expr())
        if s.c[0]=='op' and o in('++','--'):s.i+=1;return('asg',o[0]+'=',e,('num',1.0))
        if e[0] in('pre','postinc'):return('asg',e[1][0]+'=',e[2],('num',1.0))
        if e[0]!='call':raise GMLError('line %d: expression statement %r'%(ln,e[:2]))
        return e
    def expr(s,l=0):
        if l==len(LV):return s.un()
        a=s.expr(l+1)
        while s.c[0] in('op','kw') and s.c[1] in LV[l]:
            o=LV[l][s.c[1]];s.i+=1;a=('bin',o,a,s.expr(l+1))
        return a
    def un(s):
        for t,o in(('!','!'),('not','!'),('-','-'),('+','+'),('~','~')):
            if s.eat(t):return('un',o,s.un())
        return s.post()
    def post(s):
        k,v,ln=s.c;s.i+=1
        if k=='num':a=('num',float(int(v.lstrip('$').replace('0x',''),16)) if v[0]=='$' or v[:2]=='0x' else float(v))
        elif k=='str':a=('str',v[1:-1])
        elif v=='(':a=s.expr();s.need(')')
        elif k=='id':
            if s.eat('('):
                r=[]
                while not s.eat(')'):
                    r.append(s.expr())
                    if not s.eat(',') and not s.is_(')'):raise GMLError('line %d: bad args near %r'%(s.c[2],s.c[1]))
                a=('call',v,r)
            else:a=('id',v)
        elif k=='op' and v in('++','--'):a=('pre',v,s.post())
        else:raise GMLError('line %d: unexpected %r'%(ln,v))
        while 1:
            if s.eat('.'):
                if s.c[0]!='id':raise GMLError('line %d: bad field'%ln)
                a=('dot',a,s.c[1]);s.i+=1
            elif s.eat('['):
                acc=s.c[1] if s.c[1] in('@','|','?','#') else ''
                if acc:s.i+=1
                r=[s.expr()]
                while s.eat(','):r.append(s.expr())
                s.need(']');a=('idx',a,r,acc)
            elif s.c[0]=='op' and s.c[1] in('++','--') and s.t[s.i+1][1] in(']',')',',',';'):a=('postinc',s.c[1],a);s.i+=1
            else:return a
def parse(src):return P(src).program()
def walk(n):
    if isinstance(n,tuple):
        if n and isinstance(n[0],str):yield n
        for x in n:yield from walk(x)
    elif isinstance(n,list):
        for x in n:yield from walk(x)

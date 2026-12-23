# Prints the kernel.c kpatch lines for the three sensitivity sliders (Look, ADS, Scope) of the game's Look/Aim options page.
# Options.flipSticks / flipTriggers (unused: Flip Control Options is the Key Bindings page) become Slider objects whose fs is their own label's name;
# the page lists sensitivity, flipSticks, flipTriggers, invertX, invertY (five rows fill the screen; lookAcceleration, for a stick only, had to go). Use: python tools\sensmenu.py (menu files in game\updated\FrontEnd)
import sys,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import gfxabc as g
def v(n):
    o=b''
    while True:
        o+=bytes([n&127|(128 if n>127 else 0)]); n>>=7
        if not n: return o
root=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','game','updated','FrontEnd')
for f in ('Menu_Main','Menu_Pause_SP','Menu_Pause_MP'):
    d=open(os.path.join(root,f+'.gfx'),'rb').read()
    for t,p,l in g.tags(d):
        if t not in(72,82): continue
        q=d.index(b'\0',p+4)+1 if t==82 else p
        a=g.ABC(d[q:p+l],q)
        if 'flipSticks' in a.mn: break
    by=a.b; M=lambda n:v(a.mn.index(n)); S=lambda n:b'\x2c'+v(a.str.index(n)); G=lambda n:b'\x66'+M(n); P=lambda n:b'\x61'+M(n)
    def out(at,was,new):
        assert by[at:at+len(was)]==was and len(new)<=len(was),(f,hex(at),len(new),len(was)); new+=b'\x02'*(len(was)-len(new))
        print('    { "%s.gfx", 0x%X, %d, "%s", "%s" },'%(f.lower(),q+at,len(was),was.hex(),new.hex()))
    def one(pat,after=0):
        i=by.find(pat,after); assert i>=0,(f,pat.hex()); return i
    lab={'flipSticks':'UI_LABEL_FLIPANALOGSTICKS','flipTriggers':'UI_LABEL_FLIPTRIGGERS'}
    T,SL=M('Toggle'),M('Slider'); assert len(T)==len(SL)
    for n in lab:
        w=M(n)+b'\0\0'+T+b'\0'; i=one(w); assert by.find(w,i+1)<0; out(i,w,M(n)+b'\0\0'+SL+b'\0')                    # the slot's type
        # constructor: this; findpropstrict C; constructprop C,0; initproperty n
        mk=lambda c,n:b'\xd0\x5d'+c+b'\x4a'+c+b'\0\x68'+M(n)
        TC=[v(k) for k,x in enumerate(a.mn) if x=='Toggle']; SC=[v(k) for k,x in enumerate(a.mn) if x=='Slider']
        w=[mk(c,n) for c in TC if by.find(mk(c,n))>=0]; r=[c for c in SC if by.find(mk(c,'sensitivity'))>=0]; assert len(w)==1 and len(r)==1
        out(one(w[0]),w[0],mk(r[0],n))
    st=one(b'\xd0'+G('flipSticks')+S(lab['flipSticks'])); en=one(b'\xd0'+G('cycleWeapons')+S('UI_LABEL_QUICKSELECTCYCLESWEAPONS'),st)
    # the multinames of nameID and fs as the sensitivity slider's own code uses them
    sx=one(b'\xd0'+G('sensitivity')+S('UI_LABEL_LOOKSENSITIVITY')); z=sx+len(b'\xd0'+G('sensitivity')+S('UI_LABEL_LOOKSENSITIVITY')); nl=1
    while by[z+nl]&128: nl+=1
    nid=by[z:z+nl+1]; y=z+nl+1; h=b'\xd0'+G('sensitivity')+S('setlooksensitivity'); assert by[y:y+len(h)]==h; y+=len(h); nl=1
    while by[y+nl]&128: nl+=1
    fs=by[y:y+nl+1]; assert nid[0]==fs[0]==0x61
    out(st,by[st:en],b''.join(b'\xd0'+G(n)+S(x)+nid+b'\xd0'+G(n)+S(x)+fs for n,x in lab.items()))
    # the page(s)
    # a name can stand in the pool more than once (as a class and as a property): take the one this page's code uses
    V=lambda n:[v(k) for k,x in enumerate(a.mn) if x==n]
    use=[(o,m,k,c,z) for o in V('o') for m in V('menuData') for k in V('options') for c in V('addSlider') for z in V('sensitivity') if by.find(b'\xd0\x66'+o+b'\xd0\x66'+m+b'\x66'+k+b'\x66'+z+b'\x4f'+c+b'\1')>=0]
    assert len(use)==1,(f,use); O,MD,OP,AS,SE=use[0]; USED={'sensitivity':SE,'o':O,'menuData':MD,'options':OP}
    AT=[c for c in V('addToggle') if any(by.find(b'\x66'+OP+b'\x66'+z+b'\x4f'+c+b'\1')>=0 for z in V('invertY'))]; assert len(AT)==1; AT=AT[0]
    for n in('lookAcceleration','invertX','invertY','flipSticks','flipTriggers'):
        r=[z for z in V(n) if by.find(b'\x66'+OP+b'\x66'+z+b'\x4f'+AT+b'\1')>=0]; assert len(r)==1,(f,n,r); USED[n]=r[0]
    BO=[(x,y) for x in V('options_backOut') for y in V('backOutFunction') if by.find(b'\x66'+O+b'\xd1\x66'+x+b'\x61'+y)>=0]; assert len(BO)==1; USED['options_backOut']=BO[0][0]; BF=b'\x61'+BO[0][1]
    old=G; G=lambda n:b'\x66'+USED[n] if n in USED else old(n)
    row=lambda n:b'\xd0'+G('o')+b'\xd0'+G('menuData')+G('options')+G(n)
    pos=0; cnt=0
    while True:
        i=by.find(row('sensitivity')+b'\x4f',pos)
        if i<0: break
        pos=i+1; cnt+=1; e=i+len(row('sensitivity')); addS=b'\x4f'+AS+b'\1'; assert by[e:e+len(addS)]==addS
        addT=b'\x4f'+AT+b'\1'; w=row('sensitivity')+addS+b''.join(row(n)+addT for n in('lookAcceleration','invertX','invertY'))
        back=b'\xd0'+G('o')+b'\xd1'+G('options_backOut')+BF; assert by[i-len(back):i]==back
        new=b'\xd0'+G('o')+b'\x2a\xd7\xd1'+G('options_backOut')+BF+b'\xd0'+G('menuData')+G('options')+b'\xd6'
        for n,c in(('sensitivity',addS),('flipSticks',addS),('flipTriggers',addS),('invertX',addT),('invertY',addT)): new+=b'\xd3\xd2'+G(n)+c
        out(i-len(back),back+w,new)
        # the body this lies in: scan for "method, max_stack, local_count, init_scope, max_scope, code_length" whose code holds i
        U=lambda p:g.u30(by,p); best=None
        for s in range(i-1,max(0,i-9000),-1):
            if by[s:s+2]!=b'\xd0\x30': continue
            for h in range(s-4,s-16,-1):
                try:
                    vals=[];p2=h
                    for _ in range(6): x,p2=U(p2); vals.append(x)
                except IndexError: continue
                if p2==s and i<s+vals[5]<=len(by) and vals[4]-vals[3]<10 and 0<vals[1]<20 and vals[2]<20 and vals[0]<len(by): best=(h,s,vals); 
            if best: break
        h,s,vals=best; print('    /* body header at %x: method %d, max_stack %d, locals %d, code %d */'%(q+h,vals[0],vals[1],vals[2],vals[5]))
    assert cnt

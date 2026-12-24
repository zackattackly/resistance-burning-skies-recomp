# Makes the kernel.c kpatch lines that let the game's List page be empty (Key Bindings, Graphics): List() highlighted row 0 whenever buttons were in use and stopped with an
# error when there was no row, so the page never got registered and no "back" could leave it. New: ... if there are rows. Same length. Use: emptylist.py FrontEnd-folder
import sys,re,subprocess,os
here=os.path.dirname(os.path.abspath(__file__))
for f in ("Menu_Main.gfx","Menu_Pause_SP.gfx","Menu_Pause_MP.gfx"):
    p=os.path.join(sys.argv[1],f); t=subprocess.run([sys.executable,os.path.join(here,"gfxscript.py"),p],capture_output=True,text=True).stdout.split("\n")
    i=next(k for k,l in enumerate(t) if l.startswith("#### List(), 4 arguments")); base=int(t[i].split()[-1],16); L=[]
    for l in t[i+1:]:
        if not l.strip(): break
        a,o=l.strip().split(" ",1); L.append((int(a),o))
    b=open(p,"rb").read(); assert b[0]==71
    k=next(n for n in range(len(L)) if L[n][1].startswith("getproperty usingTheTouchScreen"))-2; e=next(n for n in range(k,len(L)) if L[n][1].startswith("callpropvoid over"))+1
    raw=lambda n:b[base+L[n][0]:base+L[n+1][0]]; s=L[k][0]; end=L[e][0]
    find=lambda t,a=0:next(raw(n) for n in range(a,len(L)) if L[n][1].startswith(t))
    lp=max(n for n in range(k) if L[n][1].startswith("getproperty itemType")); it=raw(lp); ln=raw(lp+1); assert "length" in L[lp+1][1]
    mid=find("getproperty menuID"); la=find("pushstring 'List_Lobby_Large'"); sm=find("pushstring 'List_Lobby_Small'")
    parts=[raw(k)+raw(k+1)+raw(k+2),0x11,b"\xd2"+it+ln,0x12]+([] if "Pause" in f else [b"\xd2"+mid+la,0x13,b"\xd2"+mid+sm,0x13]); out=b""      # the pause menus have no lobby lists
    for q in parts:
        if isinstance(q,int): pos=len(out)+4; d=(end-s)-pos; out+=bytes([q])+d.to_bytes(3,"little",signed=True)
        else: out+=q
    fo=next(n for n in range(k,e) if L[n][1].startswith("initproperty focus"))-2      # this, pushbyte 0, initproperty focus
    gi=next(n for n in range(fo,e) if L[n][1].startswith("getproperty item"))
    out+=b"".join(raw(n) for n in range(fo,gi+1))+b"\x24\x00"+b"".join(raw(n) for n in range(gi+3,e))
    was=b[base+s:base+end]; assert len(out)<=len(was),(len(out),len(was)); out+=b"\x02"*(len(was)-len(out))
    print('    { "%s", 0x%X, %d, "%s", "%s" },'%(f.lower(),base+s,len(was),was.hex(),out.hex()))

    # the d-pad on a page without rows: updateFocus took row 0, failed and left the menu locked. In place of its debug trace: no rows = unlock and return
    i=next(k for k,l in enumerate(t) if l.startswith("#### List.updateFocus,")); base=int(t[i].split()[-1],16); L=[]
    for l in t[i+1:]:
        if not l.strip(): break
        a,o=l.strip().split(" ",1); L.append((int(a),o))
    k=next(n for n in range(len(L)) if L[n][1].startswith("getproperty tB"))-1; end=int(L[k+2][1].split("-> ")[1]); s=L[k][0]
    le=next(n for n in range(len(L)) if L[n][1].startswith("getproperty length")); d=next(n for n in range(len(L)) if L[n][1].startswith("callpropvoid disable"))
    a=b"\xd0"+raw(le-1)+raw(le)+b"\x11"; tail=b"\xd0"+raw(d-2)+raw(d-1)+raw(d)+b"\x47"; was=b[base+s:base+end]; assert "item" in L[le-1][1] and "menuMaster" in L[d-2][1]
    a+=(end-s-len(a)-3).to_bytes(3,"little"); out=a+tail; assert len(out)<=len(was); out+=b"\x02"*(len(was)-len(out))
    print('    { "%s", 0x%X, %d, "%s", "%s" },'%(f.lower(),base+s,len(was),was.hex(),out.hex()))

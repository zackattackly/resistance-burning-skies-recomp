"""Makes the menu patches of the choice page (New Game / New Game +) for kernel.c ngpatch, checked against the user's Menu_Main.gfx.
Use: menuchoice.py OUT.gfx  -> prints the C lines and writes a patched copy to look at with gfxscript.py (game data: scratch folder only)."""
import sys,re,os
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'); b=bytearray(open(R+'/game/updated/FrontEnd/Menu_Main.gfx','rb').read()); M=0xC4D0
def v(n):
    o=b''
    while 1:
        o+=bytes([n&127|(128 if n>127 else 0)]); n>>=7
        if not n: return o.hex()
# the string pool of the script
import struct
i=8+(5+4*(b[8]>>3)+7)//8+4; p=0      # the script block (tag 82), as gfxscript.py finds it
while i<len(b):
    h=struct.unpack_from("<H",b,i)[0]; i+=2; n=h&63
    if n==63: n=struct.unpack_from("<I",b,i)[0]; i+=4
    if h>>6==82 and b.find(b"singlePlayer_newGamePlusConfirm",i,i+n)>0: p=b.index(0,i+4)+1+4; break
    i+=n
def u():
    global p; r=s=0
    while 1:
        x=b[p]; p+=1; r|=(x&127)<<s; s+=7
        if x<128: return r
for _ in range(max(u(),1)-1): u()
for _ in range(max(u(),1)-1): u()
k=max(u(),1)-1; p+=8*k; st=['*']
for _ in range(u()-1): n=u(); st.append(b[p:p+n].decode('utf8','replace')); p+=n
PS=lambda s:'2c'+v(st.index(s))
print('/*',len(st),'strings */'); assert PS('Popup_NewGamePlus')=='2c8708'
mm='d066de03'; md='d066e104'; rm=mm+'4fdf0900'; tr='d066c304'; o='d0668b01'
item=lambda label,h:o+PS(label)+'d166'+h+'4f980702'
SPAGE='9707'; VIEW='9b07'; OPEN='ac07'; CHOICE='9c07'; ASK='9907'; BACK='ad07'
P=[]
def put(name,at,n,code,ret=0):
    c=len(code)//2; assert c+ret<=n,(name,c,n); new=code+'02'*(n-c-ret)+('47' if ret else ''); P.append((name,at,n,bytes(b[at:at+n]).hex(),new))
two=item('UI_LABEL_SINGLEPLAYER',OPEN)+item('UI_LABEL_MULTIPLAYER','9a07')
put('List_MainMenu_Retail: Single Player (choice page), Multiplayer',M+116,45,two)
put('List_MainMenu: the same',M+189,60,two)
put('List_MainMenu_TrialMode (never shown) -> the New Game + message',M+30,58,'d0'+PS('Dialogue')+PS('List_MainMenu_TrialMode')+'4f8d0102'+o+'2a'+PS('UI_DIALOG_TRIAL_MODE')+'619d07'+'2a'+PS('UI_DIALOG_TRIAL_MODE_BD')+'61a007'+'2a'+PS('UI_DIALOGUE_LABEL_YES')+'d166'+VIEW+'4f9f0702'+PS('UI_DIALOGUE_LABEL_NO')+'d1669e074f9f0702')
put('List_MPLevelSelect (never shown) -> the choice page',M+1400,108,'d0'+PS('List_MPLevelSelect')+'4f8f0101'+o+PS('UI_HEADER_SINGLEPLAYER')+'61a107'+o+'d166a20761a307'+o+'d166a40761a507'+o+'d166'+BACK+'61a707'+item('UI_LABEL_NEWGAME',SPAGE)+item('UI_LABEL_VIEWEULA',ASK))
put('singlePlayer_demo -> main menu Single Player: go to the choice page',0x1327B,57,'d030'+rm+tr+'2401d066'+CHOICE+'4ffc0902',1)
put('f_unlockAllCheat -> draw the choice page',0x10C6E,176,'d030'+rm+'d066b0042c294fdd0901d0669a042661c309d066da042c2b4fe10901'+mm+md+PS('List_MPLevelSelect')+'462e014fd70901'+tr+'24ffd066f7034ffc0902',1)
put('mainMenu_multiplayerLocked -> New Game +: show the message',0x12166,35,'d030'+mm+md+PS('List_MainMenu_TrialMode')+'462e014fd70901',1)
n=b.index(0x47,0x10DD9+20)+1-0x10DD9; print('/* f_mpCheat0',n,bytes(b[0x10dd9:0x10dd9+n+8]).hex(),'*/')
put('f_mpCheat0 -> back from the choice page to the main menu',0x10DD9,n,'d030'+tr+'2401d066a2044ffc0902',1)
put('singlePlayer_backOut: to the choice page',0x1324A,40,'d030'+tr+'2401d066'+CHOICE+'4ffc0902',1)
for q in P:
    print('    /* %s */\n    { 0, 0x%X, %d, "%s", "%s" },'%q); b[q[1]:q[1]+q[2]]=bytes.fromhex(q[4])
open(sys.argv[1],'wb').write(b)

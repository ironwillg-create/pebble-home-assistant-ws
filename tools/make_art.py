"""python tools/make_art.py <out dir> <folder with mdi.css and mdi.ttf>

MDI 7.4.47 (Apache-2.0): @mdi/font on npm, css/materialdesignicons.css and fonts/*.ttf. Copy lamp_tile.bin and
icons.bin to resources/data, dash_art.h to src/simply, icons.json into ICONS in DashboardPage.js. lamp_card is
the full-screen size Will passed on (261230-still-sand); the app does not ship it.

Draws the lamp animation and packs the icon set for the dashboard.

lamp_card.bin / lamp_tile.bin: u16 w, u16 h, u16 nframes, u32 offsets[n+1], then frames.
A frame is run-length coded, one byte per run: (run-1)<<4 | colour index. The watch decodes one frame
at a time into one bitmap, so an animation costs one frame of RAM however long it is.
icons.bin: u16 w, u16 h, u16 n, then 2-bit coverage masks (tinted on the watch).
"""
import math,struct,sys,re,os
from PIL import Image,ImageDraw,ImageFont
OUT=HERE=sys.argv[1]; MDI=sys.argv[2]
CLEAR,INK,SHADE_OFF,SHADE,CORE,RAY,GLOW,BODY,RED,DIM,WHITE,GREY=range(12)
VIEW={CLEAR:(255,255,255),INK:(0,0,0),SHADE_OFF:(170,170,170),SHADE:(255,170,0),CORE:(255,255,85),RAY:(255,170,0),GLOW:(255,255,170),BODY:(85,85,85),RED:(255,0,0),DIM:(170,85,0),WHITE:(255,255,255),GREY:(170,170,170)}
def flat(): return [c for i in range(256) for c in VIEW.get(i,(0,0,0))]
def out_back(t,s=1.9): t-=1; return t*t*((s+1)*t+s)+1
def span(i,a,b): return max(0.,min(1.,(i-a)/float(b-a)))
class C:
    def __init__(s,size,ink):
        s.k=size/64.; s.im=Image.new('P',(size,size),CLEAR); s.im.putpalette(flat()); s.d=ImageDraw.Draw(s.im); s.ink=ink; s.rot=0; s.dx=0; s.sy=1.
    def T(s,p):
        x,y=p; y=58+(y-58)*s.sy; a=math.radians(s.rot); X,Y=x-32,y-58
        return ((32+X*math.cos(a)-Y*math.sin(a)+s.dx)*s.k,(58+X*math.sin(a)+Y*math.cos(a))*s.k)
    def line(s,a,b,c,w):
        a,b=s.T(a),s.T(b); W=max(1,round(w*s.k)); s.d.line([a,b],fill=c,width=W)
        if W>2:
            for x,y in(a,b): s.d.ellipse([x-W/2+.5,y-W/2+.5,x+W/2-.5,y+W/2-.5],fill=c)
    def poly(s,pts,f,w=3):
        s.d.polygon([s.T(p) for p in pts],fill=f)
        for a,b in zip(pts,pts[1:]+pts[:1]): s.line(a,b,INK,w*s.ink)
    def ell(s,cx,cy,rx,ry,f,w=3):
        x,y=s.T((cx,cy)); W=round(w*s.k*s.ink) if w else 0
        s.d.ellipse([x-rx*s.k,y-ry*s.k,x+rx*s.k,y+ry*s.k],fill=f,outline=INK if W else None,width=W)
# rays leave the shade like the halo in Intake's prayer animation
RAYS=[(-150,24,7),(-120,21,8),(-90,20,8),(-60,21,8),(-30,24,7),(178,23,6),(2,23,6)]
def lamp(size,pull=0,swing=0,lit=0,rays=0,glow=0,rot=0,sy=1,cross=0,dx=0,ink=1.):
    c=C(size,ink); c.rot=rot; c.sy=sy; c.dx=dx
    if glow>0: c.ell(32,58,24*glow,5*glow,GLOW,0)
    c.ell(32,57,12,3.6,BODY); c.line((32,40),(32,55),INK,6*ink if ink>1 else 6); c.line((32,40),(32,55),BODY,1.6)
    top=43; end=(44+swing,top+8+pull)
    c.line((44,38),end,INK,2); c.ell(end[0],end[1],2.6,2.6,RED if False else CORE if lit>1 else BODY,1.6)
    f={0:SHADE_OFF,1:DIM,2:SHADE,3:CORE}[lit]; q=[(24,16),(40,16),(49,39),(15,39)]
    c.poly(q,f)
    if lit==3: c.d.polygon([c.T(p) for p in[(28,20),(31,20),(28,35),(21,35)]],fill=WHITE)
    if rays>0:
        for a,r,l in RAYS:
            r0=r+(1-min(1,rays))*-3; L=l*rays; A=math.radians(a); p=(32+r0*math.cos(A),30+r0*.92*math.sin(A)); e=(32+(r0+L)*math.cos(A),30+(r0+L)*.92*math.sin(A)); c.line(p,e,RAY,3)
    if cross>0:
        c.rot=0; k=8*cross; cx,cy=47,19; c.ell(cx,cy,k+3.4,k+3.4,RED,2.4); j=k*.52
        c.rot=0; c.line((cx-j,cy-j),(cx+j,cy+j),WHITE,2.6); c.line((cx-j,cy+j),(cx+j,cy-j),WHITE,2.6)
    return c.im
def frames(size,ink=1.):
    L=lambda **k: lamp(size,ink=ink,**k); F={}
    F['off0']=[L()]; F['on0']=[L(lit=3,rays=1,glow=1)]
    # sent: the cord is held down and trembles. Nothing lights: nothing has happened yet.
    F['pend_on']=[L(pull=p,swing=s,sy=y) for p,s,y in[(3,0,.99),(7,0,.96),(8,1,.96),(7,0,.97),(8,-1,.96),(7,0,.97)]]
    F['pend_off']=[L(pull=p,swing=s,sy=y,lit=3,rays=r,glow=1) for p,s,y,r in[(3,0,.99,1),(7,0,.96,.9),(8,1,.96,.75),(7,0,.97,.9),(8,-1,.96,.75),(7,0,.97,.9)]]
    # confirmed on: cord flies up, one flicker, light, rays overshoot and settle
    on=[]
    for i in range(12):
        sw=4*math.cos(i*1.5)*.72**i; lit=[0,2,0,2,3,3,3,3,3,3,3,3][i]; r=out_back(span(i,3,8)) if i>3 else 0
        if i>=8: r=[1.12,1.04,.95,1][i-8]
        on.append(L(pull=[-4,-3,1,0][i] if i<4 else 0,swing=sw,lit=lit,rays=r,glow=min(1,span(i,3,7)*1.1),sy=[1.05,1.03,.98,1,1.05,1.02,1,1,1,1,1,1][i]))
    F['on']=on
    off=[]
    for i in range(9):
        sw=4*math.cos(i*1.5)*.7**i
        off.append(L(pull=[-4,-3,1][i] if i<3 else 0,swing=sw,lit=[3,2,2,1,1,0,0,0,0][i],rays=[1.1,.6,.25,0,0,0,0,0,0][i],glow=[1,.8,.55,.3,0,0,0,0,0][i],sy=[1.04,1.02,.97,.99,1,1,1,1,1][i]))
    F['off']=off
    sh=[-9,8,-7,5,-3,2,0,0,0]; x=[0,0,.5,1.12,1.06,.95,1,1,1]
    F['fail_off']=[L(rot=a,swing=-a/2,cross=k) for a,k in zip(sh,x)]
    F['fail_on']=[L(rot=a,swing=-a/2,cross=k,lit=3,glow=1) for a,k in zip(sh,x)]
    return F
ORDER=['off0','on0','pend_on','pend_off','on','off','fail_off','fail_on']
def rle(im):
    p=list(im.getdata()); o=bytearray(); i=0
    while i<len(p):
        n=1
        while n<16 and i+n<len(p) and p[i+n]==p[i]: n+=1
        o.append((n-1)<<4|p[i]); i+=n
    return bytes(o)
def pack(size,name,ink=1.):
    F=frames(size,ink); fs=[f for k in ORDER for f in F[k]]; d=[rle(f) for f in fs]; off=[6+4*(len(fs)+1)]
    for x in d: off.append(off[-1]+len(x))
    open(f'{OUT}/{name}.bin','wb').write(struct.pack('<HHH',size,size,len(fs))+struct.pack(f'<{len(off)}I',*off)+b''.join(d))
    n=0; idx={}
    for k in ORDER: idx[k]=(n,len(F[k])); n+=len(F[k])
    print(name,len(fs),'frames',off[-1],'bytes',idx); return F,idx
F,idx=pack(112,'lamp_card'); G,_=pack(40,'lamp_tile',1.1)
S=Image.new('RGB',(12*114,8*114),'white')
for r,k in enumerate(ORDER):
    for c,f in enumerate(F[k]): S.paste(f.convert('RGB'),(c*114,r*114))
S.save(HERE+'/lamp_card.png')
S=Image.new('RGB',(12*46,8*46),'white')
for r,k in enumerate(ORDER):
    for c,f in enumerate(G[k]): S.paste(f.convert('RGB'),(c*46,r*46))
S.resize((12*92,8*92),Image.NEAREST).save(HERE+'/lamp_tile.png')
# ---- icons: Material Design Icons (Apache-2.0), the set Home Assistant itself uses
ICONS=['lamp','ceiling-light','fire','movie-open','blinds-open','blinds','music','robot-vacuum','stove','fridge','snowflake','shield-home','server-network-off','monitor','flash','weather-night','book-open-variant','weather-sunset-up','thermometer','water-percent','washing-machine','tumble-dryer','garage','garage-open','light-flood-down','wifi','microphone','cellphone-sound','cog','bullhorn','power','palette','home','sofa','silverware-fork-knife','table-chair','desk','bed','stairs-down','car','dots-horizontal','alert','refresh','play','help','led-strip-variant','wall-sconce-flat','package-variant','format-list-bulleted','home-lightning-bolt']
css=open(MDI+'/mdi.css',encoding='utf8').read(); W=30
f=ImageFont.truetype(MDI+'/mdi.ttf',W*4); o=bytearray(); prev=Image.new('RGB',(10*34,6*34),(85,85,85))
for n,name in enumerate(ICONS):
    m=re.search(r'\.mdi-'+name+r'::before\s*\{\s*content:\s*"\\([0-9A-F]+)"',css)
    if not m: sys.exit('no icon '+name)
    im=Image.new('L',(W*4,W*4)); ch=chr(int(m[1],16)); b=f.getbbox(ch); ImageDraw.Draw(im).text(((W*4-b[2]-b[0])/2,(W*4-b[3]-b[1])/2),ch,fill=255,font=f)
    im=im.resize((W,W),Image.BOX); q=[min(3,(v+42)//85) for v in im.getdata()]
    for y in range(W):
        row=q[y*W:y*W+W]+[0]*(32-W)
        for i in range(0,32,4): o.append(row[i]<<6|row[i+1]<<4|row[i+2]<<2|row[i+3])
    prev.paste((255,255,255),((n%10)*34+2,n//10*34+2),im)
open(f'{OUT}/icons.bin','wb').write(struct.pack('<HHH',W,W,len(ICONS))+bytes(o)); prev.save(HERE+'/icons.png'); print('icons',len(o))
open(f'{OUT}/dash_art.h','w').write('// generated by make_art.py\n#pragma once\n'+''.join(f'#define F_{k.upper()} {a}\n#define N_{k.upper()} {b}\n' for k,(a,b) in idx.items()))
open(f'{OUT}/icons.json','w').write(__import__('json').dumps({n:i for i,n in enumerate(ICONS)}))

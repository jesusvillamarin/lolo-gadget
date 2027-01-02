# Dibuja los iconos de la mascota: assets/iconos.bin (pixeles) y main/iconos.h (indice). Uso: uv run --with pillow tools/iconos.py [VISTA.png]
import math, os, re, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter
K=8; root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROJO,ROSA,AZUL,CIELO,AMAR,VERDE,NAR,VIO,BLA,CAFE,OSC='#ff2f6e','#ff86b0','#3f8bea','#86d4ff','#ffd23a','#57d38c','#ff8a3c','#b58cff','#ffffff','#b06a3c','#2c2260'
CREMA,PIEL,MORA,HOJA='#ffe3bd','#f4b183','#7a55e0','#2fb56f'

# ---------------------------------------------------------------- figuras: listas de poligonos
def rgb(c): return tuple(int(c[i:i+2],16) for i in (1,3,5)) if isinstance(c,str) else c
def mez(a,b,t): return tuple(round(x+(y-x)*t) for x,y in zip(rgb(a),rgb(b)))
def mv(s,dx=0,dy=0,k=1,r=0,kx=1):     # escala, gira (grados) y mueve
    c,q=math.cos(math.radians(r))*k,math.sin(math.radians(r))*k
    return [[(x*kx*c-y*q+dx,x*kx*q+y*c+dy) for x,y in p] for p in s]
def el(x,y,a,b=None,r=0): b=b or a; return mv([[(a*math.cos(i*math.pi/36),b*math.sin(i*math.pi/36)) for i in range(72)]],x,y,1,r)
def ca(x0,y0,x1,y1,q=0,r=0):          # caja de esquinas redondas
    w,h=(x1-x0)/2,(y1-y0)/2; q=min(q,w,h); p=[]
    for i,(sx,sy) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))): p+=[(sx*(w-q)+q*math.cos((i*90+j*9)*math.pi/180),sy*(h-q)+q*math.sin((i*90+j*9)*math.pi/180)) for j in range(11)]
    return mv([p],(x0+x1)/2,(y0+y1)/2,1,r)
def pa(d):                            # camino como en SVG: M L Q C Z, todo absoluto
    s=[]
    for c,n in re.findall(r'([MLQCZ])([^MLQCZ]*)',d):
        v=[float(x) for x in n.replace(',',' ').split()]; v=list(zip(v[::2],v[1::2]))
        if c=='M': s.append([v[0]]); v=v[1:]; c='L'
        if c=='L': s[-1]+=v
        g={'Q':2,'C':3}.get(c)
        for i in range(0,len(v),g) if g else ():
            b=[s[-1][-1]]+v[i:i+g]
            for j in range(1,21):
                q=b; t=j/20
                while len(q)>1: q=[(m[0]+(n[0]-m[0])*t,m[1]+(n[1]-m[1])*t) for m,n in zip(q,q[1:])]
                s[-1].append(q[0])
    return s
def tr(s,w,w2=None,cierra=False):     # trazo de puntas redondas; w2 = grosor al final
    o=[]
    for p in pa(s) if isinstance(s,str) else s:
        p=p+[p[0]] if cierra else p; n=max(1,len(p)-1); w2=w if w2 is None else w2
        for i,(a,b) in enumerate(zip(p,p[1:])):
            u,v=(w+(w2-w)*i/n)/2,(w+(w2-w)*(i+1)/n)/2; l=math.hypot(b[0]-a[0],b[1]-a[1]) or 1; x,y=(a[1]-b[1])/l,(b[0]-a[0])/l
            o+=[[(a[0]+x*u,a[1]+y*u),(b[0]+x*v,b[1]+y*v),(b[0]-x*v,b[1]-y*v),(a[0]-x*u,a[1]-y*u)]]+el(*a,u)+el(*b,v)
    return o
def es(x,y,R,k=.55,n=5,r=0): return mv([[((R if i%2==0 else R*k)*math.sin(i*math.pi/n),-(R if i%2==0 else R*k)*math.cos(i*math.pi/n)) for i in range(2*n)]],x,y,1,r)
def co(x,y,s,r=0): return mv([[(math.sin(t)**3,-(13*math.cos(t)-5*math.cos(2*t)-2*math.cos(3*t)-math.cos(4*t))/16-.08) for t in (i*math.pi/60 for i in range(120))]],x,y,s,r)
def lu(x,y,R,r=-40,D=.55,q=.82):      # luna creciente abierta hacia el angulo r
    a=math.acos((1+D*D-q*q)/(2*D)); b=math.atan2(math.sin(a),math.cos(a)-D); N=40
    p=[(math.cos(t),math.sin(t)) for t in (a+(2*math.pi-2*a)*i/N for i in range(N+1))]
    return mv([p+[(D+q*math.cos(t),q*math.sin(t)) for t in (2*math.pi-b-(2*math.pi-2*b)*i/N for i in range(N+1))]],x,y,R,r)
def ej(s,e=50): return s+[[(2*e-x,y) for x,y in p] for p in s]      # con su reflejo
def gota(x,y,s): return mv(pa('M0 -1 C.3 -.5 .7 -.1 .7 .35 C.7 .8 .35 1 0 1 C-.35 1 -.7 .8 -.7 .35 C-.7 -.1 -.3 -.5 0 -1 Z'),x,y,s)

class L:
    """Lienzo de n px. Coordenadas de 0 a 100, o pixeles alrededor de o=(x,y)."""
    def __init__(s,n,o=None): s.n=n; s.u=K*(1 if o else n/100); s.o=o or (0,0); s.im=Image.new('RGBA',(n*K,n*K),(0,0,0,0))
    def masc(s,f,g,box):
        m=Image.new('L',(box[2]-box[0],box[3]-box[1])); d=ImageDraw.Draw(m)
        for p in f:
            q=[((x+s.o[0]/(s.u/K))*s.u-box[0],(y+s.o[1]/(s.u/K))*s.u-box[1]) for x,y in p]; d.polygon(q,fill=255)
            if g:
                w=g*s.u
                d.line(q+q[:1],fill=255,width=round(2*w))
                for x,y in q: d.ellipse([x-w,y-w,x+w,y+w],fill=255)
        return m
    def f(s,f,c,g=0,luz=.5,som=.5,d=None,a=1,en=None,me=None):      # g engorda y redondea; en recorta; me resta
        X=[(p[0]+s.o[0]/(s.u/K))*s.u for q in f for p in q]; Y=[(p[1]+s.o[1]/(s.u/K))*s.u for q in f for p in q]; e=g*s.u; lado=min(max(X)-min(X),max(Y)-min(Y))+2*e
        d=(d*s.u if d is not None else min(max(.09*lado,.8*K),5*K)); z=int(3*d+e+4)
        box=(int(min(X))-z,int(min(Y))-z,int(max(X))+z,int(max(Y))+z); m=s.masc(f,g,box)
        for o,inv in ((en,0),(me,1)):
            if o: o,h=o if isinstance(o,tuple) else (o,0); t=s.masc(o,h,box); m=ImageChops.multiply(m,ImageChops.invert(t) if inv else t)
        t=Image.new('RGB',m.size,rgb(c)); q=round(d)
        for k,v,col in ((1,luz,mez(c,BLA,.75)),(-1,som,tuple(round(x*.6+y*.25) for x,y in zip(rgb(c),(70,10,130))))):
            if v: b=ImageChops.subtract(m,ImageChops.offset(m,q*k,q*k)).filter(ImageFilter.GaussianBlur(d*.6)).point(lambda x:int(x*v)); t.paste(col,(0,0),b)
        t.putalpha(m.point(lambda x:int(x*a))); s.im.alpha_composite(t,(max(box[0],0),max(box[1],0)),(max(-box[0],0),max(-box[1],0))); return s
    def p(s,f,c,g=0,a=1,**k): return s.f(f,c,g,0,0,a=a,**k)        # plano, sin volumen
    def b(s,x,y,w,h,r=-35,a=.85): return s.p(el(x,y,w,h,r),BLA,a=a)      # brillo
    def cara(s,x,y,k,c=OSC,sep=1,boca=1):                          # ojitos y sonrisa
        for i in (-1,1): s.p(el(x+i*k*sep,y,k*.3,k*.38),c); s.p(el(x+i*k*sep-k*.09,y-k*.14,k*.11),BLA)
        return s.p(tr(f'M{x-k*.45*boca} {y+k*.35} Q{x} {y+k*1.05} {x+k*.45*boca} {y+k*.35}',k*.2),c)
    def gira(s,r): s.im=s.im.rotate(r,Image.BICUBIC); return s
    def borde(s,w=2.6,c=BLA):                                      # orilla blanca de calcomania
        r=w*K; m=s.im.getchannel('A'); m=m.filter(ImageFilter.GaussianBlur(r*.75)).point(lambda v:max(0,min(255,(v-22)*14)))
        t=Image.new('RGBA',s.im.size,rgb(c)+(0,)); t.putalpha(m); t.alpha_composite(s.im); s.im=t; return s

# ---------------------------------------------------------------- piezas que se repiten
def nube(x,y,k): return mv(el(-.5,.12,.38)+el(0,-.14,.5)+el(.52,.1,.4)+ca(-.88,.02,.92,.5,.24),x,y,k)
def nota1(x,y,k): return mv(el(-.28,.66,.36,.28,-20)+tr('M0 .6 L0 -.8',.16)+pa('M-.08 -.88 C.1 -.4 .62 -.36 .5 .2 C.44 -.1 .2 -.2 -.02 -.24 Z'),x,y,k)
def nota2(x,y,k): return mv(el(-.62,.62,.32,.25,-20)+el(.5,.44,.32,.25,-20)+tr('M-.38 .58 L-.38 -.6 M.74 .4 L.74 -.78',.15)+pa('M-.45 -.66 L.81 -.88 L.81 -.5 L-.45 -.28 Z'),x,y,k)
def copo(x,y,k,w=.17): return mv([p for i in range(6) for p in mv(tr('M0 0 L0 -.9 M-.3 -.78 L0 -.5 L.3 -.78',w),r=60*i)],x,y,k)
def chispa(x,y,k): return [[(x+k*(1 if i%8==0 else .32)*math.cos(i*math.pi/8+math.pi/2*0),y+k*(1 if i%4==0 else .3)*math.sin(i*math.pi/8)) for i in range(0,16,2)]]
def burbuja(l,x,y,r,c,a=.5):
    l.p(el(x,y,r),c,a=a); l.f(el(x,y,r),mez(c,BLA,.25),me=el(x,y,r*.84),luz=.3,som=.2); l.p(tr(pa(f'M{x-r*.62} {y-r*.02} Q{x-r*.58} {y-r*.56} {x-r*.06} {y-r*.62}'),r*.17),BLA); return l.p(el(x+r*.42,y+r*.42,r*.11),BLA,a=.8)
def espuma(l,c): 
    for x,y,r in c: l.f(el(x,y,r),'#f2fbff',som=.35)
def auricular(x,y,k,r=0): return mv(tr('M-.62 -.3 Q0 -.72 .62 -.3',.34)+ca(-.9,-.42,-.42,.16,.16)+ca(.42,-.42,.9,.16,.16),x,y,k,r)
def hojas(l,x,y,k,c=VERDE):           # dos hojas que salen de un tallo
    for m,g in ((1,0),(-1,6)):
        h=mv(pa('M0 0 C.1 -.55 .6 -.75 1.05 -.66 C1 -.15 .6 .18 0 0 Z'),x,y,k,g,m); l.f(h,c,.5); l.p(mv(tr('M.12 -.08 Q.45 -.22 .78 -.48',.05),x,y,k,g,m),HOJA,a=.8)

# ---------------------------------------------------------------- los nueve de siempre
def manzana(n,mordida=0):
    l=L(n); M={0:[],1:el(92,46,19)+el(97,66,17),2:el(90,40,24)+el(95,70,24)+el(8,44,23)+el(6,76,22)}[mordida]
    l.f(tr('M50 36 Q50 22 56 12',7),CAFE); l.f(pa('M55 25 C58 8 74 4 88 9 C86 24 72 32 55 25 Z'),VERDE)
    l.f(pa('M50 34 C36 20 8 26 9 56 C10 80 28 96 40 93 C46 91 54 91 60 93 C72 96 90 80 91 56 C92 26 64 20 50 34 Z'),'#ff3b5c',me=M)
    if mordida<2: l.b(25,46,6,11,25)
    else: l.b(40,42,4,8,25)
    return l
def pelota(n):
    l=L(n); B=el(50,50,43)
    for i,c in enumerate((AMAR,ROJO,CIELO,BLA,VERDE,NAR)): l.p([[(50,50)]+[(50+46*math.cos(math.radians(i*60-20+j*6)),50+46*math.sin(math.radians(i*60-20+j*6))) for j in range(11)]],c,.3,en=B)
    l.f(el(50,50,10),BLA); t=L(n).f(B,BLA); h=Image.new('RGBA',t.im.size,(40,0,90,0)); h.putalpha(ImageChops.multiply(t.im.getchannel('A'),ImageChops.invert(t.im.convert('L')).point(lambda v:min(255,v*2)))); l.im.alpha_composite(h); l.b(30,27,10,6); return l
def luna(n): l=L(n); l.f(lu(46,54,43),'#9dbdff',1); l.f(es(74,28,15),'#ffe58a',2.5); return l.b(18,46,3.5,9,12,.6)
def estrella(n): l=L(n); l.f(es(50,54,41),AMAR,6); return l.b(36,42,8,4.5,-30)
def corazon(n): l=L(n); l.f(co(50,50,42),'#ff4d84',3); return l.b(27,32,9,6)
def borrar(n):
    l=L(n); l.f(pa('M10 50 L35 22 L88 22 L88 78 L35 78 Z'),BLA,5,som=.3); return l.p(tr('M49 38 L73 62 M49 62 L73 38',9),OSC)
def cerrar(n): return L(n).f(tr('M20 20 L80 80 M20 80 L80 20',15),BLA,som=.25)

# ---------------------------------------------------------------- menus
def burbujas(n): l=L(n); burbuja(l,39,59,33,CIELO); burbuja(l,76,29,20,ROSA); return burbuja(l,81,77,13,AMAR)
def estatua(n):
    l=L(n); l.f(nota2(44,42,40),ROJO,1); l.b(16,64,5,3,-20); C=copo(70,70,22); l.f(el(70,70,27),BLA,som=.25); return l.f(C,'#3fa4f5',.5,som=.2)
def respira(n):
    l=L(n); l.f(nube(36,40,35),'#e6f4ff',1,som=.45)
    for x in (24,42): l.p(tr(f'M{x-4.5} 38 Q{x} 43 {x+4.5} 38',2.8),OSC)
    l.p(el(17,47,4.5,3.2),ROSA,a=.8); l.p(el(49,47,4.5,3.2),ROSA,a=.8); l.p(el(34,49,3.4,3.8),OSC)
    for d in ('M30 74 L72 74 C88 74 90 56 78 55 C70 55 69 65 76 65','M44 84 L62 84 C74 84 74 96 64 94','M12 74 L18 74'): l.f(tr(d,6.5),CIELO,som=.3)
    return l
def rutina(n):
    l=L(n); l.f(ca(20,14,80,94,10),AZUL); l.f(ca(27,23,73,87,5),BLA,som=.25); l.f(ca(37,8,63,23,6),AMAR)
    for i,c in enumerate((VERDE,VERDE,None)):
        y=37+i*18; l.p(el(38,y,6.6),c or '#d5dcf2')
        if c: l.p(tr(f'M35 {y} L37.5 {y+2.8} L41.5 {y-2.5}',2.4),BLA)
        l.p(tr(f'M51 {y} L66 {y}',5.5),'#b9c4e6')
    l.f(es(20,24,17,.66,10),NAR,1); l.f(el(20,24,10),AMAR); l.f(lu(79,78,17),'#9dbdff',1.2); return l
def disfraz(n):                       # carita de fiesta: gorro y gafas de estrella
    l=L(n); l.f(el(50,64,33),AMAR); H=(pa('M50 12 L67 35 Q50 27 33 35 Z'),2); l.f(H[0],VIO,2); l.p(tr('M30 20 L70 32',4.5),BLA,en=H)
    l.f(es(50,12.5,9.5,.6,8),ROJO,1); l.f(tr('M32 36 Q50 27 68 36',6),BLA,som=.3); l.p(tr('M38 80 Q50 91 62 80',4.5),OSC); l.p(tr('M44 60 L56 60',5),ROJO)
    for x in (30,70): l.f(es(x,62,13.5,.64),ROJO,5); l.p(es(x,62,10.5,.64),BLA,1.5)
    return l
def album(n):
    l=L(n); l.f(ca(17,14,90,92,8),'#dfe5fb',som=.5); l.f(ca(12,8,84,86,9),MORA); l.f(ca(12,8,26,86,8),VIO); l.f(es(55,42,20,.58),AMAR,4.5); l.b(47,35,5,3)
    l.f(co(41,73,7.5),ROJO,1); l.f(el(69,72,8),VERDE); return l

# ---------------------------------------------------------------- pequenos
def mochila(n,rica=False):
    l=L(n); l.f(tr('M38 20 C38 4 62 4 62 20',7),NAR)
    l.f(ca(8,48,26,82,8),NAR); l.f(ca(74,48,92,82,8),NAR); l.f(pa('M18 40 C18 8 82 8 82 40 L82 84 C82 92 78 94 72 94 L28 94 C22 94 18 92 18 84 Z'),ROJO)
    l.f(ca(28,56,72,86,8),ROSA); l.p(tr('M32 66 L68 66',3),ROJO); l.f(ca(45,61,55,73,4),AMAR); l.p(tr('M30 42 Q50 48 70 42',3.2),'#b5164a')
    if rica: l.f(es(50,31,7,.58),AMAR,2); l.f(co(62,78,4),ROJO,.5)
    return l.b(28,26,4,8,35)
def sobre(n):
    l=L(n); l.f(ca(6,20,94,84,9),'#eef3ff',som=.45); l.p(tr('M12 78 L38 54 M88 78 L62 54',3),'#b9c4e6'); l.f(pa('M11 24 L89 24 L54 56 Q50 59 46 56 Z'),BLA,3,som=.6); l.f(co(50,56,17),ROJO,2); return l.b(41,50,4,2.6)
def casa(n): return L(n).f(pa('M50 12 L90 48 L10 48 Z')+ca(22,42,78,88,5)+ca(68,16,78,40,1),BLA,4,som=.3,me=ca(41,60,59,96,7))
def listo(n): return L(n).f(el(50,50,46),'#3cc97b').f(tr('M28 52 L44 68 L73 35',13),BLA,som=.25)
def nota(n): return L(n).f(nota1(46,50,47),AMAR,2)
def copito(n): return L(n).f(copo(50,50,47,.16),'#9fe0ff',1,som=.3)
def zeta(n): return L(n).f(tr('M24 20 L76 20 L24 80 L76 80',17),'#9dbdff')
def paso(n):
    l=L(n); l.f(pa('M36 46 C38 30 76 32 76 52 C76 64 66 66 66 78 C66 98 38 98 38 80 C38 68 33 62 36 46 Z'),NAR)
    for x,y,r in ((34,22,10.5),(52,15,7.8),(66,17,6.8),(78,24,6),(87,34,5.2)): l.f(el(x,y,r,r*1.15),NAR)
    return l
def telefono(n): l=L(n); l.f(ca(20,3,80,97,13),'#e9eeff',som=.6); l.f(ca(26,11,74,82,6),VERDE,luz=.2,som=.3); l.p(el(50,89.5,3.8),'#9aa6cf'); l.p(tr('M44 7 L56 7',2.2),'#9aa6cf'); return l.f(auricular(50,47,21,-45),BLA,som=.2)

# ---------------------------------------------------------------- pasos de la rutina
def dientes(n):
    l=L(n); l.f(pa('M44 14 C34 4 10 8 11 34 C12 48 18 52 20 68 C21 80 33 82 35 68 C36 58 40 54 44 54 C48 54 52 58 53 68 C55 82 67 80 68 68 C70 52 76 48 77 34 C78 8 54 4 44 14 Z'),'#f4faff',1,som=.5)
    l.cara(44,33,11); l.p(el(25,41,4.5,3),ROSA,a=.8); l.p(el(63,41,4.5,3),ROSA,a=.8); l.b(24,20,5,3.4)
    t=L(n); t.f(tr('M10 50 L66 50',9),AZUL); t.f(tr('M66 50 L94 50',11),AZUL); t.p(tr('M18 48 L44 48',2),BLA,a=.5)
    for i in range(5): t.f(ca(69+i*5.2,34,73.6+i*5.2,47,1.5),(BLA,CIELO)[i%2],som=.3)
    t.f(tr('M71 31 Q76 25 80 30 Q85 24 92 28',8),ROJO); t.im=t.im.rotate(18,Image.BICUBIC,translate=(0,26*t.u)); l.im.alpha_composite(t.im)
    return l.f(chispa(86,20,11),AMAR,1).f(chispa(93,38,5),AMAR,.6)
def bano(n):
    l=L(n); l.f(tr('M88 62 L88 18 C88 4 66 4 66 16',6),'#c3cdec'); l.f(pa('M54 24 C55 12 77 12 78 24 Z'),'#c3cdec',1.5)
    for x,y in ((58,33),(66,35),(74,33),(62,43),(71,44)): l.f(gota(x,y,4.3),CIELO)
    l.f(pa('M21 44 C16 40 13 47 20 51 C22 62 46 62 46 50 C42 53 38 50 36 46 Z'),AMAR,1); l.f(el(30,36,10.5),AMAR); l.f(el(19,38,5.5,3),NAR); l.p(el(28,34,1.9),OSC)
    espuma(l,((14,57,8),(50,54,8),(27,58,8),(63,57,9),(39,59,8),(78,57,8),(88,59,6)))
    l.f(ca(20,86,30,96,4)+ca(70,86,80,96,4),AMAR); l.f(pa('M9 64 L91 64 C90 84 82 91 70 91 L30 91 C18 91 10 84 9 64 Z'),AZUL,1); l.f(ca(3,58,97,69,5.5),BLA,som=.45); l.b(20,76,2.6,7,-12,.6)
    espuma(l,((30,66,6),(40,69,7.5),(50,66,6))); return l
def pijama(n):
    l=L(n); P=pa('M33 54 L67 54 L70 93 L54 93 L50 68 L46 93 L30 93 Z'); l.f(P,MORA,2); T=pa('M36 9 L64 9 L76 14 L95 50 L82 57 L70 36 L70 62 L30 62 L30 36 L18 57 L5 50 L24 14 Z'); l.f(T,VIO,3)
    l.p(ej(tr('M4 48 L19 56',5)),AMAR,en=(T,3)); l.p(tr('M32 92 L44 92 M56 92 L68 92',4),AMAR); l.f(pa('M37 7 L50 24 L63 7 Q50 13 37 7 Z'),'#e3d4ff',1.5,som=.6)
    for y in (33,44,55): l.f(el(50,y,2.3),BLA)
    l.f(lu(38.5,42,7.5),AMAR,.6); l.f(es(61.5,38,4.5),AMAR,1); l.f(es(62,54,3),AMAR,.8); l.f(es(38,77,3.4),AMAR,.9); l.f(lu(62,79,4.6),AMAR,.5); return l
def vestir(n):
    l=L(n); S=pa('M29 64 L71 64 L79 91 L55 91 L50 78 L45 91 L21 91 Z'); l.f(S,AZUL,3); l.p(tr('M30 65 L70 65',5),'#2b62c0'); l.p(ej(tr('M33 72 Q32 78 27 79',1.8)),CIELO)
    l.f(pa('M35 8 Q50 18 65 8 L78 13 L95 31 L81 42 L72 34 L72 60 L28 60 L28 34 L19 42 L5 31 L22 13 Z'),NAR,3); l.p(tr('M35 8 Q50 20 65 8',4.5),AMAR); l.f(es(50,40,11),AMAR,2.5); return l.b(25,18,5,2.6,-35,.7)
def desayuno(n):
    l=L(n); l.p(ca(66,8,92,58,5),'#dff1ff',a=.45); l.f(pa('M68 22 L90 22 L88 56 L70 56 Z'),BLA,1,som=.35); l.p(tr('M65 10 L68.5 58 M93 10 L89.5 58',2.6),BLA); l.f(el(79,10,14,3.6),'#dff1ff',me=el(79,10,11.5,2.2),som=.2); l.f(el(79,22,11.6,3),BLA)
    l.f(tr('M44 46 L21 11',5),'#c3cdec'); l.f(el(19,9,6,8.5,-32),'#c3cdec')
    l.f(el(45,53,40,13),AZUL); l.f(el(45,53,35,9.6),'#fffaf0',som=.3)
    for x,y,c in ((22,53,ROJO),(35,49,AMAR),(33,58,VERDE),(48,55,NAR),(59,49,VIO),(67,55,ROJO),(47,47,VERDE)): l.f(el(x,y,5.6,4),c,me=el(x,y,2,1.3))
    l.f(pa('M5 55 C9 64 81 64 85 55 C85 80 68 92 58 92 L32 92 C22 92 5 80 5 55 Z'),AZUL); l.f(ca(29,89,61,96,3.5),'#2f74d6'); l.f(co(45,77,8),ROSA,1); return l.b(15,70,2.6,7,-20,.6)
def osito(l,x,y,k):
    for i in (-1,1): l.f(el(x+i*.72*k,y-.66*k,.34*k),CAFE); l.p(el(x+i*.72*k,y-.64*k,.18*k),CREMA)
    l.f(el(x,y,k,.9*k),CAFE); l.f(el(x,y+.3*k,.46*k,.36*k),CREMA,som=.3); l.p(el(x,y+.13*k,.15*k,.11*k),OSC); l.p(tr(f'M{x-.18*k} {y+.36*k} Q{x} {y+.54*k} {x+.18*k} {y+.36*k}',.07*k),OSC)
    for i in (-1,1): l.p(el(x+i*.42*k,y-.16*k,.12*k,.15*k),OSC); l.p(el(x+i*.42*k-.04*k,y-.21*k,.045*k),BLA)
def juguetes(n):
    l=L(n); l.f(ca(8,26,30,50,3,-12),VERDE); l.p(es(19,38,6),BLA,1); t=pelota(round(n*.34)); q=Image.new('RGBA',l.im.size,(0,0,0,0)); q.paste(t.im,(round(64*l.u),round(21*l.u))); l.im.alpha_composite(q)
    osito(l,48,34,21); l.f(ca(6,50,94,94,6),NAR); l.f(ca(2,45,98,60,5),AMAR); l.f(el(31,49,7,6)+el(65,49,7,6),CAFE); l.f(es(50,77,11),BLA,2.5,som=.35); l.b(14,72,2.5,8,0,.5); return l
def cuento(n):
    l=L(n); l.f(ej(pa('M50 50 C36 40 18 40 5 46 L5 89 C18 84 36 84 50 93 Z')),ROJO,2.5); l.f(pa('M50 48 C38 37 22 36 9 41 L9 83 C22 79 38 79 50 88 Z'),BLA,1,som=.35); l.f(pa('M50 48 C62 37 78 36 91 41 L91 83 C78 79 62 79 50 88 Z'),'#f3f1ff',1,som=.35)
    for y in (52,60,68): l.p(tr(f'M17 {y} Q30 {y-3} 41 {y+5}',2.8),'#b9c4e6')
    l.p(tr('M50 49 L50 87',1.8),'#b9c4e6'); l.f(co(71,61,10),ROSA,1.5)
    l.f(lu(30,20,13),'#9dbdff',1); l.f(es(54,15,9),AMAR,2.5); l.f(es(78,23,6.5),ROSA,2); l.f(es(53,35,3.5),AMAR,1.2); l.f(el(69,33,2.3),VERDE); l.f(el(41,31,1.9),ROSA); return l
def cama(n):
    l=L(n); l.f(lu(74,21,16),AMAR,1); l.f(es(50,14,4),AMAR,1.4); l.f(es(53,32,2.8),AMAR,1)
    l.f(ca(8,80,17,96,3)+ca(83,80,92,96,3),CAFE); l.f(ca(4,30,18,88,7),CAFE); l.f(ca(83,54,96,88,6),CAFE); l.f(ca(12,68,90,86,4),'#d99058'); l.f(ca(15,56,88,74,6),BLA,som=.35); l.f(ca(17,43,45,62,9,-6),'#eaf2ff',som=.55)
    M=pa('M39 56 C50 46 74 47 88 54 L88 79 L39 79 Z'); l.f(M,AZUL,1.5); l.f(tr('M40 57 C50 49 56 49 60 49',8),CIELO,en=(M,2)); l.p(es(56,67,4.4)+es(78,62,4)+es(73,74,2.6),AMAR,1.2); return l
def peine(n):
    l=L(n); H=pa('M44 8 C14 6 6 34 8 56 C9 72 8 80 5 86 C18 92 28 88 30 80 L62 80 C66 88 76 90 84 86 C80 78 82 66 81 54 C82 24 70 8 44 8 Z'); l.f(H,'#8a4b2a',1)
    l.f(el(17,56,6,7)+el(72,56,6,7),PIEL); l.f(el(44.5,55,27,27),PIEL,som=.35); l.f(pa('M44 20 C26 20 16 34 17 50 C30 48 42 42 48 32 C52 42 62 48 72 50 C73 34 62 20 44 20 Z'),'#8a4b2a',1,som=.2)
    l.cara(44,58,11.5); l.p(el(27,66,4.5,3),ROJO,a=.45); l.p(el(62,66,4.5,3),ROJO,a=.45); l.p(tr('M20 26 Q28 15 42 14',3),'#c98355')
    P=ca(-28,-8,28,2,4)+[q for i in range(8) for q in ca(-27+i*7.1,-2,-23+i*7.1,15,2)]; l.f(mv(P,74,35,1,62),ROJO,.3); return l.f(chispa(91,10,7),AMAR,.8)
def inodoro(n):
    l=L(n); W='#eef4ff'; l.f(ca(22,6,78,38,7),W,som=.55); l.f(ca(43,2,57,10,3),AMAR); l.f(ca(18,6,82,16,5),BLA,som=.5);
    l.f(ca(29,20,71,58,18),CIELO,som=.4); l.f(pa('M21 58 C22 76 36 78 37 86 L34 94 L66 94 L63 86 C64 78 78 76 79 58 Z'),W,2,som=.6); l.f(el(50,57,34,12.5),BLA,som=.55); l.f(el(50,57,24,7.5),'#3a9df0',luz=0,som=.4); l.b(42,55,7,1.6,0,.8)
    l.f(ca(83,42,98,58,2),BLA,som=.4); l.f(ca(91,50,98,70,1),BLA,som=.4); l.f(el(84,50,6,8),BLA,som=.3); l.p(el(84,50,2.3,3.2),CAFE); return l.b(29,70,2,5,-20,.9)
def manos(n):
    l=L(n); l.f(tr('M22 14 L46 14 C56 14 58 18 58 25',10),'#c3cdec'); l.f(ca(24,1,42,9,4),ROJO); l.f(gota(58,39,6.5)+gota(46,46,4)+gota(70,46,4),CIELO)
    M=tr('M24 64 L12 46',8.5)+tr('M28 60 L21 36',9)+tr('M35 59 L34 32',9)+tr('M42 61 L45 38',8.5)+tr('M41 77 L49 64',8.5)+ca(20,55,45,86,11)+tr('M33 80 L34 90',17); M=mv(M,-1.5)
    l.f(M,PIEL,.5,som=.5); l.f(ej(M)[len(M):],PIEL,.5,som=.5); espuma(l,((11,84,8),(89,84,8),(24,89,9),(76,89,9),(38,86,9),(62,86,9),(50,89,10),(50,78,6)))
    burbuja(l,90,26,7,CIELO); burbuja(l,80,10,4.5,ROSA); return l

# ---------------------------------------------------------------- calcomanias
def sol(n): l=L(n); l.f(es(50,50,42,.68,12),NAR,2); l.f(el(50,50,27),AMAR); l.cara(50,49,11); l.p(el(34,56,4,3)+el(66,56,4,3),NAR,a=.7); return l.borde()
def arcoiris(n):
    l=L(n)
    for r,c in ((38,ROJO),(30.5,NAR),(23,AMAR),(15.5,VERDE),(8,AZUL)): l.p([[(50+(r+4)*math.cos(math.pi*i/40),66-(r+4)*math.sin(math.pi*i/40)) for i in range(41)]],c)
    l.p([[(50+5*math.cos(math.pi*i/20),66-5*math.sin(math.pi*i/20)) for i in range(21)]],BLA); l.f(nube(23,70,17)+nube(77,70,17),'#eaf3ff',.5,som=.6); return l.borde()
def mariposa(n):
    l=L(n); l.p(ej(tr('M49 30 Q44 16 35 13',3)),OSC); l.p(ej(el(35,13,3)),OSC)
    for s,c in ((pa('M48 52 C34 46 16 58 22 76 C28 90 46 82 49 60 Z'),VIO),(pa('M48 52 C44 26 20 14 11 26 C4 40 20 58 48 54 Z'),ROJO)): l.f(s,c,1); l.f(ej(s)[1:],c,1)
    l.p(ej(el(25,35,7.5,6,30)),AMAR); l.p(ej(el(34,70,5.5)),ROSA); l.f(tr('M50 34 L50 74',8),OSC,luz=.3); return l.borde()
def gato(n):
    l=L(n); l.f(ej(pa('M16 46 L18 12 L44 28 Z')),NAR,3); l.p(ej(pa('M22 34 L23 20 L34 28 Z')),ROSA,1); l.f(el(50,54,38,33),NAR); l.p(tr('M50 23 L50 34 M39 25 L41 33 M61 25 L59 33',4.5),'#d9601c'); l.f(el(50,67,17,12),CREMA,som=.2)
    l.p(el(33,51,5.5,7)+el(67,51,5.5,7),OSC); l.p(el(31.5,48.5,2)+el(65.5,48.5,2),BLA); l.p(pa('M46 61 L54 61 L50 65.5 Z'),ROJO,1); l.p(tr('M42 69 Q46 74 50 68 Q54 74 58 69',2.5),OSC); l.p(ej(tr('M27 64 L13 61 M27 69 L14 72',2)),OSC); return l.borde()
def pez(n):
    l=L(n); l.f(pa('M68 52 L90 32 C94 46 94 58 90 74 Z'),NAR,2); l.f(pa('M38 30 C48 12 62 16 66 32 Z')+pa('M44 74 C50 88 60 86 62 72 Z'),NAR,1); B=pa('M8 54 C14 28 50 22 74 53 C50 84 16 82 8 54 Z'); l.f(B,AZUL,1); l.p(tr('M46 26 Q56 52 46 82 M62 30 Q70 52 62 76',5),CIELO,en=B)
    l.f(el(27,47,8),BLA,som=.2); l.p(el(25.5,48,4.4),OSC); l.p(el(24,46,1.6),BLA); l.p(tr('M14 62 Q20 67 26 63',2.8),OSC); return l.borde()
def cohete(n):
    l=L(n); l.f(pa('M38 78 Q50 106 62 78 Z'),NAR,2); l.f(pa('M44 78 Q50 94 56 78 Z'),AMAR,1); l.f(ej(pa('M32 50 C18 58 16 70 18 80 L36 72 Z')),ROJO,1.5); B=pa('M50 5 C70 20 72 50 64 76 L36 76 C28 50 30 20 50 5 Z'); l.f(B,'#eef3ff',1,som=.6); l.f(pa('M20 0 L80 0 L80 27 Q50 34 20 27 Z'),ROJO,en=(B,1),som=.3); l.f(el(50,46,11),MORA); l.f(el(50,46,7.5),CIELO); return l.gira(-32).borde()
def helado(n):
    l=L(n); C=pa('M28 52 L72 52 L50 94 Z'); l.f(C,'#e9a04c',2); l.p(tr('M30 64 L52 50 M36 76 L68 54 M44 88 L72 68 M70 64 L48 50 M64 76 L32 54 M56 88 L28 68',1.8),'#b86f26',en=(C,1)); l.f(el(37,42,17),ROSA); l.f(el(63,42,17),'#8fe8c0'); l.f(el(50,27,18),'#fff0c9',som=.4); l.f(tr('M24 52 Q31 59 37 52 Q44 60 50 52 Q57 60 63 52 Q70 59 76 52',6),ROSA); l.f(el(50,12.5,6.5),ROJO)
    for x,y,r,c in ((42,24,30,AZUL),(54,20,-40,ROJO),(58,31,20,VERDE),(46,35,-30,NAR)): l.p(mv(tr('M-2 0 L2 0',2.4),x,y,1,r),c)
    return l.borde()
def tortuga(n):
    l=L(n); l.f(ca(20,62,35,84,6)+ca(53,62,68,84,6)+pa('M18 66 L6 74 L20 74 Z'),VERDE,1); l.f(tr('M68 64 L79 50',13)+el(81,42,13,12),VERDE); l.p(el(84,39,2.7,3.6),OSC); l.p(tr('M82 48 Q87 50 90 45',2.3),OSC); S=pa('M10 66 C10 18 72 18 72 66 Z'); l.f(S,'#1f9d78',2); l.p(mv(es(0,0,11,.87,6),41,45)+el(18,58,6)+el(64,58,6)+el(25,36,5)+el(57,36,5),'#a7efb4',en=S); l.f(tr('M10 67 L72 67',7),AMAR); return l.borde()
def flor(n):
    l=L(n)
    for i in range(6): l.f(el(50+25*math.sin(i*math.pi/3),50-25*math.cos(i*math.pi/3),16.5),(ROJO,ROSA)[i%2])
    l.f(el(50,50,18),AMAR); l.cara(50,49,8); return l.borde()
def unicornio(n):
    l=L(n)
    for x,y,r,c in ((26,82,12,AZUL),(20,66,12,CIELO),(21,49,12,VIO),(29,34,12,ROJO),(41,25,11,ROSA)): l.f(el(x,y,r),c)
    l.f(pa('M57 30 L78 4 L69 36 Z'),AMAR,1); l.p(tr('M62 24 L71 28 M68 16 L74 19',2.2),NAR); l.f(pa('M44 30 L45 13 L57 27 Z'),'#f4f0ff',1.5,som=.5)
    l.f(pa('M30 92 C26 66 30 30 54 28 C68 27 73 38 78 50 C82 58 91 62 89 71 C87 80 74 80 65 74 C60 78 60 84 62 92 Z'),'#f4f0ff',1,som=.5); l.f(tr('M50 28 Q46 38 37 42',10),ROJO); l.p(el(62,49,4,5.5),OSC); l.p(el(60.8,47,1.6),BLA); l.p(el(82,67,2,2.5),VIO); l.p(el(66,62,5,3.4),ROSA); l.p(tr('M76 74 Q80 74 83 72',1.8),VIO); return l.borde()
def dino(n):
    l=L(n)
    for x,y,r in ((15,56,-50),(25,44,-32),(38,37,-10),(51,38,14),(59,28,40),(61,15,30)): l.f(mv(pa('M-7 5 L0 -9 L7 5 Z'),x,y,1,r),NAR,1)
    l.f(pa('M8 74 C12 56 28 42 46 44 C60 45 58 32 61 22 C64 8 92 8 92 25 C92 35 84 37 76 36 C74 48 76 60 70 70 L70 86 C70 90 58 90 57 86 L56 79 L38 79 L37 86 C36 90 25 90 24 86 L23 72 C18 72 14 75 8 74 Z'),VERDE,1); l.p(el(45,58,4)+el(33,60,3)+el(57,54,3),HOJA); l.p(el(75,21,3,4),OSC); l.p(el(74,19.5,1.2),BLA); l.p(tr('M78 30 Q84 31 88 27',2.2),OSC); l.p(el(70,28,3,2),ROSA); return l.borde()
def castillo(n):
    l=L(n); l.p(tr('M50 20 L50 7',2.5),OSC); l.f(pa('M50 6 L64 11 L50 16 Z'),ROJO,.5); l.f(ca(33,38,67,90,2),VIO); l.f(pa('M32 40 L50 18 L68 40 Z'),ROJO,1.5)
    for x in (23,77): l.f(ca(x-12,48,x+12,90,2),'#cdb2ff'); l.f(pa(f'M{x-14} 50 L{x} 24 L{x+14} 50 Z'),AZUL,1.5); l.p(ca(x-4,58,x+4,69,4),OSC)
    l.p(ca(45,46,55,57,5),AMAR); l.f(pa('M40 90 L40 76 C40 64 60 64 60 76 L60 90 Z'),'#8a4b2a'); l.p(el(55,80,1.8),AMAR); return l.borde()

# ---------------------------------------------------------------- lo que crece en la cabeza (abajo al centro toca)
def semilla(n): l=L(n); l.f(mv(pa('M0 0 C.1 -.6 .6 -.85 1.1 -.72 C1.05 -.15 .6 .2 0 0 Z'),47,52,45),VERDE,1); l.f(tr('M49 84 Q50 66 46 52',8),HOJA); return l.f(pa('M26 100 C26 76 74 76 74 100 Z'),CAFE)
def brote(n): l=L(n); l.f(tr('M50 97 Q53 74 50 54',7.5),HOJA); hojas(l,50,55,40); return l
def florecer(n):
    l=L(n); l.f(tr('M50 98 Q55 76 50 46',5.5),HOJA); hojas(l,52,82,27)
    for i in range(6): l.f(el(50+17*math.sin(i*math.pi/3),32-17*math.cos(i*math.pi/3),11.5),(ROJO,ROSA)[i%2])
    l.f(el(50,32,12.5),AMAR); return l.cara(50,31,5.6)
def arbol(n):
    l=L(n); l.f(pa('M43 99 C46 84 45 74 44 62 L56 62 C55 74 54 84 57 99 Z')+tr('M50 74 L63 60',5),CAFE,.5); l.f(el(50,25,21)+el(28,40,19)+el(72,40,19)+el(40,54,15)+el(60,54,15)+el(50,42,22),VERDE,d=4.5)
    for x,y,k in ((34,34,7),(68,44,7),(50,58,6)): l.f(co(x,y,k),ROJO,1)
    for x,y in ((54,17),(50,39),(25,49),(73,29)): l.f(es(x,y,4.6),AMAR,1.5)
    return l

# ---------------------------------------------------------------- disfraces, en px de la placa
# La capsula mide 163 de ancho, su cupula es un circulo de radio 81 y los ojos (radio 13) estan a 37 del centro.
BAJA=(32,30,28,42,-4,-4,-4,-4); HUNDE=(4,3,3,3)   # px hacia abajo desde los puntos de puntos.h: disfraces y planta
def cabeza(n,i): return L(n,(n/2,n-BAJA[i]))       # origen = lo mas alto de la cabeza
def rostro(n): return L(n,(n/2,n/2))               # origen = punto medio entre los ojos
def corona(n):
    l=cabeza(n,0); l.f(pa('M-50 14 Q0 44 50 14 L56 -36 L29 -10 L0 -48 L-29 -10 L-56 -36 Z'),AMAR,2.5,d=4); l.f(tr('M-50 11 Q0 41 50 11',9),'#ffb020')
    for x,y,c in ((-55,-39,ROJO),(0,-52,AZUL),(55,-39,ROJO)): l.f(el(x,y,6.5),c)
    l.f(co(0,2,11),ROJO,1); l.f(el(-31,7,5,6.5),CIELO); l.f(el(31,7,5,6.5),CIELO); return l
def fiesta(n):
    l=cabeza(n,1); H=(pa('M-38 9 Q0 33 38 9 L0 -55 Z'),2); l.f(H[0],AZUL,2,d=5)
    for y in (-44,-14,16): l.p(tr(f'M-50 {y+16} L50 {y-16}',8),AMAR,a=.95,en=H)
    l.p(el(-9,-18,4)+el(8,-30,3.5)+el(-16,8,4)+el(17,4,4),BLA,en=H)
    for i in range(9): t=i/8; l.f(el(-39+78*t,10+2*t*(1-t)*24,7),ROJO)
    return l.f(es(0,-55,13.5,.66,9),ROJO,2)
def mono(n):
    l=cabeza(n,2); l.f(ej(pa('M-4 0 C-14 8 -24 12 -36 15 L-28 19 L-30 25 C-16 23 -6 14 2 4 Z'),0),'#d81e5b',1); A=pa('M-6 -8 C-22 -40 -50 -44 -53 -32 C-57 -16 -56 2 -51 12 C-44 20 -20 10 -6 -8 Z'); l.f(ej(A,0),ROJO,2,d=5); l.p(ej(el(-34,-24,4)+el(-43,-5,4)+el(-26,-7,4)+el(-46,-25,2.5),0),BLA,a=.9); l.p(ej(tr('M-10 -10 L-22 -15',2.5),0),'#a8124a'); return l.f(ca(-11,-21,11,5,9),'#ff5c8e',d=3)
def bruja(n):
    l=cabeza(n,3); l.f(pa('M-68 20 C-50 2 50 2 68 20 C50 44 -50 44 -68 20 Z'),MORA,3,d=4); H=(pa('M-41 16 C-34 -16 -22 -40 -5 -62 C4 -72 26 -71 35 -55 C23 -60 16 -55 18 -48 C24 -28 34 -12 41 16 Q0 36 -41 16 Z'),2); l.f(H[0],VIO,2,d=6); l.f(tr('M-46 9 Q0 30 46 9',12),ROJO,en=H); l.f(ca(-10,11,10,28,4),AMAR,me=(ca(-5,16,5,23,1.5),0))
    for x,y,k in ((-4,-36,8),(13,-15,6.5),(-17,-9,6)): l.f(es(x,y,k),AMAR,2)
    return l.f(es(35,-52,7),AMAR,2.5)
def gafas(n,f,c,v,g):
    l=rostro(n); l.f(tr('M-9 -9 Q0 -14 9 -9',7),c)
    for x in (-37,37): l.p(f(x,1),v,a=.3); l.f(f(x,1),c,g,me=f(x,0),d=2); l.p(mv(tr('M-7 -19 Q-15 -17 -17 -9',3),x),BLA,a=.85)
    return l
def estrellas(n): return gafas(n,lambda x,g:es(x,2,31 if g else 30,.68),AMAR,ROJO,5)
def corazones(n): return gafas(n,lambda x,g:co(x,1,29 if g else 27),ROJO,ROSA,5)
def antifaz(n):
    l=rostro(n); O=ej(mv(el(0,0,19,16.5),-37,0,1,8),0); M=pa('M0 -24 C-16 -38 -58 -42 -82 -28 C-82 0 -66 28 -40 28 C-22 28 -14 6 0 -5 C14 6 22 28 40 28 C66 28 82 0 82 -28 C58 -42 16 -38 0 -24 Z')
    l.f(M,AMAR,3,me=O,d=2); l.f(M,AZUL,me=(O,3),d=4); return l.f(es(0,-24,10),AMAR,3)
def bigote(n):
    l=rostro(n); l.p(el(37,0,20),CIELO,a=.22); l.f(el(37,0,23),AMAR,me=el(37,0,18.5),d=1.5); l.p(tr('M26 -10 Q30 -15 36 -15',3),BLA,a=.9); l.p(tr('M58 8 Q61 30 53 46',2.2),AMAR)
    return l.f(ej(pa('M0 27 C-6 18 -18 18 -26 25 C-32 30 -38 28 -39 22 C-47 32 -36 46 -22 44 C-10 43 -3 38 1 33 Z'),0),'#7a3f22',1.5,d=3)

# ---------------------------------------------------------------- lista: nombre, dibujo, lado en px
PASO=100
I=[('I_MANZANA',manzana,48),('I_MANZANA1',lambda n:manzana(n,1),48),('I_MANZANA2',lambda n:manzana(n,2),48),('I_PELOTA',pelota,48),('I_LUNA',luna,44),('I_ESTRELLA',estrella,44),('I_CORAZON',corazon,40),('I_BORRAR',borrar,34),('I_CERRAR',cerrar,28),
 ('I_BURBUJAS',burbujas,76),('I_ESTATUA',estatua,76),('I_RESPIRA',respira,76),('I_RUTINA',rutina,76),('I_DISFRAZ',disfraz,76),('I_ALBUM',album,76),
 ('I_MOCHILA',mochila,40),('I_SOBRE',sobre,44),('I_CASA',casa,30),('I_LISTO',listo,76),('I_NOTA',nota,34),('I_COPO',copito,44),('I_ZETA',zeta,30),('I_PASO',paso,34),('I_TELEFONO',telefono,60)]
G={'PASOS':[('I_P_DIENTES',dientes,PASO),('I_P_BANO',bano,PASO),('I_P_PIJAMA',pijama,PASO),('I_P_VESTIR',vestir,PASO),('I_P_DESAYUNO',desayuno,PASO),('I_P_JUGUETES',juguetes,PASO),('I_P_CUENTO',cuento,PASO),('I_P_CAMA',cama,PASO),('I_P_PEINE',peine,PASO),('I_P_MOCHILA',lambda n:mochila(n,True),PASO),('I_P_INODORO',inodoro,PASO),('I_P_MANOS',manos,PASO)],
 'STICKERS':[('I_S_SOL',sol,76),('I_S_ARCOIRIS',arcoiris,76),('I_S_MARIPOSA',mariposa,76),('I_S_GATO',gato,76),('I_S_PEZ',pez,76),('I_S_COHETE',cohete,76),('I_S_HELADO',helado,76),('I_S_TORTUGA',tortuga,76),('I_S_FLOR',flor,76),('I_S_UNICORNIO',unicornio,76),('I_S_DINO',dino,76),('I_S_CASTILLO',castillo,76)],
 'PLANTA':[('I_SEMILLA',semilla,40),('I_BROTE',brote,70),('I_FLOR',florecer,78),('I_ARBOL',arbol,80)],
 'DISFRACES':[('I_D_CORONA',corona,126),('I_D_FIESTA',fiesta,118),('I_D_MONO',mono,118),('I_D_BRUJA',bruja,144),('I_D_ESTRELLAS',estrellas,148),('I_D_CORAZONES',corazones,146),('I_D_ANTIFAZ',antifaz,172),('I_D_BIGOTE',bigote,124)]}
for g in G.values(): I+=g

def reduce(im,n):                     # baja a n px y extiende el color del borde a los pixeles transparentes
    b=im.convert('RGBa').resize((n,n),Image.HAMMING).convert('RGBA').tobytes(); px=[list(b[i:i+4]) for i in range(0,len(b),4)]; ok=[p[3]>7 for p in px]
    for _ in range(3):
        nue=[]
        for i,y in enumerate(ok):
            if y: continue
            v=[px[j] for dy in (-n,0,n) for dx in (-1,0,1) if 0<=(j:=i+dy+dx)<n*n and 0<=i%n+dx<n and ok[j]]
            if v: nue.append((i,[sum(q[c] for q in v)//len(v) for c in range(3)]))
        for i,c in nue: px[i][:3]=c; ok[i]=True
    return px
B=bytearray(); H=['/* Lo genera tools/iconos.py. Pixeles en assets/iconos.bin: RGB565 (byte alto primero) y transparencia. */','#pragma once','#include "pantalla.h"','extern const uint8_t ICONOS_BIN[] asm("_binary_iconos_bin_start");','#define ICONO static const icono_t __attribute__((unused))']; V=[]
for k,f,n in I:
    px=reduce(f(n).im,n); H.append(f'ICONO {k} = {{ ICONOS_BIN + {len(B)}, {n} }};')
    for r,g,b,a in px: c=(r>>3)<<11|(g>>2)<<5|b>>3; B+=bytes((c>>8,c&255,a))
    t=Image.frombytes('RGBA',(n,n),bytes(v for p in px for v in p)); V.append((k,t))
H+=[f'static const icono_t *const {k}[{len(g)}] __attribute__((unused)) = {{ {", ".join("&"+x[0] for x in g)} }};' for k,g in G.items()]
H+=['/* px hacia abajo desde el punto de la cabeza (borde de abajo) o de la cara (centro) */']+[f'static const int8_t {k}[{len(v)}] __attribute__((unused)) = {{ {", ".join(map(str,v))} }};' for k,v in (('DISFRAZ_Y',BAJA),('PLANTA_Y',HUNDE))]
open(f'{root}/assets/iconos.bin','wb').write(B); open(f'{root}/main/iconos.h','w').write('\n'.join(H)+'\n'); print('iconos.bin',len(B),'bytes',len(I),'iconos')
if len(sys.argv)>1:                   # hoja con nombres: negro arriba y los fondos de los botones abajo
    C,A=8,196; W=Image.new('RGB',(C*A,-(-len(V)//C)*A*2)); d=ImageDraw.Draw(W)
    for i,(k,t) in enumerate(V):
        for j,c in enumerate(('#000000',('#3a1a24','#3a3018','#1e2a44','#2b2438')[i%4])): x,y=i%C*A,(i//C*2+j)*A; d.rectangle([x,y,x+A,y+A],fill=c); W.paste(t,(x+(A-t.width)//2,y+4+(176-t.width)//2),t); d.text((x+4,y+A-13),f'{k[2:]} {t.width}',fill='#8890a0')
    W.save(sys.argv[1])

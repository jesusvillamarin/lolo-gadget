# Dibuja los iconos de la mascota en main/iconos.h. Uso: uv run --with pillow tools/iconos.py [VISTA.png]
import math, os, sys
from PIL import Image, ImageDraw
K=8; root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def lienzo(n): im=Image.new('RGBA',(n*K,n*K),(0,0,0,0)); return im,ImageDraw.Draw(im),n*K/100
def manzana(n,mordida=0):
    im,d,u=lienzo(n); R='#ff4b5c'
    for x in (36,64): d.ellipse([(x-27)*u,27*u,(x+27)*u,90*u],fill=R)
    d.ellipse([30*u,40*u,70*u,94*u],fill=R); d.ellipse([20*u,36*u,34*u,56*u],fill='#ff9aa4')
    d.line([50*u,34*u,54*u,12*u],fill='#9a5b34',width=int(6*u)); d.polygon([(55*u,22*u),(70*u,8*u),(84*u,12*u),(74*u,26*u)],fill='#57d38c')
    for x,y,r in {0:(),1:((92,48,20),(96,70,17)),2:((88,44,25),(94,74,24),(10,48,25),(8,78,24))}[mordida]: d.ellipse([(x-r)*u,(y-r)*u,(x+r)*u,(y+r)*u],fill=(0,0,0,0))
    return im
def pelota(n):
    im,d,u=lienzo(n); c=['#ffd23a','#ff5f8f','#6fd3ff','#ffffff','#7ee08a','#ff9a4b']
    for i in range(6): d.pieslice([8*u,8*u,92*u,92*u],i*60-20,i*60+41,fill=c[i])
    d.ellipse([41*u,41*u,59*u,59*u],fill='#ffffff'); return im
def luna(n):
    im,d,u=lienzo(n); d.ellipse([10*u,10*u,90*u,90*u],fill='#8fb4ff'); d.ellipse([36*u,0,112*u,76*u],fill=(0,0,0,0))
    estrella_en(d,u,70,34,15,'#ffe9a0'); return im
def estrella_en(d,u,x,y,r,c): d.polygon([((x+(r if i%2==0 else r*.48)*math.sin(i*math.pi/5))*u,(y-(r if i%2==0 else r*.48)*math.cos(i*math.pi/5))*u) for i in range(10)],fill=c)
def estrella(n): im,d,u=lienzo(n); estrella_en(d,u,50,54,46,'#ffd23a'); return im
def corazon(n):
    im,d,u=lienzo(n); p=[]
    for i in range(200): t=i*math.pi/100; p.append(((50+2.7*16*math.sin(t)**3)*u,(46-2.7*(13*math.cos(t)-5*math.cos(2*t)-2*math.cos(3*t)-math.cos(4*t)))*u))
    d.polygon(p,fill='#ff5f8f'); d.ellipse([22*u,20*u,38*u,34*u],fill='#ffb3c9'); return im
def borrar(n):
    im,d,u=lienzo(n); d.polygon([(8*u,50*u),(34*u,20*u),(92*u,20*u),(92*u,80*u),(34*u,80*u)],fill='#ffffff')
    for a in ((46,36,76,64),(46,64,76,36)): d.line([v*u for v in a],fill='#2b2438',width=int(9*u))
    return im
def cerrar(n):
    im,d,u=lienzo(n)
    for a in ((20,20,80,80),(20,80,80,20)): d.line([v*u for v in a],fill='#ffffff',width=int(13*u))
    return im
I=[('I_MANZANA',manzana,48),('I_MANZANA1',lambda n:manzana(n,1),48),('I_MANZANA2',lambda n:manzana(n,2),48),('I_PELOTA',pelota,48),('I_LUNA',luna,44),('I_ESTRELLA',estrella,44),('I_CORAZON',corazon,40),('I_BORRAR',borrar,34),('I_CERRAR',cerrar,28)]
o=['/* Lo genera tools/iconos.py: RGB565 (byte alto primero) y transparencia. */','#pragma once','#include "pantalla.h"']; V=Image.new('RGB',(60*len(I),60),(43,36,56))
for k,(n,f,l) in enumerate(I):
    im=f(l).resize((l,l),Image.LANCZOS); V.paste(im,(60*k+(60-l)//2,(60-l)//2),im); b=[]
    for r,g,bl,a in im.get_flattened_data() if hasattr(im,'get_flattened_data') else im.getdata(): c=(r>>3)<<11|(g>>2)<<5|bl>>3; b+=[c>>8,c&255,a]
    o.append(f'static const uint8_t {n}_px[] = {{'+','.join(map(str,b))+'};'); o.append(f'static const icono_t {n} = {{ {n}_px, {l} }};')
open(f'{root}/main/iconos.h','w').write('\n'.join(o)+'\n')
if len(sys.argv)>1: V.resize((V.width*2,120)).save(sys.argv[1])

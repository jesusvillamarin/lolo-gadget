# Convierte Figtree en main/fuentes.h
# Uso: uv run --no-project --with pillow tools/fuentes.py
import os
from PIL import Image, ImageFont, ImageDraw
root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
chars=[chr(c) for c in range(32,127)]+list('ÁÉÍÑÓÚÜáéíñóúü¿¡°·“”')
def font(name,px,wt,cs):
    F=ImageFont.truetype(f'{root}/assets/Figtree.ttf',px); F.set_variation_by_axes([wt]); asc,_=F.getmetrics(); data=bytearray(); G=[]
    for c in sorted(set(cs)):
        l,t,r,b=F.getbbox(c); W,Hh=max(0,r-l),max(0,b-t); off=len(data)
        if W and Hh: m=Image.new('L',(W,Hh)); ImageDraw.Draw(m).text((-l,-t),c,font=F,fill=255); data+=m.tobytes()
        G.append(f'{{{ord(c)},{l},{t},{W},{Hh},{round(F.getlength(c))},{off}}}')
    cap=F.getbbox('H'); return f'static const uint8_t {name}_px[]={{'+','.join(map(str,data))+f'}};\nstatic const glifo_t {name}_g[]={{'+','.join(G)+f'}};\nstatic const fuente_t {name}={{{name}_px,{name}_g,{len(G)},{(cap[1]+cap[3])//2}}};\n'
open(f'{root}/main/fuentes.h','w').write('// Generado por tools/fuentes.py. Fuente: Figtree (SIL OFL 1.1)\n#pragma once\n#include "pantalla.h"\n'+font('F_HORA',46,600,'0123456789:')+font('F_TEXTO',25,500,chars)+font('F_TITULO',35,600,chars)+font('F_GRANDE',88,600,'0123456789%'))

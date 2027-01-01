# Convierte los cuadros de Blender en assets/anim.bin. Las letras las hace fuentes.py
# Uso: uv run --with pillow --with numpy tools/empacar.py CARPETA_DE_CUADROS
import sys, os, io, struct, glob
import numpy as np
from PIL import Image
src=sys.argv[1]; root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ESCALA=0.9; SUBE=6     # deja sitio a los dos renglones de texto dentro del circulo
def abre(f):
    n=round(466*ESCALA); c=Image.new('RGB',(466,466)); c.paste(Image.open(f).convert('RGB').resize((n,n),Image.LANCZOS),((466-n)//2,(466-n)//2-SUBE)); return c
ST=['idle','listen','think','speak','happy','sleep','look','dizzy','eat','sad','love']; fr={s:sorted(glob.glob(f'{src}/{s}_[0-9][0-9][0-9].png')) for s in ST}
u=np.zeros((466,466),np.uint8)
for s in ST:
    for f in fr[s]: u=np.maximum(u,np.asarray(abre(f)).max(2))
ys,xs=np.where(u>10); x0,x1,y0,y1=xs.min(),xs.max()+1,ys.min(),ys.max()+1
w=(x1-x0+15)//16*16; h=(y1-y0+15)//16*16; x=max(0,min(466-w,(x0+x1-w)//2))&~1; y=max(0,min(466-h,(y0+y1-h)//2))&~1
print('contenido',x0,y0,x1,y1,'caja',x,y,w,h)
body=b''; idx=[]; heads=[]
for s in ST:
    heads.append((s,len(fr[s]),len(idx)))
    for f in fr[s]:
        b=io.BytesIO(); abre(f).crop((x,y,x+w,y+h)).save(b,'JPEG',quality=90,subsampling=2,optimize=False,progressive=False)
        d=b.getvalue(); idx.append((len(body),len(d))); body+=d+b'\0'*(-len(d)%16)
H=20+16*len(ST)+8*len(idx); H+=-H%16
out=struct.pack('<4sHHHHHHI',b'LOLO',1,len(ST),x,y,w,h,H)
for s,n,i in heads: out+=struct.pack('<8sHHI',s.encode(),n,25,i)
for o,l in idx: out+=struct.pack('<II',o,l)
out+=b'\0'*(H-len(out)); open(f'{root}/assets/anim.bin','wb').write(out+body); print('anim.bin',(len(out)+len(body))//1024,'KB',len(idx),'cuadros')

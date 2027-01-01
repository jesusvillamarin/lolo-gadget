# Lolo 3D: modelo, poses y render. Uso: blender -b -P lolo.py -- stills|anim SALIDA [estados]
import bpy, math, sys, os
from mathutils import Vector
A=sys.argv[sys.argv.index('--')+1:]; MODE,OUT=A[0],A[1]; ONLY=A[2].split(',') if len(A)>2 else None
os.makedirs(OUT,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
S=bpy.context.scene; C=S.collection
def lin(h):
    v=[int(h[i:i+2],16)/255 for i in (1,3,5)]
    return tuple(c/12.92 if c<=.04045 else ((c+.055)/1.055)**2.4 for c in v)+(1,)
def mat(n,col,rough=.4,sss=0,coat=0,emit=0):
    m=bpy.data.materials.new(n); m.use_nodes=True
    b=next(x for x in m.node_tree.nodes if x.type=='BSDF_PRINCIPLED')
    def s(k,v):
        if k in b.inputs: b.inputs[k].default_value=v
    s('Base Color',lin(col)); s('Roughness',rough); s('Subsurface Weight',sss); s('Subsurface Radius',(.5,.18,.12)); s('Subsurface Scale',.25)
    s('Coat Weight',coat); s('Coat Roughness',.18)
    if emit: s('Emission Color',lin(col)); s('Emission Strength',emit)
    return m
SKIN=mat('piel','#ff9d98',.42,.25,.25); BELLY=mat('panza','#ffe6d8',.5,.25,.1); GILL=mat('branquia','#e5305f',.45,.3,.2)
TIP=mat('punta','#ff6f8d',.45,.3,.2); INK=mat('ojo','#140810',.08,0,1); WHITE=mat('brillo','#ffffff',.3,0,0,2.5)
CHEEK=mat('mejilla','#ff5f7c',.6,.2); LINE=mat('linea','#4a1226',.5); MOUTH=mat('boca','#4a0c20',.6); TONGUE=mat('lengua','#ff6b84',.4,.2)
BUB=mat('burbuja','#ffe05c',.3,0,.5,.8)
def empty(n,p=None,loc=(0,0,0)):
    o=bpy.data.objects.new(n,None); C.objects.link(o); o.parent=p; o.location=loc; return o
def sup(n,r,e,m,p,loc,seg=64,ring=40):
    f=lambda v:math.copysign(abs(v)**e,v); V=[];F=[]
    for i in range(1,ring):
        a=math.pi*i/ring
        for j in range(seg):
            b=2*math.pi*j/seg; V.append((r[0]*f(math.sin(a))*f(math.cos(b)),r[1]*f(math.sin(a))*f(math.sin(b)),r[2]*f(math.cos(a))))
    for i in range(ring-2):
        for j in range(seg):
            k=(j+1)%seg; F.append((i*seg+j,(i+1)*seg+j,(i+1)*seg+k,i*seg+k))
    t=len(V); V+= [(0,0,r[2]),(0,0,-r[2])]
    for j in range(seg):
        k=(j+1)%seg; F.append((t,j,k)); q=(ring-2)*seg; F.append((t+1,q+k,q+j))
    me=bpy.data.meshes.new(n); me.from_pydata(V,[],F); me.materials.append(m)
    for q in me.polygons: q.use_smooth=True
    o=bpy.data.objects.new(n,me); C.objects.link(o); o.parent=p; o.location=loc; return o
def tube(n,pts,rad,m,p,loc=(0,0,0)):
    c=bpy.data.curves.new(n,'CURVE'); c.dimensions='3D'; c.bevel_depth=1; c.bevel_resolution=6; c.resolution_u=12; c.use_fill_caps=True
    s=c.splines.new('NURBS'); s.points.add(len(pts)-1)
    for q,v,r in zip(s.points,pts,rad): q.co=(*v,1); q.radius=r
    s.use_endpoint_u=True; s.order_u=min(4,len(pts)); c.materials.append(m)
    o=bpy.data.objects.new(n,c); C.objects.link(o); o.parent=p; o.location=loc; return o
root=empty('raiz'); body=empty('cuerpo',root); head=empty('cabeza',root,(0,0,.62))
HR=(1.5,1.12,1.06); HE=.86
def hy(x,z,k=0):
    q=2/HE; v=1-abs(x/HR[0])**q-abs(z/HR[2])**q; return -HR[1]*max(v,0)**(1/q)-k
sup('cabeza_m',HR,HE,SKIN,head,(0,0,0),96,64)
sup('torso',(.86,.74,.9),.95,SKIN,body,(0,0,-.85)); sup('panza',(.6,.3,.66),.95,BELLY,body,(0,-.5,-.9))
for s in (-1,1): sup('pie',(.33,.44,.25),.9,SKIN,body,(s*.44,-.2,-1.66))
tail=empty('cola',body,(.45,.3,-1.3))
tp=[(0,0,0),(.45,.08,-.1),(.95,.1,.05),(1.3,.05,.45),(1.42,0,.95)]
tube('cola_m',tp,[.36,.33,.26,.17,.05],SKIN,tail)
fin=tube('aleta',[(x*1.03+.03,y+.02,z*1.02-.05) for x,y,z in tp],[.2,.42,.4,.3,.09],GILL,tail); fin.scale=(1,.3,1)
arms=[]
for s in (-1,1):
    a=empty('brazo',body,(s*.72,-.2,-.4)); sup('brazo_m',(.2,.21,.42),.95,SKIN,a,(0,0,-.3)); arms.append((s,a))
gills=[]
for s in (-1,1):
    for i,(z,ang,L) in enumerate([(.62,48,1.1),(.12,16,1.02),(-.36,-14,.86)]):
        g=empty('g',head,(s*1.2,.15,z)); h=empty('gm',g); h.scale=(s,1,1)
        P=[(-.12,0,0),(L*.33,0,.03),(L*.68,0,.1),(L,0,.24)]
        tube('tallo',P,[.17,.15,.11,.06],GILL,h)
        for k in range(7):
            q=.24+k*.115; x=L*q; zc=.24*q*q
            for d in (-1,1):
                ln=.34*(1-.45*q); tube('pelo',[(x,0,zc),(x+ln*.35,-.05,zc+d*ln*.6),(x+ln*.75,-.08,zc+d*ln)],[.055,.05,.03],TIP,h)
        gills.append((s,i,ang,g))
eyes=[];hap=[];shut=[]
def arcpts(w,h,n=7): return [(-w+2*w*i/(n-1),0,h*(1-((2*i/(n-1))-1)**2)) for i in range(n)]
for s in (-1,1):
    x,z=s*.72,.04; y=hy(x,z)
    e=empty('ojo',head,(x,y+.02,z)); e.rotation_euler=(0,0,s*.24)
    sup('ojo_m',(.235,.13,.3),1,INK,e,(0,0,0)); sup('br1',(.075,.03,.085),1,WHITE,e,(-.075,-.115,.11)); sup('br2',(.035,.02,.04),1,WHITE,e,(.08,-.11,-.11)); eyes.append(e)
    a=tube('feliz',arcpts(.25,.22),[.055]*7,INK,head,(x,y-.03,z-.08)); a.rotation_euler=(0,0,s*.24); hap.append(a)
    b=tube('cerrado',arcpts(.24,-.1),[.045]*7,INK,head,(x,y-.03,z)); b.rotation_euler=(0,0,s*.24); shut.append(b)
    c=sup('mejilla',(.2,.05,.12),1,CHEEK,head,(s*.98,hy(.98,-.3)+.02,-.3)); c.rotation_euler=(.12,0,s*.55)
smile=tube('sonrisa',[(x,hy(x,-.3)-.01,z) for x,z in [(-.2,-.24),(-.13,-.32),(-.04,-.33),(0,-.29),(.04,-.33),(.13,-.32),(.2,-.24)]],[.03,.036,.036,.034,.036,.036,.03],LINE,head)
mo=empty('boca',head,(0,hy(0,-.34)+.03,-.36)); sup('boca_m',(.2,.09,.2),1,MOUTH,mo,(0,0,0)); sup('lengua',(.12,.05,.07),1,TONGUE,mo,(0,-.06,-.1))
bubs=[sup('b%d'%i,(r,r,r),1,BUB,root,(x,-.2,z)) for i,(r,x,z) in enumerate([(.07,.95,1.95),(.11,1.25,2.18),(.16,1.64,2.42)])]
cam=bpy.data.objects.new('cam',bpy.data.cameras.new('cam')); C.objects.link(cam); S.camera=cam
cam.location=(0,-12,1.0); cam.data.lens=70; cam.rotation_euler=(Vector((0,0,.16))-cam.location).to_track_quat('-Z','Y').to_euler()
def light(n,loc,size,power,col='#ffffff'):
    l=bpy.data.lights.new(n,'AREA'); l.size=size; l.energy=power; l.color=lin(col)[:3]; o=bpy.data.objects.new(n,l); C.objects.link(o)
    o.location=loc; o.rotation_euler=(Vector((0,0,.1))-o.location).to_track_quat('-Z','Y').to_euler(); return l
light('clave',(-4,-6,5.5),4.5,1250,'#fff6ee'); light('relleno',(5,-6,.5),6,480,'#ffe3ea')
rimL=light('contraL',(-4.5,4,2.5),2.5,500); rimR=light('contraR',(4.5,4,2),2.5,500)
W=bpy.data.worlds.new('w'); S.world=W; W.use_nodes=True
for n in W.node_tree.nodes:
    if n.type=='BACKGROUND': n.inputs[0].default_value=(0,0,0,1)
RIM=dict(idle='#ffb0c4',listen='#35b8ff',think='#ffd23a',speak='#ff6a6a',happy='#ffe05c',sleep='#5a6cff')
LEN=dict(idle=75,listen=30,think=45,speak=30,happy=30,sleep=75)
def show(o,v):
    o.hide_render=not v; o.hide_viewport=not v
    for c in o.children: show(c,v)
def pose(st,p):
    T=2*math.pi*p; sn=math.sin
    lv={'listen':.55+.28*sn(T*3)+.17*sn(T*5+1),'speak':max(0,.5+.35*sn(T*4)+.25*sn(T*7+.6))}.get(st,0)
    hop=abs(sn(T)) if st=='happy' else 0; br=sn(T*(1 if st=='sleep' else 2 if st=='idle' else 1))
    root.location=(0,0,hop*.3+(.02*br)-(.1 if st=='sleep' else 0)); q=1+.012*br+(.05*(hop-.4) if st=='happy' else 0); root.scale=(1/q**.5,1/q**.5,q)
    head.rotation_euler=({'think':-.1,'sleep':.2,'listen':.03}.get(st,0)+.02*br,{'think':.1+.03*sn(T),'happy':.07*sn(T),'idle':.025*sn(T),'speak':.03*sn(T*2),'listen':.07}.get(st,0),{'think':.16,'idle':.06*sn(T)}.get(st,0))
    head.location=(0,0,.62-(.08 if st=='sleep' else 0)+.05*lv*(st=='speak'))
    op={'idle':2+3*sn(T),'listen':4+26*lv,'think':6+4*sn(T),'speak':2+10*lv,'happy':16+8*hop,'sleep':-24+3*br}[st]
    for s,i,a,g in gills:
        k=a+op*(1-.35*i)+2.5*sn(T*2+i*1.1); g.rotation_euler=(0,-math.radians(k)*s,0); z=1+(.16*lv if st=='listen' else 0)+(.06*hop); g.scale=(z,z,z)
    for s,a in arms:
        r={'happy':118+16*sn(T*2),'listen':22,'speak':24+22*lv,'sleep':8}.get(st,16+3*br)
        if st=='think' and s>0: r=112
        a.location.x=s*(.86 if st=='happy' or (st=='think' and s>0) else .72); a.scale=(1,1,1.35 if st=='happy' or (st=='think' and s>0) else 1)
        a.rotation_euler=(-.35 if st in('think','speak') else 0,-math.radians(r)*s,0)
    tail.rotation_euler=(0,-.08*sn(T*(2 if st=='happy' else 1)),.12*sn(T*(2 if st=='happy' else 1)))
    bl=st in('idle','listen','think','speak') and .60<p<.60+3.2/LEN[st]
    for e in eyes: show(e,st not in('happy','sleep') and not bl)
    for e,s in zip(eyes,(-1,1)): e.location.x=s*.72+(.05 if st=='think' else 0); e.location.z=.04+(.07 if st=='think' else 0)
    for o in hap: show(o,st=='happy')
    for o in shut: show(o,st=='sleep' or bl)
    om={'speak':.25+.85*lv,'happy':1.0,'listen':.42}.get(st,0); show(mo,om>.05); mo.scale=((.55 if st=='listen' else 1.05+.1*lv),1,max(om,.05)); show(smile,om<=.05)
    for i,b in enumerate(bubs): show(b,st=='think'); k=.75+.35*max(0,sn(T*2-i*1.0)); b.scale=(k,k,k)
    for l in(rimL,rimR): l.color=lin(RIM[st])[:3]; l.energy=1500 if st in('listen','think','sleep') else 1100
S.render.engine='CYCLES'; S.cycles.samples=48; S.cycles.use_denoising=True; S.cycles.max_bounces=5
try:
    pr=bpy.context.preferences.addons['cycles'].preferences; pr.compute_device_type='METAL'; pr.get_devices()
    for d in pr.devices: d.use=True
    S.cycles.device='GPU'
except Exception as x: print('CPU',x)
S.render.resolution_x=S.render.resolution_y=466; S.render.resolution_percentage=100; S.view_settings.view_transform='Standard'
S.render.image_settings.file_format='PNG'; S.render.image_settings.color_mode='RGB'
if MODE=='stills': pose('idle',.1); bpy.ops.wm.save_as_mainfile(filepath=os.path.join(os.path.dirname(os.path.abspath(__file__)),'lolo.blend'))
for st in (ONLY or RIM):
    fr=[.3] if MODE=='stills' else [i/LEN[st] for i in range(LEN[st])]
    if MODE=='stills' and st=='happy': fr=[.2]
    for i,p in enumerate(fr):
        pose(st,p); S.render.filepath=os.path.join(OUT,'%s_%03d.png'%(st,i)); bpy.ops.render.render(write_still=True)
print('LISTO')

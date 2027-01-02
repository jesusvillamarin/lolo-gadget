# Capsula de cristal: modelo, poses y render. Uso: blender -b -P capsula.py -- stills|anim SALIDA [estados]
#   puntos CARPETA_MAIN escribe puntos.h: donde quedan la cabeza y la cara en cada cuadro, para ponerle sombreros y gafas
import bpy, math, sys, os
import numpy as np
from mathutils import Vector
A=sys.argv[sys.argv.index('--')+1:]; MODE,OUT=A[0],A[1]; ONLY=A[2].split(',') if len(A)>2 else None
os.makedirs(OUT,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
S=bpy.context.scene; C=S.collection
def lin(h):
    v=np.array([int(h[i:i+2],16)/255 for i in (1,3,5)]); return np.where(v<=.04045,v/12.92,((v+.055)/1.055)**2.4)
def link(o,p=None,loc=(0,0,0)): C.objects.link(o); o.parent=p; o.location=loc; return o
def empty(n,p=None,loc=(0,0,0)): return link(bpy.data.objects.new(n,None),p,loc)
HL=.70   # media altura de la parte recta
def capsule(n,r,p,seg=192,cap=56,mid=70):
    prof=[(r*math.sin(a),HL+r*math.cos(a)) for a in np.linspace(.004,math.pi/2,cap)]
    prof+=[(r,z) for z in np.linspace(HL,-HL,mid)[1:-1]]
    prof+=[(r*math.cos(a),-HL-r*math.sin(a)) for a in np.linspace(0,math.pi/2-.004,cap)]
    V=[(q*math.cos(2*math.pi*j/seg),q*math.sin(2*math.pi*j/seg),z) for q,z in prof for j in range(seg)]
    F=[(i*seg+j,(i+1)*seg+j,(i+1)*seg+(j+1)%seg,i*seg+(j+1)%seg) for i in range(len(prof)-1) for j in range(seg)]
    F+=[tuple(range(seg)),tuple(reversed(range((len(prof)-1)*seg,len(prof)*seg)))]
    me=bpy.data.meshes.new(n); me.from_pydata(V,[],F)
    for q in me.polygons: q.use_smooth=True
    me.color_attributes.new('col','FLOAT_COLOR','POINT'); return link(bpy.data.objects.new(n,me),p),np.array(V)
def setcol(o,c): o.data.color_attributes['col'].data.foreach_set('color',np.concatenate([c,np.ones((len(c),1))],1).astype(np.float32).ravel()); o.data.update()
def smooth(a,b,x): t=np.clip((x-a)/(b-a),0,1); return t*t*(3-2*t)
def ramp(x,stops): xs=[s[0] for s in stops]; cs=np.array([lin(s[1]) for s in stops]); return np.stack([np.interp(x,xs,cs[:,i]) for i in range(3)],1)
def mix(a,b,t): return a*(1-t[:,None])+b*t[:,None]
root=empty('raiz')
core,CV=capsule('nucleo',.9,root); glass,GV=capsule('cristal',1.0,root)
m=bpy.data.materials.new('nucleo'); m.use_nodes=True; nt=m.node_tree; b=next(x for x in nt.nodes if x.type=='BSDF_PRINCIPLED')
at=nt.nodes.new('ShaderNodeVertexColor'); at.layer_name='col'
nt.links.new(at.outputs[0],b.inputs['Base Color']); nt.links.new(at.outputs[0],b.inputs['Emission Color']); b.inputs['Roughness'].default_value=.45; EM=b.inputs['Emission Strength']
core.data.materials.append(m)
g=bpy.data.materials.new('cristal'); g.use_nodes=True; t=g.node_tree; t.nodes.clear(); N=lambda k:t.nodes.new(k)
out=N('ShaderNodeOutputMaterial'); lw=N('ShaderNodeLayerWeight'); lw.inputs['Blend'].default_value=.5
pw=N('ShaderNodeMath'); pw.operation='POWER'; pw.inputs[1].default_value=3.2; ml=N('ShaderNodeMath'); ml.operation='MULTIPLY'; ml.inputs[1].default_value=.95
tr=N('ShaderNodeBsdfTransparent'); em=N('ShaderNodeEmission'); vc=N('ShaderNodeVertexColor'); vc.layer_name='col'; m1=N('ShaderNodeMixShader')
fr=N('ShaderNodeFresnel'); fr.inputs[0].default_value=1.5; gl=N('ShaderNodeBsdfAnisotropic'); gl.inputs['Roughness'].default_value=.04; m2=N('ShaderNodeMixShader')
L=t.links.new; L(lw.outputs['Facing'],pw.inputs[0]); L(pw.outputs[0],ml.inputs[0]); L(ml.outputs[0],m1.inputs[0]); L(tr.outputs[0],m1.inputs[1]); L(vc.outputs[0],em.inputs[0]); L(em.outputs[0],m1.inputs[2])
L(fr.outputs[0],m2.inputs[0]); L(m1.outputs[0],m2.inputs[1]); L(gl.outputs[0],m2.inputs[2]); L(m2.outputs[0],out.inputs[0]); RIMEM=em.inputs[1]; glass.data.materials.append(g)
ink=bpy.data.materials.new('tinta'); ink.use_nodes=True; q=next(x for x in ink.node_tree.nodes if x.type=='BSDF_PRINCIPLED'); q.inputs['Base Color'].default_value=(*lin('#1d1266'),1); q.inputs['Roughness'].default_value=.3; q.inputs['Emission Color'].default_value=(*lin('#1d1266'),1); q.inputs['Emission Strength'].default_value=.55
def rad(z): d=max(abs(z)-HL,0); return math.sqrt(max(.9**2-d*d,0))
def surf(x,z,k=.012): r=rad(z)+k; return -math.sqrt(max(r*r-x*x,0))
FZ=-.90; EX=.43
eyes=[]
for s in (-1,1):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=32,radius=1); o=bpy.context.object; o.parent=root; o.data.materials.append(ink)
    for f in o.data.polygons: f.use_smooth=True
    o.location=(s*EX,surf(EX,FZ),FZ); o.rotation_euler=(.18,0,math.asin(s*EX/.9)); eyes.append(o)
def tube(n,k,r):
    c=bpy.data.curves.new(n,'CURVE'); c.dimensions='3D'; c.bevel_depth=r; c.bevel_resolution=6; c.use_fill_caps=True; s=c.splines.new('POLY'); s.points.add(k-1); c.materials.append(ink); return link(bpy.data.objects.new(n,c),root)
def setpts(o,pts):
    for a,(x,z) in zip(o.data.splines[0].points,pts): a.co=(x,surf(x,z),z,1)
line=tube('linea',61,.026); arcs=[tube('arco',17,.05) for _ in (0,1)]; giros=[tube('giro',70,.024) for _ in (0,1)]
cam=link(bpy.data.objects.new('cam',bpy.data.cameras.new('cam')),None,(0,-12,.5)); S.camera=cam; cam.data.lens=70
cam.rotation_euler=(Vector((0,0,.06))-cam.location).to_track_quat('-Z','Y').to_euler()
def light(n,loc,sx,sy,power,col='#ffffff'):
    l=bpy.data.lights.new(n,'AREA'); l.shape='RECTANGLE'; l.size=sx; l.size_y=sy; l.energy=power; l.color=lin(col); o=link(bpy.data.objects.new(n,l),None,loc)
    o.rotation_euler=(Vector((0,0,0))-o.location).to_track_quat('-Z','Y').to_euler(); return l
light('ventana',(-5,-6,5.5),1.6,4.5,420,'#ffffff'); light('franja',(6,-5,1),.7,6,170,'#ffd5ea'); light('arriba',(0,-1,7),4,2,260,'#dfeaff')
rl=light('contraL',(-4,4,1),2,5,500); rr=light('contraR',(4,4,1),2,5,500)
W=bpy.data.worlds.new('w'); S.world=W; W.use_nodes=True
for n in W.node_tree.nodes:
    if n.type=='BACKGROUND': n.inputs[0].default_value=(0,0,0,1)
RIM=dict(idle=('#ff4f8b','#5b8cff'),listen=('#35b8ff','#35f0ff'),think=('#ffd23a','#b06bff'),speak=('#ff3d6e','#ff8a5c'),happy=('#ffe05c','#ff6bb5'),sleep=('#3a45c8','#5a6cff'),look=('#ff4f8b','#5b8cff'),dizzy=('#ffd23a','#5bffb0'),eat=('#ff8a5c','#ffd23a'),sad=('#3a5bd8','#6b7cff'),love=('#ff4f8b','#ff9ad0'))
MC,MF=13,9   # 'look' no es un movimiento: es una rejilla de miradas, de izquierda a derecha y de arriba a abajo
LEN=dict(idle=75,listen=30,think=45,speak=30,happy=30,sleep=75,look=MC*MF,dizzy=50,eat=32,sad=60,love=30); TAU=2*math.pi
def show(o,v): o.hide_render=not v; o.hide_viewport=not v
def paint(st,T,lv):
    u=CV[:,0]/.9; z=CV[:,2]; v=z/1.6; amp={'think':.30,'dizzy':.34,'listen':.14+.2*lv,'speak':.12+.24*lv,'happy':.2,'sleep':.08,'sad':.07,'love':.2}.get(st,.13); k=2 if st in('think','dizzy') else 1
    x=u+amp*np.sin(2.6*z+T*k)+amp*.55*np.sin(4.3*z-T*k+1.3*u)+.05
    c=ramp(x,[(-1.05,'#6a2be0'),(-.80,'#ff2f6e'),(-.42,'#f5003c'),(-.14,'#6d0538'),(.10,'#160a52'),(.38,'#123a9e'),(.70,'#3f8bea'),(1.0,'#b8f2ff')])
    top=ramp(x,[(-1,'#2a45f0'),(-.4,'#2f55e8'),(0,'#8fa6ff'),(.5,'#4fb0f5'),(1,'#ff5d9a')]); c=mix(c,top,smooth(.75,1.45,z+.12*np.sin(3*u+T))*.85)
    tint=dict(listen=('#1f9dff',.28+.25*lv),think=('#a24bff',.22),speak=('#ff2a5f',.12+.28*lv),happy=('#ff4fa0',.22),sleep=('#101a5c',.55),eat=('#ff8a3c',.10),sad=('#1b3a94',.42),love=('#ff4fa0',.30)).get(st)
    if tint: c=c*(1-tint[1])+lin(tint[0])*tint[1]
    milk=ramp(u,[(-1,'#f2a5c4'),(-.3,'#ffc9d6'),(.4,'#f6c4d8'),(1,'#dfe4ff')]); milk=mix(milk,np.tile(lin('#ff3f86'),(len(z),1)),smooth(-1.25,-1.62,z)*.9)
    if st=='sleep': milk=milk*.55
    return mix(c,milk,smooth(-.48,-.66,z))
gu,gz=GV[:,0],GV[:,2]
rimc=mix(ramp(gz,[(-1.7,'#ff3f9a'),(-1.2,'#8f6bff'),(-.5,'#c86bff'),(.3,'#ff8fb8'),(1.0,'#3f63ff'),(1.7,'#ffffff')]),ramp(gz,[(-1.7,'#ff3f9a'),(-1.2,'#a8e6ff'),(-.4,'#5f8dff'),(.3,'#86b4ff'),(.9,'#ff3f6e'),(1.4,'#ff7ac0'),(1.7,'#ffffff')]),smooth(-.3,.3,gu)); setcol(glass,rimc)
def pose(st,p):
    i=round(p*MC*MF); mx,my=((i%MC)/(MC-1)*2-1,(i//MC)/(MF-1)*2-1) if st=='look' else (0,0)   # hacia donde mira: -1 a 1, my crece hacia abajo
    if st=='look': p=0
    T=TAU*p; sn=math.sin
    lv={'listen':.55+.28*sn(T*3)+.17*sn(T*5+1),'speak':max(0,.5+.35*sn(T*4)+.25*sn(T*7+.6))}.get(st,0)
    hop=abs(sn(T)) if st=='happy' else 0; br=sn(T*(2 if st=='idle' else 1)); sq=1+.012*br+.03*lv*(st=='speak')+(.07*(hop-.45) if st=='happy' else .045*sn(T*4) if st=='eat' else 0)
    k=1.18; root.scale=(k/sq**.5,k/sq**.5,k*sq); root.location=(0,0,-.05+.035*br*(st!='happy')+hop*.2)
    root.rotation_euler=(.04+.02*br,{'think':.13+.04*sn(T),'happy':.11*sn(T),'sleep':.30,'listen':-.07,'sad':.10+.03*sn(T),'love':.16*sn(T)}.get(st,.03*sn(T)+.05*mx),{'think':.22+.08*sn(T),'idle':.16*sn(T),'speak':.07*sn(T*2),'happy':.12*sn(T)}.get(st,.52*mx))
    if st=='look': root.rotation_euler.x+=.27*my; root.location.x=.07*mx
    if st=='sad': root.rotation_euler.x+=.13; root.location.z-=.07
    if st=='dizzy': root.rotation_euler=(.04+.13*math.cos(T),.17*sn(T),.16*sn(T)); root.location.x=.06*sn(T)
    setcol(core,paint(st,T,lv)); EM.default_value={'sleep':.22,'listen':.62+.25*lv,'speak':.6+.3*lv}.get(st,.62); RIMEM.default_value=.55 if st=='sleep' else 1.15
    bl=st in('idle','listen','think','speak') and .60<p<.60+3.2/LEN[st]; e={'listen':.185+.02*lv,'speak':.165}.get(st,.165)
    for s,o in zip((-1,1),eyes):
        show(o,st not in('happy','sleep','dizzy','eat','love')); dx=.035 if st=='think' else .04*mx; dz=.05 if st=='think' else -.04 if st=='sad' else -.045*my; x=s*EX+dx; z=FZ+dz
        o.location=(x,surf(x,z,-.01),z); o.scale=(e*(1.08 if bl or st=='sleep' else 1),.05,e*(.16 if bl or st=='sleep' else 1))
    for s,o in zip((-1,1),arcs):
        show(o,st in('happy','sleep','eat','love')); a,z0=(.17,FZ+.01) if st in('happy','eat','love') else (-.075,FZ+.05); setpts(o,[(s*EX+u*.165,z0+a*(1-u*u)) for u in np.linspace(-1,1,17)])
    for s,o in zip((-1,1),giros):
        show(o,st=='dizzy'); setpts(o,[(s*EX+.175*u*math.cos(s*(u*2.4*TAU)-2*T),FZ+.02+.175*u*math.sin(s*(u*2.4*TAU)-2*T)) for u in np.linspace(.04,1,70)])
    X=np.linspace(-EX,EX,61); w=(1-(X/EX)**2)
    Z={'idle':-.012*w*(1+br),'listen':.055*lv*w*np.sin(26*X-T*3),'speak':(.03+.15*lv)*w*np.sin(17*X+T*4),'happy':-.05-.15*w,'sleep':-.03-.03*w,'think':0*w,'look':-.012*w,'dizzy':-.03*w+.045*w*np.sin(19*X+2*T),'eat':-.05-(.06+.07*sn(T*4))*w,'sad':-.13+(.11+.01*br)*w,'love':-.05-.15*w}[st]
    if st=='think': c=-EX*1.25+2.5*EX*((2*p)%1); Z=.10*np.exp(-((X-c)/.075)**2)*w+.0
    if st in('happy','sleep','dizzy','eat','sad','love'): X=X*{'sleep':.34,'happy':.62,'love':.62,'eat':.42,'sad':.46}.get(st,.55)
    off=(.035,.05) if st=='think' else (.04*mx,-.045*my); setpts(line,[(x+off[0],FZ+off[1]+z) for x,z in zip(X,Z)])
    for l,h in zip((rl,rr),RIM[st]): l.color=lin(h); l.energy=250 if st=='sleep' else 650
S.render.engine='CYCLES'; S.cycles.samples=72; S.cycles.use_denoising=True; S.cycles.max_bounces=6; S.cycles.transparent_max_bounces=8
try:
    pr=bpy.context.preferences.addons['cycles'].preferences; pr.compute_device_type='METAL'; pr.get_devices()
    for d in pr.devices: d.use=True
    S.cycles.device='GPU'
except Exception as x: print('CPU',x)
S.render.resolution_x=S.render.resolution_y=466; S.render.resolution_percentage=100; S.view_settings.view_transform='Standard'
S.render.image_settings.file_format='PNG'; S.render.image_settings.color_mode='RGB'
if MODE=='stills' and not ONLY: pose('idle',.1); bpy.ops.wm.save_as_mainfile(filepath=os.path.join(os.path.dirname(os.path.abspath(__file__)),'capsula.blend'))
if MODE=='puntos':
    from bpy_extras.object_utils import world_to_camera_view as ve
    def px(x,y,z): bpy.context.view_layer.update(); v=ve(S,cam,root.matrix_world@Vector((x,y,z))); return np.array([233+(v.x-.5)*466*.9,233-6-(v.y-.5)*466*.9])   # escala y altura de empacar.py
    F=[]
    for st in RIM:
        for i in range(LEN[st]):
            pose(st,i/LEN[st]); a,b=px(0,0,HL+1),px(0,0,-HL); d=a-b; c,l,r=px(0,-.92,FZ),px(-EX,surf(EX,FZ),FZ),px(EX,surf(EX,FZ),FZ); e=r-l
            F.append([a[0],a[1],math.degrees(math.atan2(d[0],-d[1])),c[0],c[1],math.degrees(math.atan2(e[1],e[0]))])
    with open(os.path.join(OUT,'puntos.h'),'w') as f: f.write('/* Lo genera capsula.py: por cuadro, cabeza x, y, giro y cara x, y, giro, en decimos. */\n#pragma once\n#include <stdint.h>\nstatic const int16_t PUNTOS[%d][6] = {\n'%len(F)+'\n'.join('{'+','.join(str(round(v*10)) for v in q)+'},' for q in F)+'\n};\n')
    sys.exit()
for st in (ONLY or RIM):
    fr_=[.2 if st=='happy' else .3] if MODE=='stills' else [i/LEN[st] for i in range(LEN[st])]
    for i,p in enumerate(fr_): pose(st,p); S.render.filepath=os.path.join(OUT,'%s_%03d.png'%(st,i)); bpy.ops.render.render(write_still=True)
print('LISTO')

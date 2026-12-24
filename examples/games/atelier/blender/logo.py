import bpy, numpy as np, sys
out=sys.argv[-1]
W,H=768,1024
rng=np.random.default_rng(7)
y,x=np.mgrid[0:H,0:W].astype(np.float32)
def srgb(c): return np.array(c,np.float32)/255.0
# off-white canvas: warm, with a faint weave and broad gesso strokes
img=np.ones((H,W,3),np.float32)*srgb((236,228,212))
weave=(np.sin(x*1.9)*np.sin(y*1.9))*0.012
img+=weave[...,None]
def smoothnoise(shape,scale,seed):
    r=np.random.default_rng(seed); g=r.random((shape[0]//scale+3,shape[1]//scale+3)).astype(np.float32)
    gy=y/scale; gx=x/scale; iy=gy.astype(int); ix=gx.astype(int); fy=gy-iy; fx=gx-ix
    fy=fy*fy*(3-2*fy); fx=fx*fx*(3-2*fx)
    a=g[iy,ix];b=g[iy,ix+1];c=g[iy+1,ix];d=g[iy+1,ix+1]
    return (a*(1-fx)+b*fx)*(1-fy)+(c*(1-fx)+d*fx)*fy
gesso=smoothnoise((H,W),90,1)*0.6+smoothnoise((H,W),25,2)*0.4
img*= (0.955+0.06*gesso)[...,None]
def stroke(img,p0,p1,width,color,seed,dry=0.35,load=1.0):
    r=np.random.default_rng(seed)
    p0=np.array(p0,np.float32);p1=np.array(p1,np.float32)
    d=p1-p0;L=np.linalg.norm(d);u=d/L;n=np.array([-u[1],u[0]])
    rx=x-p0[0];ry=y-p0[1]
    t=(rx*u[0]+ry*u[1])/L                 # 0..1 along
    s=(rx*n[0]+ry*n[1])/(width*0.5)       # -1..1 across
    # wobbly edges and a bent stroke
    bend=np.sin(t*3.1+seed)*0.12+np.sin(t*9.0+seed*2)*0.04
    s=s+bend
    edge=1.0+0.07*np.sin(t*11+seed)+0.05*np.sin(t*29+seed*3)+0.10*(smoothnoise((H,W),14,seed+40)-0.5)
    inside=(np.abs(s)<edge)&(t>-0.02)&(t<1.03)
    # round-ish start, ragged dry end
    start=((t>0.0)|(s*s+(t*L/(width*0.5))**2<1.0)).astype(np.float32)
    # bristles: streaks along the stroke, more gaps as the brush runs dry
    nb=60
    phase=r.random(nb)*6.28; amp=r.random(nb)
    bi=np.clip(((s+1.2)/2.4*nb).astype(int),0,nb-1)
    bristle=amp[bi]
    dryness=np.clip((t-(1-dry))/dry,0,1)*load
    keep=bristle>dryness*1.1-0.05+0.25*np.sin(t*40+phase[bi])*dryness
    cover=inside&keep
    a=np.clip(start,0,1)*cover
    # colour: lighter and darker bristle streaks, thicker paint in the middle
    shade=0.86+0.22*bristle+0.06*np.sin(t*15+phase[bi])
    col=np.array(color)[None,None,:]*shade[...,None]
    img[:]=img*(1-a[...,None])+col*a[...,None]
    # a darker rim where the paint piles at the edges
    rim=(a>0.5)&(np.abs(s)>edge*0.86)
    img[rim]*=0.88
red=srgb((206,58,44)); blue=srgb((30,132,196))
cx=W/2
stroke(img,(cx+20,170),(cx-230,880),120,red,3,dry=0.35)          # left leg, red, from the apex down
stroke(img,(cx-30,175),(cx+235,875),115,blue,5,dry=0.45)        # right leg, blue
stroke(img,(cx-190,600),(cx+195,560),80,red,9,dry=0.55)          # crossbar, red, over the blue
# a few flicked drops
for i,(px,py,rad,c) in enumerate([(cx+250,930,9,blue),(cx+205,960,6,blue),(cx-260,920,7,red),(cx+150,520,5,red)]):
    m=(x-px)**2+(y-py)**2<rad*rad; img[m]=c
img=np.clip(img,0,1)
im=bpy.data.images.new("logo",W,H,alpha=False)
rgba=np.concatenate([img[::-1],np.ones((H,W,1),np.float32)],axis=2)
im.pixels.foreach_set(rgba.ravel())
im.filepath_raw=out; im.file_format='PNG'; im.save()
print("OK")

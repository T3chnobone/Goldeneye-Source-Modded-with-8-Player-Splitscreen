# Original laptop gun models for GoldenEye: Source split screen (no Perfect Dark assets).
# Pure Python 3, no dependencies. Writes SMD/QC/VMT/TGA into the output folder.
# Usage: python make_laptopgun.py OUTDIR
import math, os, struct, sys
OUT = sys.argv[1] if len(sys.argv) > 1 else "."
os.makedirs(OUT, exist_ok=True)
def sub(a,b): return (a[0]-b[0],a[1]-b[1],a[2]-b[2])
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def norm(a):
    l=math.sqrt(sum(x*x for x in a)) or 1; return (a[0]/l,a[1]/l,a[2]/l)
class Mesh:
    def __init__(s): s.tris=[]
    def poly(s,mat,pts,uvscale=8.0,out=None,centre=None):
        n=norm(cross(sub(pts[1],pts[0]),sub(pts[2],pts[0])))
        if centre is not None:
            c=[sum(p[k] for p in pts)/len(pts) for k in range(3)]; out=sub(c,centre)
        if out is not None and sum(n[k]*out[k] for k in range(3))<0:
            pts=pts[::-1]; n=(-n[0],-n[1],-n[2])
        ax=max(range(3),key=lambda i:abs(n[i])); u_i,v_i=[i for i in range(3) if i!=ax]
        uv=lambda p:(p[u_i]/uvscale,p[v_i]/uvscale)
        for i in range(1,len(pts)-1):
            s.tris.append((mat,[(pts[0],n,uv(pts[0])),(pts[i],n,uv(pts[i])),(pts[i+1],n,uv(pts[i+1]))]))
def xf(p,T):
    R,t=T; return tuple(sum(R[i][j]*p[j] for j in range(3))+t[i] for i in range(3))
I3=((1,0,0),(0,1,0),(0,0,1))
def rotz(a): c,s=math.cos(a),math.sin(a); return ((c,-s,0),(s,c,0),(0,0,1))
def roty(a): c,s=math.cos(a),math.sin(a); return ((c,0,s),(0,1,0),(-s,0,c))
def box(m,mat,size,c,R=I3):
    sx,sy,sz=[v/2 for v in size]
    P=lambda x,y,z: xf((x*sx,y*sy,z*sz),(R,c))
    for f in [((1,-1,-1),(1,1,-1),(1,1,1),(1,-1,1)),((-1,1,-1),(-1,-1,-1),(-1,-1,1),(-1,1,1)),
              ((-1,1,-1),(-1,1,1),(1,1,1),(1,1,-1)),((-1,-1,-1),(1,-1,-1),(1,-1,1),(-1,-1,1)),
              ((-1,-1,1),(1,-1,1),(1,1,1),(-1,1,1)),((-1,1,-1),(1,1,-1),(1,-1,-1),(-1,-1,-1))]:
        m.poly(mat,[P(*v) for v in f],centre=c)
def prism(m,mat,pts,width,y=0.0):
    a=[(x,y-width/2,z) for x,z in pts]; b=[(x,y+width/2,z) for x,z in pts]
    for face,rev in ((a,False),(b,True)):
        for tri in earclip(pts):
            t=[face[i] for i in tri]
            m.poly(mat,t,out=(0,1 if rev else -1,0))
    n=len(pts); area=sum(pts[i][0]*pts[(i+1)%n][1]-pts[(i+1)%n][0]*pts[i][1] for i in range(n)); sgn=1 if area>0 else -1
    for i in range(n):
        j=(i+1)%n; dx=pts[j][0]-pts[i][0]; dz=pts[j][1]-pts[i][1]
        o=(dz*sgn,0,-dx*sgn); m.poly(mat,[a[i],a[j],b[j],b[i]],out=o)
def earclip(pts):
    idx=list(range(len(pts))); out=[]
    area=sum(pts[i][0]*pts[(i+1)%len(pts)][1]-pts[(i+1)%len(pts)][0]*pts[i][1] for i in range(len(pts)))
    if area<0: idx=idx[::-1]
    def inside(p,a,b,c):
        def s(p1,p2,p3): return (p1[0]-p3[0])*(p2[1]-p3[1])-(p2[0]-p3[0])*(p1[1]-p3[1])
        d1,d2,d3=s(p,a,b),s(p,b,c),s(p,c,a)
        return not ((d1<0 or d2<0 or d3<0) and (d1>0 or d2>0 or d3>0))
    while len(idx)>3:
        for k in range(len(idx)):
            i0,i1,i2=idx[k-1],idx[k],idx[(k+1)%len(idx)]
            a,b,c=pts[i0],pts[i1],pts[i2]
            if (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])<=0: continue
            if any(inside(pts[j],a,b,c) for j in idx if j not in (i0,i1,i2)): continue
            out.append((i0,i2,i1)); idx.pop(k); break
        else: break
    out.append((idx[0],idx[2],idx[1])); return out
def cyl(m,mat,r,length,c,R=I3,seg=12):
    ring=lambda x:[xf((x,r*math.cos(i*2*math.pi/seg),r*math.sin(i*2*math.pi/seg)),(R,c)) for i in range(seg)]
    A,B=ring(-length/2),ring(length/2)
    for i in range(seg):
        j=(i+1)%seg; m.poly(mat,[A[i],A[j],B[j],B[i]],centre=c)
    m.poly(mat,A,centre=c); m.poly(mat,B,centre=c)
def sphere(m,mat,r,c,seg=12,rings=8):
    V=lambda i,j:(c[0]+r*math.sin(math.pi*j/rings)*math.cos(2*math.pi*i/seg),c[1]+r*math.sin(math.pi*j/rings)*math.sin(2*math.pi*i/seg),c[2]+r*math.cos(math.pi*j/rings))
    for j in range(rings):
        for i in range(seg):
            p=[V(i,j),V(i+1,j),V(i+1,j+1),V(i,j+1)]
            if j==0: m.poly(mat,[p[0],p[3],p[2]],centre=c)
            elif j==rings-1: m.poly(mat,[p[0],p[3],p[1]],centre=c)
            else: m.poly(mat,[p[0],p[3],p[2],p[1]],centre=c)
UPR=roty(-math.pi/2)
T=1.8
def slab(m):
    prism(m,"lg_case",[(-12,-3),(0.5,-3),(0.5,3),(-12,3)],T)
    prism(m,"lg_case",[(0.5,-3),(10.5,-3),(11,-2.4),(11,0.6),(0.5,0.6)],T)
    prism(m,"lg_case",[(-1.5,3),(-0.6,3),(0.2,3.5),(8,3.5),(7.5,3.9),(-0.5,3.9)],T*0.7)
    cyl(m,"lg_grey",0.35,9,(5,0,1.2)); cyl(m,"lg_grey",0.35,9,(5,0,2.0))
    box(m,"lg_barrel",(1.6,T*0.8,1.0),(1.6,0,2.9)); cyl(m,"lg_lens",0.3,0.3,(2.5,0,2.9),seg=10)
    box(m,"lg_perf",(8,0.1,0.9),(4.8,T/2+0.03,0.95)); box(m,"lg_perf",(8,0.1,0.9),(4.8,-T/2-0.03,0.95))
    box(m,"lg_barrel",(0.08,T+0.04,6),(0.5,0,0))
def gun():
    m=Mesh(); slab(m)
    prism(m,"lg_barrel",[(-10,-3),(-9,-3),(-8.4,-5.3),(-4.3,-5.3),(-3.8,-3),(-2.8,-3),(-3.4,-6.2),(-9.2,-6.2)],T*0.8)
    box(m,"lg_grey",(0.4,0.4,1.0),(-6,0,-3.6))
    prism(m,"lg_barrel",[(7,-3),(10,-3),(10.4,-4.2),(7.4,-4.2)],T*1.4)
    return m
def sentry_gun():
    m=Mesh(); slab(m)
    cyl(m,"lg_grey",1.6,1.2,(11.6,0,-1.0)); cyl(m,"lg_barrel",1.3,2.4,(13.2,0,-1.0))
    for i in range(6):
        a=i*math.pi/3; cyl(m,"lg_barrel",0.42,4.2,(14.0,math.cos(a),-1.0+math.sin(a)),seg=8)
    cyl(m,"lg_grey",0.9,0.8,(0,0,-3.3),R=UPR)
    m.tris=[(mt,[((p[0],p[1],p[2]+4.9),n,uv) for p,n,uv in vs]) for mt,vs in m.tris]
    return m
def leg(m,mat,p0,p1,r,seg):
    d=sub(p1,p0); L=math.sqrt(sum(x*x for x in d)); x=norm(d)
    up=(0,0,1) if abs(x[2])<0.9 else (1,0,0)
    y=norm(cross(up,x)); z=cross(x,y); R=tuple((x[i],y[i],z[i]) for i in range(3))
    cyl(m,mat,r,L,tuple((p0[k]+p1[k])/2 for k in range(3)),R=R,seg=seg)
def tripod():
    m=Mesh(); H=10.0
    cyl(m,"lg_grey",1.0,0.6,(0,0,H-0.6),R=UPR,seg=16); sphere(m,"lg_barrel",1.3,(0,0,H))
    cyl(m,"lg_barrel",0.7,3.0,(0,0,H-2.2),R=UPR,seg=10); cyl(m,"lg_grey",1.3,1.4,(0,0,H-4.2),R=UPR)
    for i in range(3):
        a=i*2*math.pi/3
        top=(0.9*math.cos(a),0.9*math.sin(a),H-4.4); foot=(7.5*math.cos(a),7.5*math.sin(a),0.3)
        leg(m,"lg_barrel",top,foot,0.35,8)
        box(m,"lg_perf",(1.6,1.0,0.4),(foot[0],foot[1],0.2),R=rotz(a))
        b1=tuple(top[k]+(foot[k]-top[k])*0.55 for k in range(3)); leg(m,"lg_grey",(0,0,H-6.5),b1,0.18,6)
    return m
def write_smd(m,name):
    L=['version 1','nodes','0 "root" -1','end','skeleton','time 0','0 0 0 0 0 0 0','end','triangles']
    for mat,vs in m.tris:
        L.append(mat)
        for p,n,uv in vs: L.append("0 %.3f %.3f %.3f %.3f %.3f %.3f %.4f %.4f"%(p+n+uv))
    L.append('end'); open(os.path.join(OUT,name),'w').write("\n".join(L)+"\n")
    print(name,len(m.tris),"triangles")
write_smd(gun(),"laptopgun_ref.smd"); write_smd(sentry_gun(),"laptopsentry_gun_ref.smd"); write_smd(tripod(),"laptopsentry_tripod_ref.smd")
open(os.path.join(OUT,"idle.smd"),"w").write('version 1\nnodes\n0 "root" -1\nend\nskeleton\ntime 0\n0 0 0 0 0 0 0\nend\n')
def tga(name,w,h,px):
    hdr=struct.pack("<BBBHHBHHHHBB",0,0,2,0,0,0,0,0,w,h,24,0)
    data=bytearray()
    for y in range(h-1,-1,-1):
        for x in range(w):
            r,g,b=px(x,y); data+=bytes((b,g,r))
    open(os.path.join(OUT,name+".tga"),"wb").write(hdr+data)
def case_px(x,y):
    v=22+(8 if ((x+y)%40)<10 else 0); return (v,v,v+3)
def grey_px(x,y): return (118,120,124) if (y%16) in (8,9) else (150,152,156)
def perf_px(x,y):
    dx,dy=(x%10)-6,(y%10)-6; return (8,8,9) if dx*dx+dy*dy<=6 else (40,40,44)
tga("lg_case",256,256,case_px); tga("lg_grey",128,128,grey_px); tga("lg_perf",128,128,perf_px)
tga("lg_barrel",16,16,lambda x,y:(10,10,12)); tga("lg_lens",16,16,lambda x,y:(80,170,255))
for t in ("case","grey","perf","barrel"):
    open(os.path.join(OUT,"lg_%s.vmt"%t),"w").write('"VertexLitGeneric"\n{\n\t"$basetexture" "models/weapons/laptopgun/lg_%s"\n}\n'%t)
open(os.path.join(OUT,"lg_lens.vmt"),"w").write('"VertexLitGeneric"\n{\n\t"$basetexture" "models/weapons/laptopgun/lg_lens"\n\t"$selfillum" "1"\n}\n')
for n,ref,muz in (("w_laptopgun","laptopgun_ref","9.6 0 1.6"),("laptopsentry_gun","laptopsentry_gun_ref","16.2 0 3.9"),("laptopsentry_tripod","laptopsentry_tripod_ref",None)):
    q=['$modelname "weapons/laptopgun/%s.mdl"'%n,'$cdmaterials "models/weapons/laptopgun/"','$scale 1.0','$surfaceprop "metal"',
       '$body body "%s.smd"'%ref,'$sequence idle "idle.smd" fps 1','$collisionmodel "%s.smd" { $concave $mass 10 }'%ref]
    if muz: q.insert(5,'$attachment "muzzle" "root" %s rotate 0 0 0'%muz)
    open(os.path.join(OUT,n+".qc"),"w").write("\n".join(q)+"\n")
print("done")

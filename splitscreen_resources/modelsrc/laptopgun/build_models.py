# Builds the compile-ready sources for the Laptop Gun's world and view models from the meshes
# make_laptopgun.py writes, rigged to the skeletons of GES's own ZMG models (so the world model
# bonemerges onto a player's hand like the ZMG and the view model plays the ZMG's animations).
# Usage: python build_models.py SRCDIR ZMGDIR
# (studiomdl turns every $sequence 90 degrees about Z by default; 'rotate -90' keeps the ZMG's
# animation poses exactly as decoded.)
import math, os, sys
from mdlinfo import read, eul2mat
from mdlanim import decode

SRC = sys.argv[1]; ZMG = sys.argv[2]
S = 0.6          # Laptop gun size: about 14 units long (the ZMG is about 11)
GUN_MUZZLE = (9.6, 0.0, 1.6)     # Front of the rails, gun space
GUN_GRIP = (-6.0, 0.0, -4.5)     # Inside the grip loop, gun space
GUN_SHELL = (-0.2, -1.0, 2.6)    # Right side, by the sight

def mmul(A, B): return [[sum(A[i][k]*B[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
def mvec(A, v): return tuple(sum(A[i][k]*v[k] for k in range(3)) for i in range(3))
def tr(A): return [[A[j][i] for j in range(3)] for i in range(3)]
def add(a, b): return tuple(a[i]+b[i] for i in range(3))
def sub(a, b): return tuple(a[i]-b[i] for i in range(3))
def scl(a, s): return tuple(x*s for x in a)

def world(bones, pose=None):
    # pose: {i: (pos, rot)} or None for the bind pose. Returns [(R, t)] model space
    W = []
    for i, b in enumerate(bones):
        pos, rot = pose[i] if pose else (b['pos'], b['rot'])
        R = eul2mat(rot)
        if b['parent'] < 0: W.append((R, tuple(pos)))
        else:
            PR, Pt = W[b['parent']]; W.append((mmul(PR, R), add(mvec(PR, pos), Pt)))
    return W

def read_smd_tris(path):
    tris = []; lines = open(path).read().split('\n'); i = lines.index('triangles') + 1
    while lines[i] != 'end':
        mat = lines[i]; vs = []
        for k in range(3):
            f = lines[i+1+k].split(); vs.append((tuple(map(float, f[1:4])), tuple(map(float, f[4:7])), tuple(map(float, f[7:9]))))
        tris.append((mat, vs)); i += 4
    return tris

def skeleton_lines(bones, pose=None):
    L = ['version 1', 'nodes'] + ['%d "%s" %d' % (i, b['name'], b['parent']) for i, b in enumerate(bones)] + ['end', 'skeleton', 'time 0']
    for i, b in enumerate(bones):
        pos, rot = pose[i] if pose else (b['pos'], b['rot'])
        L.append('%d %.6f %.6f %.6f %.6f %.6f %.6f' % ((i,) + tuple(pos) + tuple(rot)))
    L.append('end'); return L

def write_ref(path, bones, tris, bone, mapfn, rotmat):
    L = skeleton_lines(bones) + ['triangles']
    for mat, vs in tris:
        L.append(mat)
        for p, n, uv in vs:
            q = mapfn(p); m = mvec(rotmat, n)
            L.append('%d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f' % ((bone,) + q + m + uv))
    L.append('end'); open(path, 'w').write('\n'.join(L) + '\n')

def write_anim(path, bones, frames, override):
    L = ['version 1', 'nodes'] + ['%d "%s" %d' % (i, b['name'], b['parent']) for i, b in enumerate(bones)] + ['end', 'skeleton']
    for fi, pose in enumerate(frames):
        L.append('time %d' % fi)
        for i in range(len(bones)):
            pos, rot = pose[i]
            if i in override: pos = override[i]
            L.append('%d %.6f %.6f %.6f %.6f %.6f %.6f' % ((i,) + tuple(pos) + tuple(rot)))
    L.append('end'); open(path, 'w').write('\n'.join(L) + '\n')

def bbox_smd(path, bones, bone, lo, hi):
    # A box hull for physics, in model space
    L = skeleton_lines(bones) + ['triangles']
    x0, y0, z0 = lo; x1, y1, z1 = hi
    P = [(x0,y0,z0),(x1,y0,z0),(x1,y1,z0),(x0,y1,z0),(x0,y0,z1),(x1,y0,z1),(x1,y1,z1),(x0,y1,z1)]
    for a, b, c in ((0,2,1),(0,3,2),(4,5,6),(4,6,7),(0,1,5),(0,5,4),(2,3,7),(2,7,6),(1,2,6),(1,6,5),(0,4,7),(0,7,3)):
        L.append('lg_case')
        for k in (a, b, c): L.append('%d %.4f %.4f %.4f 0 0 1 0 0' % ((bone,) + P[k]))
    L.append('end'); open(path, 'w').write('\n'.join(L) + '\n')

def events_qc(seq):
    out = []
    for cyc, ev, opts, name in seq['events']:
        out.append('\t{ event %s %d "%s" }' % (name if name else str(ev), 0, opts))
    return out

tris = read_smd_tris(os.path.join(SRC, 'laptopgun_ref.smd'))

# ---------------------------------------------------------------- world model
winfo, wanims, wseqs = decode(os.path.join(ZMG, 'w_zmg.mdl'))
wb = winfo['bones']; WB = world(wb)
names = [b['name'] for b in wb]
HAND = names.index('ValveBiped.Bip01_R_Hand'); MUZ = names.index('ValveBiped.Muzzle'); SHELL = names.index('ValveBiped.ShellEject')
# The ZMG lies with its barrel along -X, up +Y, left +Z in its bind pose; its grip (the magazine
# well, where the palm is) is about (0.4, -4, 0.05)
M = [[-1, 0, 0], [0, 0, 1], [0, 1, 0]]
ZGRIP = (0.4, -4.0, 0.05)
wmap = lambda g: add(ZGRIP, mvec(M, scl(sub(g, GUN_GRIP), S)))
HR, Ht = WB[HAND]
def local_to_hand(p): return mvec(tr(HR), sub(p, Ht))
muz_local = local_to_hand(wmap(GUN_MUZZLE)); shell_local = local_to_hand(wmap(GUN_SHELL))
# Bones: only change where the muzzle and shell ejection sit
wb2 = [dict(b) for b in wb]; wb2[MUZ]['pos'] = muz_local; wb2[SHELL]['pos'] = shell_local
OUTW = os.path.join(SRC, 'world'); os.makedirs(OUTW, exist_ok=True)
write_ref(os.path.join(OUTW, 'w_laptopgun_ref.smd'), wb2, tris, HAND, wmap, M)
pts = [wmap(p) for _, vs in tris for p, _, _ in vs]
lo = tuple(min(p[k] for p in pts) for k in range(3)); hi = tuple(max(p[k] for p in pts) for k in range(3))
bbox_smd(os.path.join(OUTW, 'w_laptopgun_phys.smd'), wb2, HAND, lo, hi)
print('w_laptopgun bbox', [round(x, 2) for x in lo], [round(x, 2) for x in hi], 'muzzle (hand local)', [round(x, 2) for x in muz_local])
qc = ['$modelname "weapons/laptopgun/w_laptopgun.mdl"', '$cdmaterials "models/weapons/laptopgun/"', '$surfaceprop "weapon"',
      '$bodygroup "studio"', '{', '\tstudio "w_laptopgun_ref.smd"', '}',
      '$attachment "muzzle" "ValveBiped.Muzzle" 0 0 0 rotate 0 0 0',
      '$attachment "shell" "ValveBiped.ShellEject" 0 0 0 rotate 0 0 0']
for seq, ai in wseqs:
    a = wanims[ai]; fn = 'w_%s.smd' % seq['label']
    write_anim(os.path.join(OUTW, fn), wb2, a['frames'], {MUZ: muz_local, SHELL: shell_local})
    qc.append('$sequence "%s" "%s" fps %g rotate -90 %s %s 1' % (seq['label'], fn, a['fps'], 'loop' if seq['label'] == 'idle' else '', seq['act']))
    ev = events_qc(seq)
    if ev: qc[-1] += ' {'; qc += ev; qc.append('}')
qc += ['$collisionmodel "w_laptopgun_phys.smd"', '{', '\t$mass 6', '\t$inertia 1', '\t$damping 0', '\t$rotdamping 0', '}']
open(os.path.join(OUTW, 'w_laptopgun.qc'), 'w').write('\n'.join(qc) + '\n')

# ---------------------------------------------------------------- view model
vinfo, vanims, vseqs = decode(os.path.join(ZMG, 'v_zmg.mdl'))
vb = vinfo['bones']; VB = world(vb)
idle = [vanims[ai] for seq, ai in vseqs if seq['label'] == 'idle'][0]['frames'][0]
VI = world(vb, idle)
# Where the ZMG's muzzle shows on screen (model space with the idle pose): the laptop gun's
# rail front goes there, level, centred on the same line
ZM = VI[1][1]
vdisp = lambda g: add(ZM, scl(sub(g, GUN_MUZZLE), S))
BR, Bt = VB[0]; IR, It = VI[0]
vmap = lambda g: add(mvec(BR, mvec(tr(IR), sub(vdisp(g), It))), Bt)   # into the bind pose
vrot = mmul(BR, tr(IR))
OUTV = os.path.join(SRC, 'view'); os.makedirs(OUTV, exist_ok=True)
write_ref(os.path.join(OUTV, 'v_laptopgun_ref.smd'), vb, tris, 0, vmap, vrot)
dp = [vdisp(p) for _, vs in tris for p, _, _ in vs]
print('v_laptopgun on screen (idle) bbox', [round(min(p[k] for p in dp), 2) for k in range(3)], [round(max(p[k] for p in dp), 2) for k in range(3)], 'zmg muzzle', [round(x, 2) for x in ZM])
qc = ['$modelname "weapons/laptopgun/v_laptopgun.mdl"', '$cdmaterials "models/weapons/laptopgun/"', '$surfaceprop "weapon"',
      '$bodygroup "studio"', '{', '\tstudio "v_laptopgun_ref.smd"', '}',
      '$attachment "muzzle" "muzzle.bone1" 0 0 0 rotate 0 90 0',
      '$attachment "eject" "eject.bone1" 0 0 0 rotate 0 90 0']
for seq, ai in vseqs:
    a = vanims[ai]; fn = 'v_%s.smd' % seq['label']
    write_anim(os.path.join(OUTV, fn), vb, a['frames'], {})
    flags = {'idle': 'loop', 'fire1': 'snap'}.get(seq['label'], '')
    qc.append('$sequence "%s" "%s" fps %g rotate -90 %s %s 1' % (seq['label'], fn, a['fps'], flags, seq['act']))
    ev = events_qc(seq)
    if ev: qc[-1] += ' {'; qc += ev; qc.append('}')
open(os.path.join(OUTV, 'v_laptopgun.qc'), 'w').write('\n'.join(qc) + '\n')
print('done')

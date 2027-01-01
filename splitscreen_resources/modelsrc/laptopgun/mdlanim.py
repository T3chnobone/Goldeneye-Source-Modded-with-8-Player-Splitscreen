# Decode the bone animation of a simple Source MDL (v48), all frames, as local pos + RadianEuler per bone.
# Writes one SMD animation per sequence into OUTDIR using the model's own skeleton.
# Usage: python mdlanim.py model.mdl OUTDIR
import struct, sys, math, os
from mdlinfo import read, cstr

def q48(b):
    x, y, z = struct.unpack('<HHH', b)
    wneg = z >> 15; z &= 0x7fff
    fx = (x - 32768) / 32768.0; fy = (y - 32768) / 32768.0; fz = (z - 16384) / 16384.0
    w = math.sqrt(max(0.0, 1 - fx*fx - fy*fy - fz*fz))
    return (fx, fy, fz, -w if wneg else w)

def q64(b):
    v = struct.unpack('<Q', b)[0]
    x = v & 0x1fffff; y = (v >> 21) & 0x1fffff; z = (v >> 42) & 0x1fffff; wneg = v >> 63
    fx = (x - 1048576) / 1048576.5; fy = (y - 1048576) / 1048576.5; fz = (z - 1048576) / 1048576.5
    w = math.sqrt(max(0.0, 1 - fx*fx - fy*fy - fz*fz))
    return (fx, fy, fz, -w if wneg else w)

def half(b):
    return struct.unpack('<e', b)[0]

def quat2euler(q):
    # Source QuaternionAngles -> RadianEuler (roll x, pitch y, yaw z)
    x, y, z, w = q
    m = [[1-2*y*y-2*z*z, 2*x*y-2*w*z, 2*x*z+2*w*y],
         [2*x*y+2*w*z, 1-2*x*x-2*z*z, 2*y*z-2*w*x],
         [2*x*z-2*w*y, 2*y*z+2*w*x, 1-2*x*x-2*y*y]]
    xy = math.sqrt(m[0][0]**2 + m[1][0]**2)
    if xy > 0.001:
        pitch = math.atan2(-m[2][0], xy); yaw = math.atan2(m[1][0], m[0][0]); roll = math.atan2(m[2][1], m[2][2])
    else:
        pitch = math.atan2(-m[2][0], xy); yaw = math.atan2(-m[0][1], m[1][1]); roll = 0
    return (roll, pitch, yaw)

def animvalue(d, o, frame):
    # mstudioanimvalue_t RLE: [valid, total] then valid shorts
    k = frame
    while True:
        valid, total = d[o], d[o + 1]
        if total == 0: return 0
        if k < total:
            idx = min(k, valid - 1)
            return struct.unpack_from('<h', d, o + 2 * (1 + idx))[0]
        k -= total
        o += 2 * (valid + 1)

def decode(path):
    info = read(path); d = open(path, 'rb').read()
    u = lambda fmt, o: struct.unpack_from(fmt, d, o)
    bones = info['bones']
    # bone scales
    for i, b in enumerate(bones):
        o = u('<i', 160)[0] + i * 216
        b['posscale'] = u('<3f', o + 72); b['rotscale'] = u('<3f', o + 84)
    na, ai = u('<ii', 180)
    anims = []
    for i in range(na):
        o = ai + i * 100
        name = cstr(d, o + u('<i', o + 4)[0]); fps = u('<f', o + 8)[0]; flags = u('<i', o + 12)[0]; nf = u('<i', o + 16)[0]
        animblock, animindex = u('<ii', o + 52)
        sectionindex, sectionframes = u('<ii', o + 80)
        assert animblock == 0 and sectionframes == 0, (name, animblock, sectionframes)
        frames = []
        for f in range(nf):
            pose = {j: (b['pos'], b['rot']) for j, b in enumerate(bones)}
            p = o + animindex
            while True:
                bone, fl, nxt = u('<BBh', p)
                b = bones[bone]; q = p + 4
                rot = b['rot']; pos = b['pos']
                if fl & 0x20: rot = quat2euler(q64(d[q:q + 8])); q += 8
                if fl & 0x02: rot = quat2euler(q48(d[q:q + 6])); q += 6
                if fl & 0x08:
                    offs = u('<3h', q); r = []
                    for k in range(3):
                        v = animvalue(d, q + offs[k], f) * b['rotscale'][k] if offs[k] else 0
                        r.append(v + (0 if fl & 0x10 else b['rot'][k]))
                    rot = tuple(r); q += 6
                if fl & 0x01: pos = tuple(half(d[q + 2*k:q + 2*k + 2]) for k in range(3)); q += 6
                if fl & 0x04:
                    offs = u('<3h', q); r = []
                    for k in range(3):
                        v = animvalue(d, q + offs[k], f) * b['posscale'][k] if offs[k] else 0
                        r.append(v + (0 if fl & 0x10 else b['pos'][k]))
                    pos = tuple(r); q += 6
                pose[bone] = (pos, rot)
                if nxt == 0: break
                p += nxt
            frames.append(pose)
        anims.append(dict(name=name, fps=fps, frames=frames, flags=flags))
    # sequences -> first anim
    ns, si = u('<ii', 188)
    seqmap = []
    for i in range(ns):
        o = si + i * 212
        aii = u('<i', o + 60)[0]
        seqmap.append((info['seqs'][i], u('<h', o + aii)[0]))
    return info, anims, seqmap

if __name__ == '__main__':
    info, anims, seqmap = decode(sys.argv[1])
    out = sys.argv[2] if len(sys.argv) > 2 else None
    for seq, ai in seqmap:
        a = anims[ai]
        print(seq['label'], seq['act'], 'anim', a['name'], 'fps', a['fps'], 'frames', len(a['frames']))
        for fi in (0, len(a['frames']) // 2, len(a['frames']) - 1):
            print('   frame', fi, {info['bones'][j]['name']: ([round(x, 3) for x in p], [round(math.degrees(x), 1) for x in r]) for j, (p, r) in a['frames'][fi].items() if j == 0})
        if out:
            os.makedirs(out, exist_ok=True)
            L = ['version 1', 'nodes'] + ['%d "%s" %d' % (j, b['name'], b['parent']) for j, b in enumerate(info['bones'])] + ['end', 'skeleton']
            for fi, pose in enumerate(a['frames']):
                L.append('time %d' % fi)
                for j in range(len(info['bones'])):
                    p, r = pose[j]; L.append('%d %.6f %.6f %.6f %.6f %.6f %.6f' % ((j,) + tuple(p) + tuple(r)))
            L.append('end')
            open(os.path.join(out, 'anim_%s.smd' % seq['label']), 'w').write('\n'.join(L) + '\n')

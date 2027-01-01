# Minimal Source MDL (v48/49) reader: bones, attachments, sequences, bbox of the VVD mesh per bone.
# Usage: python mdlinfo.py model.mdl
import struct, sys, math, os

def cstr(d, o):
    e = d.index(b'\0', o); return d[o:e].decode('latin1')

def read(path):
    d = open(path, 'rb').read()
    u = lambda fmt, o: struct.unpack_from(fmt, d, o)
    info = {'name': cstr(d, 12), 'version': u('<i', 4)[0]}
    nb, bi = u('<ii', 156)
    bones = []
    for i in range(nb):
        o = bi + i * 216
        ni, parent = u('<ii', o)
        pos = u('<3f', o + 32); quat = u('<4f', o + 44); rot = u('<3f', o + 60)
        p2b = u('<12f', o + 96)
        bones.append(dict(name=cstr(d, o + ni), parent=parent, pos=pos, quat=quat, rot=rot, p2b=p2b))
    na, ai = u('<ii', 240)
    atts = []
    for i in range(na):
        o = ai + i * 92
        ni, fl, bone = u('<iIi', o)
        m = u('<12f', o + 12)
        atts.append(dict(name=cstr(d, o + ni), bone=bone, m=m))
    ns, si = u('<ii', 188)
    seqs = []
    for i in range(ns):
        o = si + i * 212
        lab = u('<i', o + 4)[0]; act = u('<i', o + 8)[0]
        flags, actnum, actweight, numevents, eventindex = u('<5i', o + 12)
        evs = []
        for k in range(numevents):
            eo = o + eventindex + k * 80
            cyc, ev, typ = u('<fii', eo)
            opts = d[eo + 12:eo + 76].split(b'\0')[0].decode('latin1')
            nameidx = u('<i', eo + 76)[0]
            evs.append((round(cyc, 3), ev, opts, cstr(d, eo + nameidx) if nameidx else ''))
        seqs.append(dict(label=cstr(d, o + lab), act=cstr(d, o + act), events=evs))
    info.update(bones=bones, atts=atts, seqs=seqs)
    # textures
    nt, ti = u('<ii', 204)
    info['textures'] = [cstr(d, ti + i * 64 + u('<i', ti + i * 64)[0]) for i in range(nt)]
    ncd, cdi = u('<ii', 212)
    info['cdtextures'] = [cstr(d, u('<i', cdi + i * 4)[0]) for i in range(ncd)]
    # bodyparts
    nbp, bpi = u('<ii', 232)
    bps = []
    for i in range(nbp):
        o = bpi + i * 16
        ni, nm, base, mi = u('<4i', o)
        models = []
        for k in range(nm):
            mo = o + mi + k * 148
            mname = d[mo:mo + 64].split(b'\0')[0].decode('latin1')
            nmesh, meshidx = u('<ii', mo + 72)
            nverts, vidx = u('<ii', mo + 80)
            meshes = []
            for j in range(nmesh):
                me = mo + meshidx + j * 116
                mat, modelidx, nv, voff = u('<4i', me)
                meshes.append(dict(material=mat, nverts=nv, voff=voff))
            models.append(dict(name=mname, nverts=nverts, vidx=vidx // 48, meshes=meshes))
        bps.append(dict(name=cstr(d, o + ni), models=models))
    info['bodyparts'] = bps
    vvd = path[:-4] + '.vvd'
    if os.path.exists(vvd):
        v = open(vvd, 'rb').read()
        nlod0 = struct.unpack_from('<i', v, 16)[0]
        nfix, fixs, vstart = struct.unpack_from('<3i', v, 48)
        verts = []
        for i in range(nlod0):
            o = vstart + i * 48
            w = struct.unpack_from('<3f', v, o); b = struct.unpack_from('<3B', v, o + 12); n = v[o + 15]
            p = struct.unpack_from('<3f', v, o + 16)
            verts.append((p, b[0], n))
        info['verts'] = verts
    return info

def eul2mat(r):
    # Source RadianEuler (x=roll, y=pitch, z=yaw) -> 3x3
    sr, cr = math.sin(r[0]), math.cos(r[0]); sp, cp = math.sin(r[1]), math.cos(r[1]); sy, cy = math.sin(r[2]), math.cos(r[2])
    return [[cp*cy, sr*sp*cy - cr*sy, cr*sp*cy + sr*sy],
            [cp*sy, sr*sp*sy + cr*cy, cr*sp*sy - sr*cy],
            [-sp, sr*cp, cr*cp]]

if __name__ == '__main__':
    info = read(sys.argv[1])
    print(info['name'], 'v', info['version'])
    for i, b in enumerate(info['bones']):
        print('bone', i, b['name'], 'parent', b['parent'], 'pos', [round(x, 3) for x in b['pos']], 'rot', [round(math.degrees(x), 2) for x in b['rot']])
    for a in info['atts']:
        print('att', a['name'], 'bone', a['bone'], [round(x, 3) for x in a['m']])
    for s in info['seqs']:
        print('seq', s['label'], s['act'], s['events'])
    print('textures', info['textures'], info['cdtextures'])
    for bp in info['bodyparts']:
        for m in bp['models']:
            print('bodypart', bp['name'], 'model', m['name'], 'verts', m['nverts'], 'meshes', [(x['material'], x['nverts']) for x in m['meshes']])
            if 'verts' in info:
                for me in m['meshes']:
                    vs = info['verts'][m['vidx'] + me['voff']: m['vidx'] + me['voff'] + me['nverts']]
                    if not vs: continue
                    bones = sorted(set(x[1] for x in vs))
                    lo = [round(min(x[0][k] for x in vs), 2) for k in range(3)]; hi = [round(max(x[0][k] for x in vs), 2) for k in range(3)]
                    print('   mesh mat', info['textures'][me['material']] if me['material'] < len(info['textures']) else me['material'], 'bones', [info['bones'][b]['name'] for b in bones], 'bbox', lo, hi)

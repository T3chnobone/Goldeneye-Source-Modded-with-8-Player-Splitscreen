#!/usr/bin/env python3
# Makes the controller pictures for the lobby's Players list (CGESSPlayerList in
# ge_splitscreen_menu.cpp) from Pad Hub's assets (github.com/T3chnobone/Pad-Hub, assets/*.png,
# 1152x864 with alpha):
#   VGUI/splitscreen/pad_x360       Xbox 360 pad, ring of light unlit
#   VGUI/splitscreen/pad_x360_q1-4  just the lit ring quadrant for XInput slot 1-4 (top-left,
#                                   top-right, bottom-left, bottom-right), drawn over pad_x360
#   VGUI/splitscreen/pad_xone       Xbox One pad
#   VGUI/splitscreen/pad_ps4/_ps5   PS4 / PS5 pad, light bar off
#   VGUI/splitscreen/pad_ps4_bar/_ps5_bar  the light bar alone in white: the game tints it
# The picture fills the top 256x192 of each 256x256 texture (texcoords 0-1 x 0-0.75).
#   make_lobby_pads.py <Pad Hub assets dir> <materials/VGUI/splitscreen dir>
# Needs Pillow.
from PIL import Image, ImageDraw, ImageFilter
import os, struct, sys

SRC, OUT = sys.argv[1], sys.argv[2]
TW, TH, PH = 256, 256, 192
# The lights are drawn thicker than on the real pad so they still show when the
# picture is ~60 px tall (a 1080p Players list); sizes are in the 1152x864 picture
K = 864 / 58.0


def vtf(img, path):
    """VTF 7.2, BGRA8888, full mip chain, no thumbnail."""
    mips = []
    m = img
    while True:
        mips.append(m)
        if m.width == 1 and m.height == 1:
            break
        m = m.resize((max(1, m.width // 2), max(1, m.height // 2)), Image.LANCZOS)
    hdr = bytearray(80)
    hdr[0:4] = b'VTF\0'
    struct.pack_into('<II I', hdr, 4, 7, 2, 80)
    flags = 0x4 | 0x8 | 0x2000          # clamp S/T, 8 bit alpha
    struct.pack_into('<HHIHH', hdr, 16, img.width, img.height, flags, 1, 0)
    struct.pack_into('<fff', hdr, 32, 0.5, 0.5, 0.5)
    struct.pack_into('<f', hdr, 48, 1.0)
    struct.pack_into('<i', hdr, 52, 12)  # IMAGE_FORMAT_BGRA8888
    hdr[56] = len(mips)
    struct.pack_into('<i', hdr, 57, -1)  # no low res image
    hdr[61] = hdr[62] = 0
    struct.pack_into('<H', hdr, 63, 1)
    data = bytearray()
    for m in reversed(mips):             # smallest mip first
        px = m.tobytes()
        b = bytearray(len(px))
        b[0::4] = px[2::4]; b[1::4] = px[1::4]; b[2::4] = px[0::4]; b[3::4] = px[3::4]
        data += b
    with open(path + '.vtf', 'wb') as f:
        f.write(bytes(hdr) + bytes(data))
    name = os.path.basename(path)
    with open(path + '.vmt', 'w', newline='\r\n') as f:
        f.write('"UnlitGeneric"\n{\n\t"$basetexture"\t"VGUI/splitscreen/%s"\n\t"$translucent"\t"1"\n'
                '\t"$vertexcolor"\t"1"\n\t"$vertexalpha"\t"1"\n\t"$ignorez"\t"1"\n\t"$no_fullbright" "1"\n}\n' % name)


def save(big, name):
    small = big.resize((TW, PH), Image.LANCZOS)
    tex = Image.new('RGBA', (TW, TH), (0, 0, 0, 0))
    tex.alpha_composite(small, (0, 0))
    # Keep the colour of see-through pixels near the picture so filtering doesn't fringe dark
    vtf(tex, os.path.join(OUT, name))


def blank():
    return Image.new('RGBA', (1152, 864), (0, 0, 0, 0))


def glowed(top, glow, blur=18):
    out = blank()
    out = Image.alpha_composite(out, glow.filter(ImageFilter.GaussianBlur(blur)))
    return Image.alpha_composite(out, top)


pic = {k: Image.open(os.path.join(SRC, k + '.png')).convert('RGBA') for k in ('xbox360', 'xboxone', 'ps4', 'ps5')}

# Xbox 360: ring unlit in the base, one overlay per lit quadrant
CX, CY, R1 = 573, 277, 61
R0 = min(50, R1 - 2.2 * K)
STARTS = [180, 270, 90, 0]          # PIL angles, clockwise from 3 o'clock: q1 top-left ...
base = pic['xbox360'].copy()
d = ImageDraw.Draw(base)
for q in range(4):
    d.arc([CX - R1, CY - R1, CX + R1, CY + R1], STARTS[q] + 7, STARTS[q] + 83, fill=(70, 74, 80, 220), width=int(R1 - R0))
save(base, 'pad_x360')
for q in range(4):
    top, glow = blank(), blank()
    ImageDraw.Draw(top).arc([CX - R1, CY - R1, CX + R1, CY + R1], STARTS[q] + 7, STARTS[q] + 83, fill=(120, 255, 120, 255), width=int(R1 - R0))
    a0 = STARTS[q] + 3
    ImageDraw.Draw(glow).arc([CX - R1 - 25, CY - R1 - 25, CX + R1 + 25, CY + R1 + 25], a0, a0 + 84, fill=(120, 255, 120, 160), width=int(R1 - R0 + 45))
    save(glowed(top, glow), 'pad_x360_q%d' % (q + 1))

save(pic['xboxone'], 'pad_xone')
save(pic['ps4'], 'pad_ps4')
save(pic['ps5'], 'pad_ps5')

# Light bars in white (with a white glow): the game draws them tinted with the player colour
W = (255, 255, 255)
top, glow = blank(), blank()
t = max(12, 2.2 * K)
for xs in ((362, 396), (790, 756)):
    pts = [(xs[0] - t / 2, 140), (xs[0] + t / 2, 140), (xs[1] + t / 2, 312), (xs[1] - t / 2, 312)]
    ImageDraw.Draw(glow).polygon([(x + (-25 if i in (0, 3) else 25), y + (-15 if i < 2 else 15)) for i, (x, y) in enumerate(pts)], fill=W + (170,))
    ImageDraw.Draw(top).polygon(pts, fill=W + (255,))
save(glowed(top, glow), 'pad_ps5_bar')

top, glow = blank(), blank()
t = max(16, 2.2 * K)
ImageDraw.Draw(glow).rounded_rectangle([440, 151 - 20, 710, 151 + t + 20], radius=30, fill=W + (170,))
ImageDraw.Draw(top).rounded_rectangle([456, 151, 694, 151 + t], radius=t / 2, fill=W + (255,))
save(glowed(top, glow), 'pad_ps4_bar')
print('done')

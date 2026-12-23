"""Trace Heidi into heidi.json, the polygons silk.py prints.

usage: python3 trace_heidi.py orpheus_heidi.png     (needs opencv-python-headless, numpy, shapely)

Source: src/assets/images/orpheus_heidi.png in github.com/hackclub/readme. Heidi is Hack Club's raccoon.
Silkscreen prints one colour, so white fur and the red mug print, and black lines, her mask and the cocoa stay bare.
"""
import json, os, sys
import cv2, numpy as np
from shapely.geometry import Polygon
from shapely.ops import unary_union

HERE = os.path.dirname(os.path.abspath(__file__))
HEIGHT = 1.0        # output is unit height, centred, y up


def disc(d): return cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (d, d))


def polygons(mask):
    """filled polygons with holes from a boolean mask"""
    soft = cv2.GaussianBlur(mask.astype(np.float32)*255, (0, 0), 1.6)          # take the pixel teeth down a little
    cs, tree = cv2.findContours((soft > 127).astype(np.uint8), cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
    out = []
    for k, c in enumerate(cs):
        if tree[0][k][3] >= 0 or len(c) < 4: continue
        holes, h = [], tree[0][k][2]
        while h >= 0:
            if len(cs[h]) > 3: holes.append(cs[h][:, 0])
            h = tree[0][h][0]
        out.append(Polygon(c[:, 0], holes).buffer(0))
    return unary_union(out)


def main():
    im = cv2.imread(sys.argv[1], cv2.IMREAD_UNCHANGED); a = im[..., 3:]/255
    im = (im[..., :3]*a + 255*(1 - a)).astype(np.uint8)[:, 955:]               # Heidi is the right half
    im = cv2.copyMakeBorder(im, 60, 60, 60, 60, cv2.BORDER_CONSTANT, value=(255, 255, 255))
    b, g, r = (im[..., k].astype(int) for k in range(3))
    white = np.minimum(np.minimum(b, g), r) > 150
    red = cv2.morphologyEx(((r > 135) & (g < 70) & (b < 70)).astype(np.uint8), cv2.MORPH_OPEN, np.ones((7, 7))) > 0

    # her silhouette: seal the small gaps in the outline, flood the outside, then undo the seal's bulges
    ink = (~white).astype(np.uint8); shut = cv2.morphologyEx(ink, cv2.MORPH_CLOSE, disc(41))
    cv2.floodFill(shut, np.zeros((shut.shape[0] + 2, shut.shape[1] + 2), np.uint8), (0, 0), 2)
    body = shut != 2
    n, lab, st, _ = cv2.connectedComponentsWithStats((white & body).astype(np.uint8), connectivity=4)
    keep = np.zeros_like(white); flake = np.zeros_like(white)
    for k in range(1, n):
        c = lab == k; near = (cv2.dilate(c.astype(np.uint8), np.ones((13, 13))) > 0) & ~c
        if st[k][4] > 3000 and red[near].mean() > 0.4: flake |= c; continue    # the snowflake: bare on a printed mug
        if st[k][4] < 200: continue                                            # crumbs
        touches_outside = (cv2.dilate(c.astype(np.uint8), np.ones((3, 3))) > 0)[~body].any()
        if touches_outside and st[k][4] < 1500: continue                       # bulges of the seal outside the line
        keep |= c
    mug = cv2.morphologyEx((red | flake).astype(np.uint8), cv2.MORPH_CLOSE, disc(9)) > 0       # close the seam round the snowflake
    figure = keep | (mug & ~(cv2.dilate(flake.astype(np.uint8), disc(3)) > 0))
    solid = (ink > 0) | figure
    solid = cv2.morphologyEx(solid.astype(np.uint8), cv2.MORPH_CLOSE, disc(9))
    rim = (cv2.dilate(solid, disc(33)) > 0) & ~(cv2.dilate(solid, disc(5)) > 0)   # sticker border round her dark outline
    n, lab, st, _ = cv2.connectedComponentsWithStats(rim.astype(np.uint8))
    rim = lab == (1 + int(np.argmax(st[1:, 4])))                                # the outer one only

    G = {'figure': polygons(figure), 'rim': polygons(rim)}
    x0, y0, x1, y1 = G['rim'].bounds; s = HEIGHT/(y1 - y0); cx, cy = (x0 + x1)/2, (y0 + y1)/2
    out = {}
    for name, geom in G.items():
        geom = geom.simplify(0.6)
        out[name] = [[[[round((x - cx)*s, 5), round((cy - y)*s, 5)] for x, y in ring.coords] for ring in (p.exterior, *p.interiors)]
                     for p in getattr(geom, 'geoms', [geom])]
    json.dump(out, open(os.path.join(HERE, 'heidi.json'), 'w'), separators=(',', ':'))
    print({k: len(v) for k, v in out.items()}, 'aspect', round((x1 - x0)/(y1 - y0), 3))


if __name__ == '__main__': main()

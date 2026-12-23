"""Silkscreen for the Mini and Midi: draws it, writes it into the board as filled gr_poly items, renders previews.

usage (from hardware/):  python3 scripts/silk/silk.py mini|midi [--preview-only]
needs shapely, fonttools, pillow, numpy. The fonts are vendored in fonts/ (SIL OFL).

Idempotent: every item it writes has a uuid starting 4e1d1000-, and a rerun deletes those first. It replaces KiCad's
footprint outlines and every board text on the silk layers, so rerun it after "update footprints from library" or after
moving parts, then rerun DRC. The method and house style come from holy-guacamole's hardware/scripts/silk (MIT).
"""
import json, math, os, re, sys, tempfile
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import split, unary_union
from shapely import affinity
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from board import Board, render, OX, OY
from glyphs import text

TAG = '4e1d1000'
REVS, DATE = {'mini': 'r0.9', 'midi': 'r0.8'}, 'dec 2026'
PAD_CLR, EDGE_CLR, MIN_W, LINE = 0.15, 0.25, 0.13, 0.15
BUNGEE = 'Bungee-Regular.ttf'


# ---------- drawing helpers (y up, mm) ----------
def move(g, x, y): return affinity.translate(g, x, y)
def ink_centre(g):
    x0, y0, x1, y1 = g.bounds; return move(g, -(x0 + x1)/2, -(y0 + y1)/2)
def word(t, x, y, cap, font='xbold', track=0.04, align='c', rot=0, fit=None):
    """text centred vertically on its own ink; align sets which end sits at x; fit is a maximum width"""
    g = ink_centre(text(t, cap, font, track=track)[0]); w = g.bounds[2] - g.bounds[0]
    if fit and w > fit: g = affinity.scale(g, fit/w, fit/w, origin=(0, 0)); w = fit
    if align != 'c': g = move(g, w/2 if align == 'l' else -w/2, 0)
    return move(affinity.rotate(g, rot, origin=(0, 0)), x, y)
def pill(x0, y0, x1, y1, r=0.35): return box(x0 + r, y0 + r, x1 - r, y1 - r).buffer(r)
def bracket(x, y0, y1, t, cap, side, reach):
    """a name reading along the edge, with a bracket that wraps the pads it covers: the arms run past the first and last pad.
    side: +1 when the pads are to the right; reach: how far the arms go from the spine towards the edge"""
    s = x + side*0.85; e = s + side*reach
    line = LineString([(e, y0), (s, y0), (s, y1), (e, y1)]).buffer(0.08, cap_style=2, join_style=2)
    return line.union(word(t, x - side*0.1, (y0 + y1)/2, cap, 'black', rot=-90*side, track=0.08))
def frame(x0, y0, x1, y1, t, cap):
    """a name printed inside a rounded outline"""
    p = pill(x0, y0, x1, y1); return p.difference(p.buffer(-0.2)).union(word(t, (x0 + x1)/2, (y0 + y1)/2, cap, 'black', track=0.06, fit=x1 - x0 - 1.0))
def stripes(x0, y0, x1, y1, pitch=1.3):
    h = y1 - y0; n = int((x1 - x0)/pitch) + 3
    s = [Polygon([(x0 + k*pitch, y0), (x0 + k*pitch + pitch/2, y0), (x0 + k*pitch + pitch/2 + h, y1), (x0 + k*pitch + h, y1)]) for k in range(-2, n)]
    return unary_union(s).intersection(box(x0, y0, x1, y1))
def heidi(h, x, y):
    d = json.load(open(os.path.join(HERE, 'heidi.json')))
    g = unary_union([Polygon(p[0], p[1:]).buffer(0) for k in ('rim', 'figure') for p in d[k]])
    return move(affinity.scale(g, h, h, origin=(0, 0)), x, y)
def clean(g, w=MIN_W):
    """drop anything the fab cannot print"""
    return g.buffer(-w/2, 16).buffer(w/2, 16).intersection(g.buffer(0.001))


# ---------- the back: authored as seen from below, then mirrored ----------
def back_mini(W):
    cx = W/2; G = [heidi(13.2, cx - 0.8, -18.55)]
    G.append(word("HEIDI'S POWER GADGET", cx, -9.8, 1.25, BUNGEE, fit=17.6))
    # seen from below: J3 (GND, SWIO) is on the left, J2 (VOUT, GND) on the right
    px = lambda k: -(13.34 + 2.54*k); h, arm = 1.08, 1.45   # h clears the pads by 0.15 and leaves 0.22 between VOUT and GND
    G.append(bracket(2.9, px(4) - h, px(0) + h, 'GND', 1.0, -1, arm))
    G.append(frame(2.0, px(5) - 0.8, 5.35, px(5) + 0.8, 'SWIO', 0.85))
    G.append(bracket(W - 2.9, px(2) - h, px(0) + h, 'VOUT', 1.0, 1, arm))
    G.append(bracket(W - 2.9, px(5) - h, px(3) + h, 'GND', 1.0, 1, arm))
    G.append(word('MINI', 1.3, -29.45, 2.3, BUNGEE, align='l', fit=8.2))
    for y, t in ((-28.75, 'USB-C in, up to 2A'), (-30.2, '3.3 / 5 / 9 / 12V')): G.append(word(t, W - 1.3, y, 0.9, 'black', align='r', fit=9.0))
    G.append(word('kieran klukas  /  dunkirk.sh', cx, -31.75, 0.95, 'black', fit=17.6))
    G.append(word(f'{REVS["mini"]}  /  {DATE}  /  CERN-OHL-W-2.0', cx, -33.15, 0.9, 'black', fit=17.6))
    return unary_union(G)

def back_midi(W):
    cx = W/2; G = [heidi(15.6, 15.3, -20.6)]
    # the one thing that must not be missed: which end hangs off the breadboard
    x0, x1, y0, y1 = 9.6, W - 9.6, -11.55, -8.85
    msg = word('THIS END HANGS OFF THE BREADBOARD', cx, (y0 + y1)/2, 1.15, BUNGEE, fit=27.6)
    m0, _, m1, _ = msg.bounds
    G += [msg, box(x0, y0, x1, y1).exterior.buffer(0.1)]
    G += [stripes(x0 + .3, y0 + .3, m0 - .6, y1 - .3), affinity.scale(stripes(x0 + .3, y0 + .3, m0 - .6, y1 - .3), -1, 1, origin=(cx, 0))]
    for x in (13.2, W - 13.2): G.append(Polygon([(x - 1.5, -6.9), (x + 1.5, -6.9), (x, -4.7)]))
    lx = 22.0
    G.append(word("HEIDI'S POWER GADGET", lx, -13.75, 1.35, BUNGEE, align='l', fit=22.4))
    G.append(word('MIDI', lx, -16.6, 2.5, BUNGEE, align='l', fit=8.6))
    for y, t in ((-15.85, '5V and 3.3V, 1A each'), (-17.4, 'RAW 9 or 12V, starts off')): G.append(word(t, lx + 9.6, y, 1.0, 'black', align='l', fit=12.8))
    G.append(word('Solder the 2x2 pins on this side.', lx, -19.6, 1.05, 'black', align='l', fit=22.4))
    G.append(word('kieran klukas  /  dunkirk.sh', lx, -21.4, 0.95, 'black', align='l'))
    G.append(word(f'{REVS["midi"]}  /  {DATE}  /  CERN-OHL-W-2.0', lx, -22.95, 0.95, 'black', align='l', fit=22.4))
    for x, t in ((W - 29.6, 'GND'), (W - 26.5, 'RAW'), (W - 23.4, 'GND')): G.append(word(t, x, -25.65, 0.85, 'black'))
    # breadboard pins, mirrored: 3V3 on the left
    for x, t in ((4.02, '3V3'), (W - 4.02, '5V')):
        G.append(frame(x - 2.6, -24.9, x + 2.6, -22.3, t, 1.6))
        G += [word('−', x - 1.27, -15.1, 1.3, 'black'), word('+', x + 1.27, -15.1, 1.3, 'black')]
    return unary_union(G)


# ---------- the front ----------
FRONT = {
    'mini': dict(
        outline=('U1', 'U8', 'L1', 'SW1', 'J1'),
        pin1=('U1', 'U2', 'U3', 'U4', 'U5', 'U6', 'U7', 'U8'), cathode=('D2', 'D3', 'D4', 'D5', 'D13'),
        labels=[('3V3', 2.0, -31.45, .85), ('5V', 4.55, -31.45, .85), ('9V', 7.1, -31.45, .85), ('12V', 9.65, -31.45, .85), ('ERR', 12.2, -31.45, .85),
                ('VOUT', 1.95, -11.65, .85), ('GND', 1.6, -27.75, .85), ('GND', 18.7, -11.65, .85), ('SWIO', 18.4, -27.75, .85)]),
    'midi': dict(
        outline=('U1', 'U2', 'L1', 'L2', 'SW3', 'SW4', 'J1', 'D7', 'D10', 'D13'),
        pin1=('U1', 'U2', 'U3', 'U4', 'U5', 'U6', 'U7', 'U8', 'U9'), cathode=('D2', 'D3', 'D7', 'D10', 'D13'),
        labels=[('9V', 10.2, -19.9, .95), ('12V', 14.2, -19.9, .95), ('WEAK', 18.2, -19.9, .95), ('RAW', 37.0, -19.9, .95), ('ERR', 40.6, -19.9, .95),
                ('ON', 2.75, -27.75, .95), ('ERR', 6.0, -27.75, .95), ('ERR', 47.0, -27.75, .95), ('ON', 50.25, -27.75, .95),
                ('VOLTS', 19.9, -28.9, .95), ('RAW', 33.0, -28.9, .95), ('GND', 23.4, -25.35, .8, 1), ('RAW', 26.5, -25.35, .8, 1), ('GND', 29.6, -25.35, .8, 1),
                ('+', 2.75, -15.1, 1.2), ('−', 5.29, -15.1, 1.2), ('+', 47.71, -15.1, 1.2), ('−', 50.25, -15.1, 1.2)],
        frames=[('5V', 4.02, -22.75, 3.7, 1.9), ('3V3', 48.98, -22.75, 5.0, 1.9)]),
}

def body(fp):
    """fab outline and pads together, as a rectangle just clear of both"""
    own = [g for v in fp['pads'].values() for g in v]
    return unary_union([g for g in (fp['fab'], *own) if g and not g.is_empty]).minimum_rotated_rectangle.buffer(0.25, join_style=2)

def front(bd, cfg):
    pads = bd.pads['F'].buffer(PAD_CLR); inside = bd.outline.buffer(-EDGE_CLR)
    parts = {r: (f['fab'] if f['fab'] and not f['fab'].is_empty else Polygon()) for r, f in bd.fp.items() if f['side'] == 'F' and r[0] not in 'J'}
    vias = unary_union([Point(c).buffer(d/2) for c, d, _ in bd.vias]); placed = []
    def hits(g):
        r = [k for k, b in parts.items() if not b.is_empty and g.intersects(b)]
        if not inside.contains(g): r.append('edge')
        if g.intersects(pads): r.append('pad')
        if any(g.distance(p) < 0.15 for p in placed): r.append('silk')
        return r
    def place(make, x, y, name, row=False):
        """nearest free spot to the wanted one, off the vias if a small step allows it (row: keep the line, vias or not)"""
        steps = sorted(((i*.1, j*.1) for i in range(-9, 10) for j in range(-6, 7)), key=lambda q: math.hypot(*q))
        for off_vias in (False,) if row else (True, False):
            for dx, dy in steps:
                if off_vias and math.hypot(dx, dy) > 0.45: break
                g = make(x + dx, y + dy)
                if not hits(g) and not (off_vias and g.intersects(vias)): placed.append(g); return
        print(f'  no room for {name}:', hits(make(x, y)))
    for t, x, y, w, h in cfg.get('frames', ()): place(lambda a, b: frame(a - w/2, b - h/2, a + w/2, b + h/2, t, h - 0.85), x, y, t)
    for t, x, y, cap, *row in cfg['labels']: place(lambda a, b: word(t, a, b, cap, 'black' if len(t) == 1 else 'xbold'), x, y, t, bool(row))
    marks = []
    busy = lambda r: unary_union([pads] + [p for k, p in parts.items() if k != r] + [p.buffer(0.15) for p in placed] + [m.buffer(0.15) for m in marks])
    for r in cfg['pin1']:                                   # just outside the part, so it still shows once the part is on
        fp = bd.fp[r]; env = body(fp); no = busy(r).union(env.buffer(-0.02)); p1 = unary_union(fp['pads'].get('1') or fp['pads']['A1']).centroid
        cs = list(env.exterior.coords)[:-1]; i = min(range(len(cs)), key=lambda k: Point(cs[k]).distance(p1)); c = cs[i]; m = env.centroid
        out = [(c[0] - q[0], c[1] - q[1]) for q in (cs[i - 1], cs[(i + 1) % len(cs)])]
        out = [(u[0]/math.hypot(*u), u[1]/math.hypot(*u)) for u in out]; cand = []
        for L in (0.8, 0.65, 0.5):                          # an arrowhead at the corner, or beside pin 1 on either side of it
            for px_, py_ in ((c[0] + (out[0][0] + out[1][0])*d, c[1] + (out[0][1] + out[1][1])*d) for d in (0.05, 0.12)):
                a = math.atan2(c[1] - m.y, c[0] - m.x); a = math.radians(45 + 90*math.floor(math.degrees(a)/90))
                cand.append(Polygon([(px_, py_), (px_ + 2**.5*L*math.cos(a), py_), (px_, py_ + 2**.5*L*math.sin(a))]))
            for u in out:
                n = max(0.0, (c[0] - p1.x)*u[0] + (c[1] - p1.y)*u[1]) + 0.08; s = (-u[1], u[0])
                for shift in (0, .15, -.15, .3, -.3, .45, -.45):
                    x, y = p1.x + u[0]*n + s[0]*shift, p1.y + u[1]*n + s[1]*shift
                    cand.append(Polygon([(x, y), (x + u[0]*L*.8 + s[0]*L*.5, y + u[1]*L*.8 + s[1]*L*.5), (x + u[0]*L*.8 - s[0]*L*.5, y + u[1]*L*.8 - s[1]*L*.5)]))
        cand += [Point(p1.x + d*math.cos(k*math.pi/12), p1.y + d*math.sin(k*math.pi/12)).buffer(0.17) for d in (.5, .6, .7, .8, .9, 1.0, 1.15, 1.3) for k in range(24)]
        good = next((g for g in cand if inside.contains(g) and not g.intersects(no)), None)
        if good is None:                                    # last resort: under the part, seen only before it is fitted
            good = next((g for g in cand if not g.intersects(busy(r))), None)
        if good is None: print('  pin 1 of', r, 'has no room for a mark')
        else: marks.append(good)
    for r in cfg['cathode']:                                # a bar across the cathode (pad 1) end
        env = body(bd.fp[r]); p1 = unary_union(bd.fp[r]['pads']['1']).centroid; cs = list(env.exterior.coords)
        side = min((LineString(cs[k:k + 2]) for k in range(4)), key=lambda l: l.centroid.distance(p1))
        bar = side.buffer(0.125, cap_style=2).difference(pads).difference(unary_union([p for k, p in parts.items() if k != r])).difference(unary_union([p.buffer(.15) for p in placed]))
        if bar.area < 0.12: print('  cathode of', r, 'has no room for a bar')
        marks.append(bar)
    keep = unary_union([p.buffer(0.15) for p in placed] + [m.buffer(0.1) for m in marks])
    for r in cfg['outline']:
        ring = body(bd.fp[r]).exterior; full = ring.length
        ring = ring.intersection(inside).difference(pads.buffer(LINE/2)).difference(keep.buffer(LINE/2)).difference(unary_union([p.buffer(LINE) for k, p in parts.items() if k != r]))
        runs = [l for l in getattr(ring, 'geoms', [ring]) if l.length > 1.2]
        marks += [l.buffer(LINE/2, cap_style=2) for l in runs]
    return unary_union(placed + marks)


# ---------- writing it into the board ----------
def items(txt, level=2, lo=0, hi=None):
    """(start, end) of each s-expression at a nesting level (2 = items inside (kicad_pcb ...))"""
    depth, start, i, n, quoted = 0, None, lo, len(txt) if hi is None else hi, False
    while i < n:
        c = txt[i]
        if quoted:
            if c == '\\': i += 1
            elif c == '"': quoted = False
        elif c == '"': quoted = True
        elif c == '(':
            depth += 1
            if depth == level: start = i
        elif c == ')':
            if depth == level: yield start, i + 1
            depth -= 1
        i += 1

def strip(txt):
    """remove our own polygons, every board text on silk, and the footprints' silk graphics"""
    cut, silk = [], ('(layer "F.SilkS")', '(layer "B.SilkS")')
    for a, b in items(txt):
        it = txt[a:b]
        if it.startswith('(gr_') and (f'(uuid "{TAG}-' in it or it.startswith('(gr_text') and any(s in it for s in silk)): cut.append((a, b))
        elif it.startswith('(footprint'):
            for c, d in items(txt, 1, a + 1, b - 1):
                if txt.startswith('(fp_', c) and any(s in txt[c:d] for s in silk): cut.append((c, d))
    for a, b in sorted(cut, reverse=True): txt = txt[:txt.rfind('\n', 0, a)] + txt[b:]
    return txt

def simple(g):
    """KiCad's gr_poly has no holes: split through each hole until every piece is simple"""
    out, todo = [], list(getattr(g, 'geoms', [g]))
    while todo:
        p = todo.pop()
        if p.geom_type != 'Polygon' or p.area < 1e-3: continue
        if not p.interiors: out.append(p); continue
        x = p.interiors[0].centroid.x + 1e-4; todo += split(p, LineString([(x, p.bounds[1] - 1), (x, p.bounds[3] + 1)])).geoms
    return out

def main():
    name = sys.argv[1]; pcb = f'{name}/{name}.kicad_pcb'; txt = strip(open(pcb).read())
    with tempfile.NamedTemporaryFile('w', suffix='.kicad_pcb', delete=False) as f: f.write(txt)
    bd = Board(f.name); os.unlink(f.name)
    W = bd.outline.bounds[2]
    back = affinity.scale({'mini': back_mini, 'midi': back_midi}[name](W), -1, 1, origin=(W/2, 0))
    G = {}
    for side, g in (('F', front(bd, FRONT[name])), ('B', back)):
        cut = g.difference(bd.pads[side].buffer(PAD_CLR)).difference(unary_union([Point(h[0], h[1]).buffer(h[2]/2 + PAD_CLR) for h in bd.holes])).intersection(bd.outline.buffer(-EDGE_CLR))
        if side == 'B' and g.area - cut.area > 0.02: print(f'  back: {g.area - cut.area:.2f} mm2 of art clipped by pads or the edge')
        G[side] = clean(cut).simplify(0.004)
    out = os.path.join('..', 'docs', 'silk'); os.makedirs(out, exist_ok=True)
    for side, end in (('F', 'top'), ('B', 'bottom')): render(bd, side, art=G[side], ppm=40).save(f'{out}/{name}_{end}.png')
    if '--preview-only' in sys.argv: return
    k, new = 0, []
    for side in 'FB':
        for p in simple(G[side]):
            xy = ' '.join(f'(xy {OX + x:.4f} {OY - y:.4f})' for x, y in list(p.exterior.coords)[:-1])
            new.append(f'\t(gr_poly\n\t\t(pts {xy})\n\t\t(stroke\n\t\t\t(width 0)\n\t\t\t(type solid)\n\t\t)\n\t\t(fill yes)\n\t\t(layer "{side}.SilkS")\n\t\t(uuid "{TAG}-0000-4000-8000-{k:012x}")\n\t)\n'); k += 1
    i = txt.rindex('\t(embedded_fonts') if '\t(embedded_fonts' in txt[-300:] else txt.rindex(')')
    open(pcb, 'w').write(txt[:i] + ''.join(new) + txt[i:])
    print(f'{name}: wrote {k} silk polygons')


if __name__ == '__main__': main()

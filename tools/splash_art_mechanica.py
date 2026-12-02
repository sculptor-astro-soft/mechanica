#!/usr/bin/env python3
"""
Medallions for Mechanica, in the style of uranographia/tools/splash_art.py (same rim, gold on night blue).

    mechanica-lagrange   the restricted three-body problem in the rotating frame: zero-velocity curves,
                         the five Lagrange points, and a tadpole orbit librating about L4
    mechanica-ocho       the figure-eight choreography of three equal masses (Chenciner & Montgomery 2000)
    mechanica-clones     a planet's circle and a comet orbit that opens into a fan of clones after an encounter

Usage: tools/splash_art_mechanica.py URANOGRAPHIA_TOOLS_DIR OUT_DIR   (uses the rim and helpers of uranographia/tools/splash_art.py)
art/splash/mechanica.svg is mechanica-lagrange; rsvg-convert -w 168 / -w 336 makes the PNGs, tools/png2c.py the header.
"""
import importlib.util, math, os, random, sys

spec = importlib.util.spec_from_file_location('sa', os.path.join(sys.argv[1], 'splash_art.py'))
sa = importlib.util.module_from_spec(spec)
argv = sys.argv; sys.argv = [argv[0]]
spec.loader.exec_module(sa)
sys.argv = argv
sa.OUT = argv[2]
C, RI, GOLD, GOLD2, CREAM, NIGHT, D = sa.C, sa.RI, sa.GOLD, sa.GOLD2, sa.CREAM, sa.NIGHT, sa.D
polyline, save = sa.polyline, sa.save


def sun(out, x, y, r=5.0):
    for k in range(12):
        a = k * 30 * D
        out.append(f'<line x1="{x + (r + 1.5) * math.cos(a):.1f}" y1="{y + (r + 1.5) * math.sin(a):.1f}" '
                   f'x2="{x + (r + 5) * math.cos(a):.1f}" y2="{y + (r + 5) * math.sin(a):.1f}" stroke="{GOLD}" stroke-width="0.9"/>')
    out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{GOLD}"/>')


def planet(out, x, y, r=3.4):
    out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r + 1.2}" fill="{NIGHT}"/>')
    out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{CREAM}"/>')


def label(out, x, y, txt, sub, size=10.5):
    out.append(f'<text x="{x:.1f}" y="{y:.1f}" fill="{GOLD}" font-family="serif" font-style="italic" font-size="{size}" '
               f'text-anchor="middle">{txt}<tspan font-size="{size * 0.68:.1f}" dy="2.5">{sub}</tspan></text>')


# ---------------------------------------------------------------- restricted three-body problem

def r3_jacobi(x, y, mu):
    r1 = math.hypot(x + mu, y); r2 = math.hypot(x - 1 + mu, y)
    return x * x + y * y + 2 * (1 - mu) / r1 + 2 * mu / r2


def r3_acc(s, mu):
    x, y, vx, vy = s
    r1 = math.hypot(x + mu, y) ** 3; r2 = math.hypot(x - 1 + mu, y) ** 3
    ax = 2 * vy + x - (1 - mu) * (x + mu) / r1 - mu * (x - 1 + mu) / r2
    ay = -2 * vx + y - (1 - mu) * y / r1 - mu * y / r2
    return (vx, vy, ax, ay)


def rk4(f, s, h, mu):
    k1 = f(s, mu)
    k2 = f([s[i] + h / 2 * k1[i] for i in range(4)], mu)
    k3 = f([s[i] + h / 2 * k2[i] for i in range(4)], mu)
    k4 = f([s[i] + h * k3[i] for i in range(4)], mu)
    return [s[i] + h / 6 * (k1[i] + 2 * k2[i] + 2 * k3[i] + k4[i]) for i in range(4)]


def collinear(mu, lo, hi):
    def g(x):
        r1 = x + mu; r2 = x - 1 + mu
        return x - (1 - mu) * r1 / abs(r1) ** 3 - mu * r2 / abs(r2) ** 3
    for _ in range(200):
        m = (lo + hi) / 2
        if g(lo) * g(m) <= 0: hi = m
        else: lo = m
    return (lo + hi) / 2


def contours(f, x0, x1, y0, y1, n, level):
    """Marching squares: segments of f = level on an n×n grid, joined into polylines."""
    xs = [x0 + (x1 - x0) * i / n for i in range(n + 1)]
    ys = [y0 + (y1 - y0) * j / n for j in range(n + 1)]
    v = [[f(x, y) - level for x in xs] for y in ys]
    segs = []

    def lerp(pa, pb, va, vb):
        t = va / (va - vb)
        return (pa[0] + t * (pb[0] - pa[0]), pa[1] + t * (pb[1] - pa[1]))
    for j in range(n):
        for i in range(n):
            P = [(xs[i], ys[j]), (xs[i + 1], ys[j]), (xs[i + 1], ys[j + 1]), (xs[i], ys[j + 1])]
            V = [v[j][i], v[j][i + 1], v[j + 1][i + 1], v[j + 1][i]]
            pts = []
            for k in range(4):
                a, b = k, (k + 1) % 4
                if (V[a] > 0) != (V[b] > 0):
                    pts.append(lerp(P[a], P[b], V[a], V[b]))
            if len(pts) == 2: segs.append((pts[0], pts[1]))
            elif len(pts) == 4: segs += [(pts[0], pts[1]), (pts[2], pts[3])]
    # join segments that share end points
    key = lambda p: (round(p[0], 9), round(p[1], 9))
    ends = {}
    for idx, (a, b) in enumerate(segs):
        ends.setdefault(key(a), []).append(idx); ends.setdefault(key(b), []).append(idx)
    used = [False] * len(segs); lines = []
    for s0 in range(len(segs)):
        if used[s0]: continue
        used[s0] = True
        line = [segs[s0][0], segs[s0][1]]
        for direction in (1, 0):
            while True:
                tip = line[-1] if direction else line[0]
                nxt = None
                for idx in ends.get(key(tip), []):
                    if not used[idx]: nxt = idx; break
                if nxt is None: break
                used[nxt] = True
                a, b = segs[nxt]
                other = b if key(a) == key(tip) else a
                if direction: line.append(other)
                else: line.insert(0, other)
        lines.append(line)
    return lines


def lagrange():
    mu = 0.012
    sc, ox, oy = 100, C - 4, C
    P = lambda x, y: (ox + sc * x, oy - sc * y)
    out = []
    xL1 = collinear(mu, -mu + 0.3, 1 - mu - 1e-6)
    xL2 = collinear(mu, 1 - mu + 1e-6, 2.0)
    xL3 = collinear(mu, -2.0, -mu - 1e-6)
    CL = [r3_jacobi(x, 0, mu) for x in (xL1, xL2, xL3)] + [r3_jacobi(0.5 - mu, math.sqrt(3) / 2, mu)]
    # the planet's circle, faint
    out.append(f'<circle cx="{P(-mu, 0)[0]:.1f}" cy="{oy}" r="{sc:.1f}" fill="none" stroke="{GOLD2}" stroke-width="0.6" stroke-dasharray="2 3"/>')
    # zero-velocity curves: the critical ones heavier, a few in between lighter
    levels = [(CL[0], 1.15, 0.95), (CL[1], 1.0, 0.85), (CL[2], 0.9, 0.75),
              ((CL[2] + CL[3]) / 2, 0.6, 0.55), (CL[0] + 0.12, 0.6, 0.5)]
    for lev, w, op in levels:
        for ln in contours(lambda x, y: r3_jacobi(x, y, mu), -1.4, 1.4, -1.4, 1.4, 320, lev):
            pts = [P(x, y) for x, y in ln]
            pts = [p for p in pts if math.hypot(p[0] - C, p[1] - C) < RI + 2]
            if len(pts) > 2: out.append(polyline(pts, GOLD, w, opacity=op))
    # a tadpole about L4, integrated in the rotating frame
    a0 = (60 + 14) * D
    s = [math.cos(a0) - mu, math.sin(a0), 0.0, 0.0]
    tr = []
    for k in range(int(90 / 0.005)):
        s = rk4(r3_acc, s, 0.005, mu)
        if k % 6 == 0: tr.append(P(s[0], s[1]))
    out.append(polyline(tr, CREAM, 0.7, opacity=0.85))
    # the axis, and the bodies
    out.append(f'<line x1="{C - RI}" y1="{oy}" x2="{C + RI}" y2="{oy}" stroke="{GOLD2}" stroke-width="0.5" stroke-opacity="0.6"/>')
    sx, sy = P(-mu, 0); sun(out, sx, sy, 6)
    px, py = P(1 - mu, 0); planet(out, px, py)
    # the five points
    pts = {'1': (xL1, 0), '2': (xL2, 0), '3': (xL3, 0), '4': (0.5 - mu, math.sqrt(3) / 2), '5': (0.5 - mu, -math.sqrt(3) / 2)}
    offs = {'1': (-8, -7), '2': (9, -7), '3': (-9, -7), '4': (-15, -6), '5': (0, 19)}
    for k, (x, y) in pts.items():
        X, Y = P(x, y)
        out.append(sa.star_shape(X, Y, 4.2, 1.4, CREAM))
        label(out, X + offs[k][0], Y + offs[k][1], 'L', k)
    # the equilateral triangles to L4 and L5, dotted
    for k in ('4', '5'):
        X, Y = P(*pts[k])
        out.append(f'<polyline points="{sx:.1f},{sy:.1f} {X:.1f},{Y:.1f} {px:.1f},{py:.1f}" fill="none" stroke="{GOLD}" '
                   f'stroke-width="0.6" stroke-dasharray="1.2 2.2" stroke-opacity="0.8"/>')
    save('mechanica-lagrange', '\n'.join(out))


# ---------------------------------------------------------------- figure eight

def ocho():
    x = [[0.97000436, -0.24308753], [-0.97000436, 0.24308753], [0.0, 0.0]]
    v3 = [-0.93240737, -0.86473146]
    v = [[-v3[0] / 2, -v3[1] / 2], [-v3[0] / 2, -v3[1] / 2], v3[:]]

    def acc(x):
        a = [[0.0, 0.0] for _ in range(3)]
        for i in range(3):
            for j in range(3):
                if i == j: continue
                dx, dy = x[j][0] - x[i][0], x[j][1] - x[i][1]
                r3 = (dx * dx + dy * dy) ** 1.5
                a[i][0] += dx / r3; a[i][1] += dy / r3
        return a
    T = 6.32591398; n = 6000; h = T / n
    path = []
    a = acc(x)
    for k in range(n + 1):
        path.append([tuple(p) for p in x])
        for i in range(3):   # leapfrog (kick-drift-kick)
            v[i][0] += h / 2 * a[i][0]; v[i][1] += h / 2 * a[i][1]
            x[i][0] += h * v[i][0]; x[i][1] += h * v[i][1]
        a = acc(x)
        for i in range(3):
            v[i][0] += h / 2 * a[i][0]; v[i][1] += h / 2 * a[i][1]
    sc = 112
    P = lambda p: (C + sc * p[0], C - sc * p[1] + 4)
    out = []
    # a faint grid, as on a plotting sheet
    for k in range(-6, 7):
        out.append(f'<line x1="{C + k * 22}" y1="{C - RI}" x2="{C + k * 22}" y2="{C + RI}" stroke="{GOLD2}" stroke-width="0.35" stroke-opacity="0.45"/>')
        out.append(f'<line x1="{C - RI}" y1="{C + k * 22 + 4}" x2="{C + RI}" y2="{C + k * 22 + 4}" stroke="{GOLD2}" stroke-width="0.35" stroke-opacity="0.45"/>')
    out.append(polyline([P(s[0]) for s in path], GOLD, 1.3, opacity=0.95))
    # the three bodies at one instant, each with a short wake and its velocity
    k0 = 700
    for i in range(3):
        wake = [P(path[k][i]) for k in range(k0 - 650, k0 + 1, 10)]
        for j in range(len(wake) - 1):
            out.append(polyline([wake[j], wake[j + 1]], CREAM, 0.6 + 3.0 * j / len(wake), opacity=0.15 + 0.75 * j / len(wake)))
    for i in range(3):
        X, Y = P(path[k0][i])
        X2, Y2 = P(path[k0 + 120][i])
        dx, dy = X2 - X, Y2 - Y; L = math.hypot(dx, dy); dx /= L; dy /= L
        tip = (X + dx * 26, Y + dy * 26)
        out.append(f'<line x1="{X:.1f}" y1="{Y:.1f}" x2="{tip[0]:.1f}" y2="{tip[1]:.1f}" stroke="{GOLD}" stroke-width="0.9"/>')
        tri = [tip, (tip[0] - 6 * dx + 2.6 * dy, tip[1] - 6 * dy - 2.6 * dx), (tip[0] - 6 * dx - 2.6 * dy, tip[1] - 6 * dy + 2.6 * dx)]
        out.append(f'<polygon points="{" ".join(f"{a:.1f},{b:.1f}" for a, b in tri)}" fill="{GOLD}"/>')
        out.append(f'<circle cx="{X:.1f}" cy="{Y:.1f}" r="6" fill="{NIGHT}"/><circle cx="{X:.1f}" cy="{Y:.1f}" r="4.6" fill="{CREAM}"/>')
    # the centre of mass
    out.append(f'<circle cx="{C}" cy="{C + 4}" r="2.2" fill="none" stroke="{GOLD}" stroke-width="0.9"/>')
    out.append(f'<line x1="{C - 4}" y1="{C + 4}" x2="{C + 4}" y2="{C + 4}" stroke="{GOLD}" stroke-width="0.9"/>')
    out.append(f'<line x1="{C}" y1="{C}" x2="{C}" y2="{C + 8}" stroke="{GOLD}" stroke-width="0.9"/>')
    save('mechanica-ocho', '\n'.join(out))


# ---------------------------------------------------------------- comet and its clones

def clones():
    rnd = random.Random(5)
    out = []
    sx, sy = C - 30, C + 8
    sun(out, sx, sy, 5)
    for r, op in ((34, 0.7), (58, 0.9)):
        out.append(f'<circle cx="{sx}" cy="{sy}" r="{r}" fill="none" stroke="{GOLD2}" stroke-width="0.7" stroke-opacity="{op}"/>')
    rp = 96   # the planet's orbit
    out.append(f'<circle cx="{sx}" cy="{sy}" r="{rp}" fill="none" stroke="{GOLD}" stroke-width="1.1"/>')
    # the comet: one ellipse up to the encounter, then the clones diverge
    a0, e0, w0 = 118, 0.80, 200 * D
    th_enc = None

    def conic(a, e, w, th):
        p = a * (1 - e * e); r = p / (1 + e * math.cos(th))
        return sx + r * math.cos(th + w), sy - r * math.sin(th + w), r
    # find where the nominal orbit crosses the planet's circle (outbound)
    for k in range(1, 1800):
        th = k * 0.1 * D
        if conic(a0, e0, w0, th)[2] > rp: th_enc = th; break
    # before: the incoming arc, thick (nominal)
    pre = [conic(a0, e0, w0, -2.2 + (th_enc + 2.2) * i / 160)[:2] for i in range(161)]
    out.append(polyline(pre, CREAM, 1.5))
    ex, ey = pre[-1]
    # the clones: perturbed after the encounter
    for c in range(22):
        da, de, dw = rnd.gauss(0, 22), rnd.gauss(0, 0.05), rnd.gauss(0, 7) * D
        a, e = max(70, a0 + da), min(0.97, max(0.4, e0 + de))
        th1 = th_enc
        pts = [(ex, ey)]
        # match the start point loosely, then follow the new conic outward
        for i in range(1, 90):
            th = th1 + i * 0.012
            x, y, r = conic(a, e, w0 + dw, th)
            if r > 160: break
            t = min(1, i / 12)
            pts.append((ex * (1 - t) + x * t, ey * (1 - t) + y * t))
        out.append(polyline(pts, GOLD, 0.55, opacity=0.75))
    post = [conic(a0, e0, w0, th_enc + i * 0.012)[:2] for i in range(0, 90) if conic(a0, e0, w0, th_enc + i * 0.012)[2] < 160]
    out.append(polyline(post, CREAM, 1.5))
    # the planet at the encounter, with its Hill sphere dashed
    ang = math.atan2(-(ey - sy), ex - sx) - 5 * D
    px, py = sx + rp * math.cos(ang), sy - rp * math.sin(ang)
    out.append(f'<circle cx="{px:.1f}" cy="{py:.1f}" r="13" fill="none" stroke="{GOLD}" stroke-width="0.8" stroke-dasharray="2 2"/>')
    planet(out, px, py, 4)
    save('mechanica-clones', '\n'.join(out))


if __name__ == '__main__':
    lagrange(); ocho(); clones()
    print('medallions in', sa.OUT)

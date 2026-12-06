#!/usr/bin/env python3
"""Generates examples/apps/hsk1_tutor/docs/mockups/path_map.html (StepByStep learning path mockup). Pure HTML + CSS + inline SVG."""
import math, random, sys

ZH = "'PingFang SC','Hiragino Sans GB','Noto Sans SC','Microsoft YaHei',sans-serif"

# ---------- tiny SVG helpers (class = fill colour variable; 'n' = no outline) ----------
def f(v):
    return ("%.1f" % v).rstrip("0").rstrip(".")
def circ(x, y, r, c): return f'<circle cx="{f(x)}" cy="{f(y)}" r="{f(r)}" class="{c}"/>'
def ell(x, y, rx, ry, c, rot=None):
    t = f' transform="rotate({f(rot)} {f(x)} {f(y)})"' if rot else ""
    return f'<ellipse cx="{f(x)}" cy="{f(y)}" rx="{f(rx)}" ry="{f(ry)}" class="{c}"{t}/>'
def rect(x, y, w, h, rx, c): return f'<rect x="{f(x)}" y="{f(y)}" width="{f(w)}" height="{f(h)}" rx="{f(rx)}" class="{c}"/>'
def path(d, c): return f'<path d="{d}" class="{c}"/>'
def text(x, y, s, c, anchor="middle"):
    return f'<text x="{f(x)}" y="{f(y)}" text-anchor="{anchor}" class="{c}">{s}</text>'
def zh(x, y, s, c): return f'<text x="{f(x)}" y="{f(y)}" text-anchor="middle" lang="zh-Hans" class="zh {c}">{s}</text>'

# ---------- the road: lines and arcs, sampled so stops and dots can be placed by distance ----------
class Road:
    def __init__(self, x, y):
        self.d = f"M{f(x)},{f(y)}"; self.pts = [(x, y)]; self.x = x; self.y = y
    def line(self, x, y):
        n = max(1, int(math.hypot(x - self.x, y - self.y) / 2))
        for i in range(1, n + 1):
            self.pts.append((self.x + (x - self.x) * i / n, self.y + (y - self.y) * i / n))
        self.d += f"L{f(x)},{f(y)}"; self.x, self.y = x, y
    def arc(self, cx, cy, r, a0, a1):
        n = max(2, int(abs(a1 - a0) / 2))
        for i in range(1, n + 1):
            a = math.radians(a0 + (a1 - a0) * i / n)
            self.pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
        self.x, self.y = self.pts[-1]
        self.d += f"A{r},{r} 0 0 {1 if a1 > a0 else 0} {f(self.x)},{f(self.y)}"
    def finish(self):
        self.cum = [0.0]
        for a, b in zip(self.pts, self.pts[1:]):
            self.cum.append(self.cum[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    def at(self, s):
        for i, c in enumerate(self.cum):
            if c >= s: return self.pts[i]
        return self.pts[-1]
    def near(self, x, y):
        i = min(range(len(self.pts)), key=lambda k: (self.pts[k][0] - x) ** 2 + (self.pts[k][1] - y) ** 2)
        return self.cum[i]

def bez(p0, p1, p2, p3, t):
    u = 1 - t
    return (u**3*p0[0] + 3*u*u*t*p1[0] + 3*u*t*t*p2[0] + t**3*p3[0], u**3*p0[1] + 3*u*u*t*p1[1] + 3*u*t*t*p2[1] + t**3*p3[1])

# ---------- scenery (fixed region art) ----------
def cloud(x, y, s=1.0, c="cloud"):
    return f'<g transform="translate({f(x)} {f(y)}) scale({s})">' + path("M-34,8a12,12 0 0 1 6,-22a17,17 0 0 1 31,-7a14,14 0 0 1 25,9a11,11 0 0 1 4,20z", c) + '</g>'
def sun(x, y):
    o = ""
    for k in range(8):
        a = math.radians(k * 45)
        o += f'<line x1="{f(x+29*math.cos(a))}" y1="{f(y+29*math.sin(a))}" x2="{f(x+38*math.cos(a))}" y2="{f(y+38*math.sin(a))}" class="ray"/>'
    return f'<g class="sunonly">{o}{circ(x, y, 21, "sun")}</g><g class="moononly">{circ(x, y, 21, "sun")}{circ(x-7, y-5, 4, "moonspot n")}{circ(x+6, y+7, 5.5, "moonspot n")}</g>'
def terrace(x, y, w, n=3):
    o = ""
    for i in range(n):
        rw = w / 2 * (1 - i * 0.24); yy = y - i * 15; top = "paddy" if i % 2 == 0 else "grass2"
        o += ell(x, yy + 8, rw, 15 - i, "grass3") + ell(x, yy, rw, 15 - i, top)
        for k in (-0.5, 0, 0.5):
            if rw > 26: o += path(f"M{f(x+k*rw-5)},{f(yy+1)}h10", "shine")
    return o
def bamboo(x, y, h=64):
    o = ""
    for dx, hh, lean in ((-11, h * 0.8, -3), (0, h, 1), (11, h * 0.68, 4)):
        o += f'<g transform="rotate({lean} {f(x+dx)} {f(y)})">' + rect(x + dx - 4, y - hh, 8, hh, 4, "bamboo")
        for k in range(1, int(hh // 17) + 1):
            o += path(f"M{f(x+dx-4)},{f(y-k*17)}h8", "thin")
        o += ell(x + dx + 9, y - hh + 5, 10, 4.5, "bamboo2", -28) + ell(x + dx - 9, y - hh + 13, 9, 4, "bamboo2", 24) + '</g>'
    return o
def tree(x, y, s=1.0):
    return f'<g transform="translate({f(x)} {f(y)}) scale({s})">' + rect(-4, -14, 8, 16, 3, "wood") + circ(0, -28, 18, "grass3") + path("M-9,-34a11,11 0 0 1 9,-6", "shine") + '</g>'
def bush(x, y):
    return path(f"M{f(x-16)},{f(y)}a9,9 0 0 1 6,-12a10,10 0 0 1 18,-2a8,8 0 0 1 8,14z", "grass3")
def rock(x, y):
    return path(f"M{f(x-12)},{f(y)}q-3,-12 8,-14q14,-3 16,8q2,6 -4,6z", "stone")
def river(d, w=24):
    return (f'<path d="{d}" class="rv-o" stroke-width="{w+7}"/><path d="{d}" class="rv" stroke-width="{w}"/>'
            f'<path d="{d}" class="rv-s" stroke-width="3"/>')
def bridge(x, y):
    o = rect(x - 27, y - 21, 54, 42, 9, "stone")
    for dx in (-14, 0, 14): o += path(f"M{f(x+dx)},{f(y-13)}v26", "thin")
    o += rect(x - 31, y - 25, 62, 9, 4.5, "stone2") + rect(x - 31, y + 16, 62, 9, 4.5, "stone2")
    return o
def roof(x, y, w, c="roof"):
    h = w / 2
    return path(f"M{f(x-h-9)},{f(y)}q11,-3 {f(15)},-17h{f(w-12)}q4,14 15,17q{f(-h-9)},9 {f(-w-18)},0z", c)
def house(x, y, w=50, h=30, rc="roof", door=True):
    o = rect(x - w / 2, y - h, w, h, 3, "wall")
    if door: o += rect(x - 7, y - 19, 14, 19, 3, "wood2")
    o += rect(x + w / 2 - 17, y - h + 7, 10, 10, 2, "glass") if w > 44 else ""
    return o + roof(x, y - h + 2, w, rc)
def teahouse(x, y):
    o = house(x, y, 52, 30, "roof2") + circ(x - 27, y - 44, 11, "gold") + zh(x - 27, y - 39.5, "茶", "t12b")
    o += path(f"M{f(x+14)},{f(y-52)}q-5,-6 0,-11q5,-5 0,-11", "steam")
    return o
def badge(x, y, s):
    w = len(s) * 6.6 + 22
    return rect(x - w / 2, y - 12, w, 24, 12, "duebg") + text(x, y + 4.5, s, "t12b duefg")
def lantern(x, y, s=1.0):
    return (f'<g transform="translate({f(x)} {f(y)}) scale({s})">' + circ(0, 12, 19, "glow n") + path("M0,0v4", "thin")
            + ell(0, 13, 8.5, 10, "lantern") + rect(-5, 2, 10, 4, 1.5, "gold") + rect(-5, 20, 10, 4, 1.5, "gold") + path("M0,24v7", "tassel") + '</g>')
def lantern_string(x1, y1, x2, y2, n, sag=16):
    mx, my = (x1 + x2) / 2, (y1 + y2) / 2 + sag * 2
    o = path(f"M{f(x1)},{f(y1)}Q{f(mx)},{f(my)} {f(x2)},{f(y2)}", "string") + rect(x1 - 3, y1 - 4, 6, 44, 3, "wood") + rect(x2 - 3, y2 - 4, 6, 44, 3, "wood")
    for i in range(1, n + 1):
        t = i / (n + 1); u = 1 - t
        o += lantern(u*u*x1 + 2*u*t*mx + t*t*x2, u*u*y1 + 2*u*t*my + t*t*y2, 0.8)
    return o
def stall(x, y, c="awn1"):
    o = rect(x - 24, y - 34, 5, 34, 2, "wood") + rect(x + 19, y - 34, 5, 34, 2, "wood") + rect(x - 27, y - 18, 54, 18, 4, "wood2")
    for i, g in enumerate(("fruit1", "fruit2", "fruit1")): o += circ(x - 13 + i * 13, y - 21, 6, g)
    o += rect(x - 32, y - 50, 64, 15, 5, c)
    for i in range(4): o += path(f"M{f(x-32+i*16)},{f(y-36)}a8,8 0 0 0 16,0z", c if i % 2 else "cloud")
    return o
def crate(x, y):
    return rect(x - 12, y - 14, 24, 14, 3, "wood") + circ(x - 5, y - 16, 5.5, "fruit1") + circ(x + 5, y - 16, 5.5, "fruit1") + circ(x, y - 22, 5.5, "fruit1")
def pot(x, y):
    return circ(x, y - 22, 12, "grass3") + path(f"M{f(x-9)},{f(y-14)}h18l-3,14h-12z", "lantern")
def mountain(x, y, w, h, c="mtn"):
    o = path(f"M{f(x-w/2)},{f(y)}L{f(x-6)},{f(y-h)}q6,-7 12,0L{f(x+w/2)},{f(y)}z", c)
    sw = w * 0.17
    o += path(f"M{f(x-6)},{f(y-h)}q6,-7 12,0l{f(sw)},{f(h*0.3)}l{f(-sw*0.5)},-7l{f(-sw*0.55)},9l{f(-sw*0.6)},-9l{f(-sw*0.7)},8z", "snow")
    return o
def pagoda(x, y):
    o = ""
    for i, (w, hh) in enumerate(((44, 18), (34, 16), (24, 14))):
        yy = y - i * 27
        o += rect(x - w / 2, yy - hh, w, hh, 2, "wall") + (rect(x - 5, yy - 13, 10, 13, 2, "wood2") if i == 0 else rect(x - 4, yy - 11, 8, 7, 1.5, "glass"))
        o += roof(x, yy - hh + 2, w, "lantern")
    return o + path(f"M{f(x)},{f(y-86)}v-13", "pole") + circ(x, y - 101, 4, "gold")
def pine(x, y, s=1.0):
    return f'<g transform="translate({f(x)} {f(y)}) scale({s})">' + rect(-3, -8, 6, 10, 2, "wood") + path("M-15,-8h30l-15,-22z", "pine") + path("M-11,-24h22l-11,-18z", "pine") + '</g>'
def sign(x, y, kicker, title, sub):
    w = max(len(title) * 12.5 + 44, len(sub) * 6.3 + 30, 150)
    o = rect(x - w / 2 + 14, y + 52, 8, 22, 3, "wood2") + rect(x + w / 2 - 22, y + 52, 8, 22, 3, "wood2")
    o += rect(x - w / 2, y + 5, w, 62, 14, "wood2") + rect(x - w / 2, y, w, 62, 14, "board")
    o += text(x, y + 17, kicker, "kick") + text(x, y + 40, title, "title") + text(x, y + 55, sub, "t11 boardink")
    return o
def wall_band(W, y):
    o = rect(-8, y - 30, W + 16, 54, 0, "wall") + path(f"M-8,{f(y+10)}H{W+8}", "thin wl")
    o += rect(-8, y - 44, W + 16, 16, 5, "roof") + path(f"M4,{f(y-36)}H{W}", "tiles")
    return o
def gate(x, y, state, tx, title, chips):
    """Moon gate in the garden wall. state: open / closed / locked. chips: [(skill id, met)]."""
    o = rect(x - 50, y - 56, 100, 82, 6, "wall") + roof(x, y - 52, 96, "roof")
    o += circ(x, y - 8, 31, "stone2")
    if state == "open":
        o += circ(x, y - 8, 25, "road") + path(f"M{f(x-22)},{f(y-20)}a25,25 0 0 1 44,0", "arch")
    else:
        dc = "door" if state == "closed" else "locked"
        o += circ(x, y - 8, 25, dc) + path(f"M{f(x)},{f(y-33)}v50", "thin") + circ(x - 6, y - 6, 3.2, "gold") + circ(x + 6, y - 6, 3.2, "gold")
    if state == "locked": o += lock(x + 22, y + 12)
    o += lantern(x - 40, y - 37, 0.85) + lantern(x + 40, y - 37, 0.85)
    # plaque with skill ids, on the wall face beside the gate
    cw = sum(len(c) * 7 + 30 for c, _ in chips) + 6 * (len(chips) - 1)
    pw = max(cw, len(title) * 6.4) + 20
    o += rect(tx - pw / 2, y - 31, pw, 52, 10, "labelbg") + text(tx, y - 15, title, "t11b labelink")
    cx = tx - cw / 2
    for c, met in chips:
        w = len(c) * 7 + 30
        o += rect(cx, y - 7, w, 22, 11, "chipon" if met else "chipoff")
        o += text(cx + w / 2, y + 8.5, c + (" ✓" if met else " ○"), "t12b " + ("chiponink" if met else "labelink"))
        cx += w + 6
    return o
def lock(x, y):
    return circ(x, y, 11.5, "labelbg") + path(f"M{f(x-3.5)},{f(y-1)}v-3a3.5,3.5 0 0 1 7,0v3", "shackle") + rect(x - 5.5, y - 1.5, 11, 8.5, 2, "lockbody n")

# ---------- generated per stop ----------
STATE_TEXT = {"mastered": "Mastered", "done": "Done", "locked": "Locked", "ready": "Ready to start"}
def stop(x, y, num, ch, name, state, frac=None, steps=None, here=0, label=True):
    o = f'<a href="#g{num}" class="stop s-{state}"><title>Group {num}: {name} ({state})</title>'
    if state == "ready":
        o += circ(x, y + 2, 47, "ringready pulse") + circ(x, y + 2, 41, "ringready2")
    if state == "progress":
        r = 42; c = 2 * math.pi * r
        o += circ(x, y + 2, r, "ringout") + circ(x, y + 2, r, "ringtrack")
        o += f'<circle cx="{f(x)}" cy="{f(y+2)}" r="{r}" class="ringfill" stroke-dasharray="{f(c*frac)} {f(c)}" transform="rotate(-90 {f(x)} {f(y+2)})"/>'
    o += circ(x, y + 7, 32, state + "2") + circ(x, y, 32, state)
    o += path(f"M{f(x-23)},{f(y-8)}a25,25 0 0 1 15,-15", "gloss")
    if len(ch) == 1: o += zh(x, y + 13, ch, "ch1 " + ("lockedink" if state == "locked" else "tileink"))
    else: o += zh(x, y + 9, ch, "ch2 " + ("lockedink" if state == "locked" else "tileink"))
    if state == "locked": o += lock(x + 24, y + 24)
    if state == "done":
        o += path(f"M{f(x+22)},{f(y-18)}v-46", "pole") + path(f"M{f(x+22)},{f(y-63)}l25,9l-25,10z", "flag") + circ(x + 22, y - 66, 3.5, "gold")
    if state == "mastered":
        o += path(f"M{f(x-19)},{f(y-33)}l-4,-24l12,10l11,-16l11,16l12,-10l-4,24z", "crown") + circ(x, y - 40, 3, "flag n")
        for sx, sy, s in ((x - 40, y - 34, 6), (x + 41, y - 18, 5)):
            o += path(f"M{f(sx)},{f(sy-s)}q1,{f(s-1)} {f(s)},{f(s)}q{f(-s+1)},1 {f(-s)},{f(s)}q-1,{f(-s+1)} {f(-s)},{f(-s)}q{f(s-1)},-1 {f(s)},{f(-s)}z", "spark")
    if here:
        px = x - here * 53
        o += path(f"M{f(px)},{f(y+22)}V{f(y-92)}", "pole") + circ(px, y - 95, 4.5, "gold")
        bx = px if here > 0 else px - 96
        tail = f"M{f(px)},{f(y-90)}h{f(here*96)}l{f(-here*9)},13l{f(here*9)},13h{f(-here*96)}z"
        o += path(tail, "flag") + text(bx + 45 + (0 if here > 0 else 6), y - 72.5, "You are here", "t12b onflag")
    if label:
        sub = STATE_TEXT.get(state) or steps
        w = max(len(name) * 7.3, len(sub) * 6.1) + 46
        o += rect(x - w / 2, y + 47, w, 40, 12, "labelbg")
        o += circ(x - w / 2 + 17, y + 67, 10, "numbg n") + text(x - w / 2 + 17, y + 71, str(num), "t11b numink")
        o += text(x + 11, y + 63.5, name, "t13b labelink") + text(x + 11, y + 78.5, sub, "t11 labelsub")
    return o + "</a>"
def dot(x, y, on, locked=False):
    return circ(x, y, 6.2, "doton" if on else ("dotlock" if locked else "dotoff"))

# ---------- one map ----------
def build(mode):
    P = mode == "phone"
    W = 375 if P else 960
    L, Rr = (105, 270) if P else (220, 740)
    U = 75
    o = []
    # --- road geometry
    rd = Road(-20, 210)
    if P:
        rd.line(Rr, 210); rd.arc(Rr, 285, U, -90, 90); rd.line(L, 360); rd.arc(L, 435, U, -90, -270); rd.line(Rr, 510)
        rd.arc(Rr, 585, U, -90, 90); rd.line(L, 660); rd.arc(L, 735, U, -90, -270); rd.line(260, 810); rd.arc(260, 850, 40, -90, 0)
        gx1, wy1 = 300, 1042; forkrow, fa, fb, fs = 810, 118, 246, (182, 895)
        rd.line(gx1, 1195); rd.arc(260, 1195, 40, 0, 90); rows2 = 1235
        rd.line(L, rows2); rd.arc(L, rows2 + 75, U, -90, -270); rd.line(Rr, rows2 + 150); rd.arc(Rr, rows2 + 225, U, -90, 90)
        rd.line(L, rows2 + 300); rd.arc(L, rows2 + 375, U, -90, -270); rd.line(Rr, rows2 + 450); rd.arc(Rr, rows2 + 525, U, -90, 90)
        rd.line(115, rows2 + 600); rd.arc(115, rows2 + 640, 40, -90, -180)
        gx2, wy2 = 75, rows2 + 760
        rd.line(gx2, wy2 + 120); rd.arc(115, wy2 + 120, 40, 180, 90); rd.line(300, wy2 + 160)
        H = wy2 + 330
        S = [(215, 210), (240, 360), (135, 510), (215, 660), fs, (170, rows2), (215, rows2 + 150), (170, rows2 + 300), (215, rows2 + 450), (215, rows2 + 600), (200, wy2 + 160)]
    else:
        rd.line(Rr, 210); rd.arc(Rr, 285, U, -90, 90); rd.line(L, 360); rd.arc(L, 435, U, -90, -270); rd.line(760, 510); rd.arc(760, 550, 40, -90, 0)
        gx1, wy1 = 800, 742; forkrow, fa, fb, fs = 510, 330, 590, (460, 595)
        rd.line(gx1, 895); rd.arc(760, 895, 40, 0, 90); rows2 = 935
        rd.line(L, rows2); rd.arc(L, rows2 + 75, U, -90, -270); rd.line(Rr, rows2 + 150); rd.arc(Rr, rows2 + 225, U, -90, 90)
        rd.line(240, rows2 + 300); rd.arc(240, rows2 + 340, 40, -90, -180)
        gx2, wy2 = 200, rows2 + 460
        rd.line(gx2, wy2 + 120); rd.arc(240, wy2 + 120, 40, 180, 90); rd.line(700, wy2 + 160)
        H = wy2 + 330
        S = [(340, 210), (680, 210), (560, 360), (300, 360), fs, (620, rows2), (330, rows2), (340, rows2 + 150), (640, rows2 + 150), (540, rows2 + 300), (420, wy2 + 160)]
    rd.finish()
    G = [("我", "Me and you", "mastered"), ("你好", "Greetings", "done"), ("人", "People", "progress"), ("很", "Very, also, all", "ready"),
         ("五", "Numbers", "ready"), ("这", "This and that", "locked"), ("吗", "Asking questions", "locked"), ("名", "Names and countries", "locked"),
         ("个", "Counting things", "locked"), ("有", "Having", "locked"), ("家", "Family", "locked")]
    main_idx = [0, 1, 2, 3, 5, 6, 7, 8, 9, 10]       # stops on the main road; 4 (Numbers) sits on the side loop
    spos = {i: rd.near(*S[i]) for i in main_idx}
    s_gate1, s_gate2 = rd.near(gx1, wy1), rd.near(gx2, wy2)
    # steps after each stop (word batches, sentences, story, questions); filled count
    steps = {0: (4, 4), 1: (5, 5), 2: (4, 2), 3: (4, 0), 5: (4, 0), 6: (5, 0), 7: (4, 0), 8: (4, 0), 9: (4, 0)}
    nxt = {0: spos[1], 1: spos[2], 2: spos[3], 3: s_gate1 - 40, 5: spos[6], 6: spos[7], 7: spos[8], 8: spos[9], 9: s_gate2 - 40}
    s_here = spos[2]
    dots = []
    for i, (n, on) in steps.items():
        a, b = spos[i] + 62, nxt[i] - 62
        if i == 3: b = min(b, rd.near(fa, forkrow) - 22)   # keep clear of the fork
        for k in range(n):
            s = a + (b - a) * (k + 0.5) / n
            dots.append((rd.at(s), k < on, i >= 5))
            if i == 2 and k < on: s_here = s
    # fork loop for Numbers
    fy = forkrow; p0 = (fa, fy); p3 = fs; q3 = (fb, fy)
    c1 = (fa, fy + 62), (fs[0] - 62, fs[1]); c2 = (fs[0] + 62, fs[1]), (fb, fy + 62)
    loop_d = f"M{fa},{fy}C{c1[0][0]},{c1[0][1]} {c1[1][0]},{c1[1][1]} {p3[0]},{p3[1]}C{c2[0][0]},{c2[0][1]} {c2[1][0]},{c2[1][1]} {fb},{fy}"

    # --- backgrounds
    b1, b2 = wy1, wy2
    o.append(rect(0, 0, W, 130, 0, "sky n") + rect(0, 96, W, b1 - 96, 0, "grass n") + rect(0, b1, W, b2 - b1, 0, "plaza n") + rect(0, b2, W, H - b2, 0, "alp n"))
    rnd = random.Random(7)
    scat = ""
    for _ in range(int(W * 0.11)):
        x, y = rnd.uniform(8, W - 8), rnd.uniform(130, b1 - 60)
        scat += path(f"M{f(x-4)},{f(y)}l2,-6M{f(x)},{f(y)}v-8M{f(x+4)},{f(y)}l-2,-6", "tuft")
    for _ in range(int(W * 0.10)):
        x, y = rnd.uniform(8, W - 30), rnd.uniform(b1 + 40, b2 - 60)
        scat += rect(x, y, rnd.choice((18, 26, 34)), 9, 4.5, "plaza2 n")
    for _ in range(int(W * 0.05)):
        x, y = rnd.uniform(8, W - 8), rnd.uniform(b2 + 40, H - 30)
        scat += path(f"M{f(x-4)},{f(y)}l2,-6M{f(x)},{f(y)}v-8M{f(x+4)},{f(y)}l-2,-6", "tuft2")
    o.append(scat)
    o.append('<g class="o">')
    # sky line of rolling hills
    hill = f"M-10,132"
    x = -10
    while x < W + 10:
        hill += f"q{f(W/10)},-46 {f(W/5)},0"; x += W / 5
    o.append(path(hill + f"V200H-10z", "grass n") + path(hill, "hillline"))
    # --- region 1 art: rice terraces, river and stone bridge, bamboo
    if P:
        o.append(sun(322, 44) + cloud(64, 40, 0.8) + cloud(240, 84, 0.6))
        rv = "M196,96C190,150 108,150 100,212C94,256 44,262 -16,276"
        o.append(river(rv, 22))
        o.append(terrace(318, 152, 96, 3) + terrace(40, 352, 104, 3) + terrace(334, 470, 80, 2) + terrace(36, 640, 92, 3) + terrace(330, 772, 94, 3) + terrace(52, 940, 96, 3))
        o.append(bamboo(30, 196, 56) + bamboo(346, 660, 60) + bamboo(22, 800, 56) + bamboo(262, 968, 50))
        o.append(tree(124, 334, 0.75) + bush(118, 458) + rock(94, 440) + tree(120, 600, 0.75) + rock(318, 912) + bush(96, 990) + tree(346, 880, 0.8))
    else:
        o.append(sun(868, 46) + cloud(120, 44, 0.9) + cloud(520, 34, 0.7) + cloud(700, 88, 0.6))
        rv = "M250,96C246,150 162,150 150,212C140,262 70,268 -16,290"
        o.append(river(rv, 26))
        o.append(terrace(880, 170, 130, 4) + terrace(70, 420, 120, 3) + terrace(905, 330, 96, 3) + terrace(430, 296, 120, 3) + terrace(120, 640, 140, 4) + terrace(880, 640, 130, 3) + terrace(690, 660, 90, 2))
        o.append(bamboo(46, 200, 60) + bamboo(420, 150, 44) + bamboo(930, 480, 64) + bamboo(40, 540, 60) + bamboo(250, 690, 54) + bamboo(600, 700, 50))
        o.append(tree(760, 160, 0.9) + tree(470, 478, 0.9) + bush(520, 462) + rock(410, 470) + tree(180, 300, 0.85) + bush(840, 420) + rock(900, 560) + tree(56, 700, 0.9) + bush(330, 300) + tree(660, 300, 0.8) + rock(700, 566))
    # --- region 2 art: market street with lanterns
    if P:
        y = rows2
        o.append(house(330, y - 96, 54, 32) + stall(322, y + 110) + stall(48, y + 262, "awn2") + house(330, y + 420, 54, 32, "roof2") + stall(52, y + 566))
        o.append(lantern_string(322, y + 4, 366, y + 4, 1, 6) + lantern_string(262, y + 330, 350, y + 326, 2, 8) + lantern_string(272, y + 642, 360, y + 638, 3, 9))
        o.append(crate(292, y + 124) + pot(22, y + 300) + crate(92, y + 420) + pot(24, y + 470) + pot(160, y + 700) + crate(118, y + 126))
    else:
        y = rows2
        o.append(house(880, y - 20, 60, 36) + house(70, y - 60, 60, 36, "roof2") + stall(480, y - 44) + stall(880, y + 110, "awn2") + house(480, y + 124, 60, 34, "roof2")
                 + stall(70, y + 240) + house(880, y + 280, 60, 36, "roof2") + stall(66, y + 96, "awn2") + house(780, y + 380, 56, 32) + stall(660, y + 392, "awn2") + house(60, y + 400, 56, 32))
        o.append(lantern_string(426, y + 28, 534, y + 28, 3, 7) + lantern_string(452, y + 184, 568, y + 184, 3, 8) + lantern_string(300, y + 352, 470, y + 352, 4, 10) + lantern_string(820, y + 180, 940, y + 180, 3, 9))
        o.append(crate(440, y - 30) + pot(940, y - 14) + crate(530, y + 126) + pot(428, y + 124) + crate(110, y + 250) + pot(940, y + 300) + pot(600, y + 400) + crate(840, y + 124) + pot(20, y + 250))
    # --- region 3 art: mountain pass with a small pagoda
    y = wy2
    if P:
        o.append(mountain(262, y + 322, 130, 62, "mtn2") + mountain(334, y + 326, 120, 92))
        o.append(pagoda(86, y + 306) + pine(30, y + 250) + pine(150, y + 292, 0.8) + pine(196, y + 312, 0.9) + pine(22, y + 312, 0.9))
    else:
        o.append(mountain(560, y + 130, 190, 96, "mtn2") + mountain(680, y + 134, 200, 112) + mountain(820, y + 132, 170, 90, "mtn2") + mountain(920, y + 134, 120, 70))
        o.append(pagoda(790, y + 290) + pine(60, y + 150) + pine(92, y + 164, 0.8) + pine(300, y + 290, 0.9) + pine(340, y + 300, 0.8) + pine(560, y + 290) + pine(900, y + 300, 0.9) + pine(40, y + 300) + pine(860, y + 200, 0.8) + pine(130, y + 300, 0.8))
    o.append('</g>')
    # --- road: outline, surface, travelled part
    lw = 26
    o.append(f'<path d="{rd.d}" class="rd-o" stroke-width="{lw+7}"/><path d="{loop_d}" class="rd-o" stroke-width="{lw+1}"/>')
    o.append(f'<path d="{rd.d}" class="rd-new" stroke-width="{lw}"/><path d="{loop_d}" class="rd-new" stroke-width="{lw-6}"/>')
    o.append(f'<path d="{rd.d}" class="rd-done" stroke-width="{lw}" stroke-dasharray="{f(s_here+8)} 99999"/>')
    o.append(f'<path d="{loop_d}" class="rd-dash"/>')
    o.append('<g class="o">')
    o.append(bridge(*((100, 210) if P else (150, 210))))
    # start post
    sx = 44 if P else 70
    o.append(path(f"M{sx},186v-44", "pole") + rect(sx - 2, 136, 50, 22, 6, "board") + text(sx + 23, 151.5, "Start", "t12b boardink"))
    # fog over the road where region 3 fades out
    for (x, y), on, lk in dots: o.append(dot(x, y, on, lk))
    for t in (0.33, 0.62):
        o.append(dot(*bez(p0, c1[0], c1[1], p3, t), False)); o.append(dot(*bez(p3, c2[0], c2[1], q3, 1 - t), False))
    # fork signpost
    kx, ky = (fa - 40, fy - 20) if P else (fa - 44, fy - 20)
    o.append(path(f"M{kx},{ky+44}v-40", "pole") + path(f"M{kx-34},{ky-10}h62l9,10l-9,10h-62z", "board") + text(kx - 1, ky + 4.5, "Any order", "t11b boardink"))
    # walls and gates
    o.append(wall_band(W, wy1) + gate(gx1, wy1, "closed", 150 if P else 560, "Skill gate · 1 of 2", [("G1", True), ("L1", False)]))
    o.append(wall_band(W, wy2) + gate(gx2, wy2, "locked", 245 if P else 470, "Skill gate · locked", [("G2", False), ("L2", False), ("R1", False)]))
    # region signs
    if P:
        o.append(sign(128, 22, "REGION 1", "Hello", "Groups 1 to 5"))
        o.append(sign(128, wy1 + 44, "REGION 2", "Asking", "Groups 6 to 10"))
        o.append(sign(244, wy2 + 42, "REGION 3", "Family and time", "Groups 11 to 15"))
    else:
        o.append(sign(480, 24, "REGION 1", "Hello", "Groups 1 to 5"))
        o.append(sign(330, wy1 + 50, "REGION 2", "Asking", "Groups 6 to 10"))
        o.append(sign(372, wy2 + 42, "REGION 3", "Family and time", "Groups 11 to 15"))
    # review camp beside the current stop
    cx, cy = (292, 612) if P else (770, 462)
    tx, ty = S[2]
    o.append(path(f"M{tx+46},{ty+26}Q{(tx+cx)/2+10},{ty+34} {cx-34},{cy-22}", "trail"))
    o.append(teahouse(cx, cy) + badge(cx + (0 if P else 4), cy - 72 + (0 if P else 0), "12 to review"))
    # stops
    for i, (ch, name, st) in enumerate(G):
        x, y = S[i]
        o.append(stop(x, y, i + 1, ch, name, st, frac=0.5, steps="2 of 4 steps", here=(1 if P else 1) if i == 2 else 0))
    # clouds closing the map
    o.append(cloud(W * 0.82, H - 34, 1.5 if P else 1.9) + cloud(W * 0.5, H - 8, 1.6 if P else 2.2) + cloud(W * 0.12, H - 14, 1.3 if P else 1.8)
             + (cloud(W * 0.32, H - 20, 1.7) + cloud(W * 0.68, H - 12, 1.8) + cloud(W * 0.96, H - 10, 1.6) if not P else "") + cloud(W * 0.97, wy2 + 190, 1.0))
    o.append('</g>')
    return (f'<svg class="map" viewBox="0 0 {W} {H}" width="{W}" height="{H}" role="group" aria-label="Learning path: regions, word groups and skill gates">'
            + "".join(o) + '</svg>')

def legend():
    o = []
    items = [("locked", "Locked", "这"), ("ready", "Ready", "很"), ("progress", "In progress", "人"), ("done", "Done", "你好"), ("mastered", "Mastered", "我")]
    for st, lab, ch in items:
        o.append(f'<figure><svg class="map" viewBox="0 0 120 124" width="120" height="124" role="img" aria-label="{lab} stop"><g class="o">'
                 + stop(60, 74, 0, ch, "", st, frac=0.5, label=False) + f'</g></svg><figcaption>{lab}</figcaption></figure>')
    for st, lab in (("open", "Gate open"), ("closed", "Gate closed")):
        g = gate(60, 80, st, -400, "", [])
        o.append(f'<figure><svg class="map" viewBox="0 0 120 124" width="120" height="124" role="img" aria-label="{lab}"><g class="o">{g}</g></svg><figcaption>{lab}</figcaption></figure>')
    o.append('<figure><svg class="map" viewBox="0 0 120 124" width="120" height="124" role="img" aria-label="Step dots"><path d="M4,74H116" class="rd-o" stroke-width="33"/><path d="M4,74H116" class="rd-new" stroke-width="26"/><path d="M4,74H62" class="rd-done" stroke-width="26"/><g class="o">'
             + dot(22, 74, True) + dot(48, 74, True) + dot(74, 74, False) + dot(100, 74, False) + '</g></svg><figcaption>Steps: done, to do</figcaption></figure>')
    return "".join(o)

def app(mode, extra=""):
    P = mode == "phone"
    head = ('<header class="top"><a class="brand" href="#"><span class="mark" lang="zh-Hans">步步</span><span class="name">StepByStep</span></a>'
            '<nav class="main" aria-label="Main"><a href="#" aria-current="page">Today</a><a href="#">Skill Map</a><a href="#">Tutor</a><a href="#">Words</a><a href="#">Assessment</a></nav></header>')
    bar = ('<div class="gobar"><div class="where"><strong>Region 1 · 3 of 5 stops</strong>'
           '<span class="track" role="img" aria-label="2 of 5 stops finished, third in progress"><i class="on"></i><i class="on"></i><i class="half"></i><i></i><i></i></span>'
           '<span class="next">Next: People · sentences</span></div><a class="go" href="#">Continue <span aria-hidden="true">→</span></a></div>')
    svg = build(mode)
    if P: return f'<div class="app phone {extra}">{head}<div class="mapwrap">{svg}</div>{bar}</div>'
    return f'<div class="app desk {extra}">{head}{bar}<div class="mapwrap">{svg}</div></div>'

LIGHT = dict(ol="#1F2430", sky="#8FD8FF", cloud="#FFFFFF", sun="#FFD23F", grass="#A6E06B", grass2="#7CCB4E", grass3="#4FB548", paddy="#D2F291",
             water="#47B8F5", water2="#C4ECFF", stone="#D5DAE3", stone2="#A3ACBB", bamboo="#57C255", bamboo2="#2E9A44", plaza="#FFDDA6", plaza2="#F6C686",
             wall="#FFF7E8", roof="#3F74D8", roof2="#19A99A", awn1="#FF5A4F", awn2="#19B5A5", lantern="#F2412F", gold="#FFC83D", wood="#C98845", wood2="#93582B",
             board="#FFE9B8", boardink="#3B2412", glass="#9ADCFF", fruit1="#FF9A2E", fruit2="#7CCB4E", mtn="#A99BF5", mtn2="#8474E0", snow="#FFFFFF", alp="#C6EBCF", pine="#2E9A6A",
             road="#FFE48F", roadnew="#F7EDD3", mastered="#FFC83D", mastered2="#DE9A14", done="#62D47F", done2="#2FA35A", progress="#74CEFF", progress2="#2E93D6",
             ready="#FF8F63", ready2="#E0562B", locked="#D3D7DE", locked2="#A1A8B4", lockedink="#565C69", tileink="#16181D", ring="#0E6B66", flag="#C92A1B", doton="#D7301F",
             labelbg="#FFFFFF", labelink="#16181D", labelsub="#3D424D", duebg="#FFF4DC", duefg="#6E4700", door="#D7301F", chipon="#0E6B66", chiponink="#FFFFFF", chipoff="#ECEAE4",
             numbg="#16181D", numink="#FFFFFF", tuft="#7CCB4E", tuft2="#9AD4AA", glowo="0", sunv="inline", moonv="none")
DARK = dict(ol="#080A10", sky="#1A2352", cloud="#46528A", sun="#F6EFC4", grass="#2C6A49", grass2="#24593E", grass3="#1B4A33", paddy="#3E8A5C",
            water="#2B62BD", water2="#7FB0F0", stone="#69728A", stone2="#4A5268", bamboo="#3E9C56", bamboo2="#236F3C", plaza="#6A4A3C", plaza2="#5A3E32",
            wall="#B9AFA6", roof="#2C4FA3", roof2="#157F76", awn1="#D9483F", awn2="#168F84", lantern="#FF6A4A", gold="#FFD05A", wood="#9A6535", wood2="#6B3F1F",
            board="#E9CF98", boardink="#2B1A0C", glass="#FFE08A", fruit1="#F08A24", fruit2="#5FAE45", mtn="#5B50A8", mtn2="#463C8C", snow="#C9CDF0", alp="#2B4F52", pine="#1E6B4C",
            road="#E8C76E", roadnew="#8C8470", mastered="#FFC83D", mastered2="#B87C0C", done="#58C674", done2="#237F45", progress="#69C2F2", progress2="#2377B3",
            ready="#FF8F63", ready2="#C2461F", locked="#4C5363", locked2="#333948", lockedink="#D0D4DC", tileink="#16181D", ring="#4FC3BB", flag="#C92A1B", doton="#D7301F",
            labelbg="#1C1F26", labelink="#ECEAE4", labelsub="#C3C0B8", duebg="#3D2E0A", duefg="#F5D58A", door="#B5321F", chipon="#4FC3BB", chiponink="#062B28", chipoff="#2A2E37",
            numbg="#ECEAE4", numink="#121418", tuft="#3A7F58", tuft2="#3A6466", glowo="0.3", sunv="none", moonv="inline")
FILLS = [k for k in LIGHT if k not in ("ol", "glowo", "sunv", "moonv", "road", "roadnew", "ring")]

def css():
    v = lambda d: "".join(f"--m-{k}:{val};" for k, val in d.items())
    c = []
    c.append(":root{color-scheme:light;--ink:#16181D;--paper:#F1EFEA;--surface:#FFFFFF;--line:#D3D0C8;--text2:#2A2E37;--text3:#3D424D;--muted:#5B6170;--track:#E4E2DC;--chip:#ECEAE4;--accent:#B42318;--on-accent:#FFFFFF;--on-ink:#FFFFFF;--teal:#0E6B66;--btn-edge:#16181D;" + v(LIGHT) + "}")
    c.append(".dark{--ink:#ECEAE4;--paper:#121418;--surface:#1C1F26;--line:#323843;--text2:#D5D2CA;--text3:#C3C0B8;--muted:#A9AEBB;--track:#323843;--chip:#2A2E37;--accent:#FF9B8D;--on-accent:#2B0905;--on-ink:#121418;--teal:#4FC3BB;--btn-edge:#080A10;" + v(DARK) + "}")
    c.append("*{box-sizing:border-box}html{-webkit-text-size-adjust:100%}body{margin:0;background:#E7E4DD;color:#16181D;font:15px/1.5 Inter,'Noto Sans SC','PingFang SC',system-ui,sans-serif}")
    c.append("h1,h2,h3,p,figure{margin:0}a{color:inherit}:focus-visible{outline:3px solid var(--ink);outline-offset:2px}")
    c.append("[lang='zh-Hans']{font-family:'Noto Sans SC','PingFang SC','Hiragino Sans GB',sans-serif}")
    # app chrome (same tokens as web_style.prime)
    c.append(".app{background:var(--paper);color:var(--ink);position:relative}")
    c.append("header.top{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:4px 12px;padding:12px 32px;background:var(--surface);border-bottom:1px solid var(--line)}")
    c.append(".brand{display:flex;align-items:baseline;gap:10px;text-decoration:none}.brand .mark{font:700 26px 'Noto Serif SC','Songti SC',serif;color:var(--accent)}.brand .name{font-weight:700;color:var(--ink)}")
    c.append("nav.main{display:flex;flex-wrap:wrap;gap:4px}nav.main a{display:inline-flex;align-items:center;min-height:44px;padding:0 16px;border-radius:8px;color:var(--text2);text-decoration:none;font-weight:500}nav.main a[aria-current='page']{background:var(--ink);color:var(--on-ink)}")
    c.append(".phone header.top{padding:8px 12px}.phone nav.main{flex-wrap:nowrap;gap:0;width:100%;justify-content:space-between}.phone nav.main a{padding:0 8px;font-size:14px;white-space:nowrap}")
    c.append(".mapwrap{background:var(--m-grass);line-height:0}.desk .mapwrap{display:flex;justify-content:center;background:var(--m-ol);border-bottom:1px solid var(--line)}")
    c.append(".phone svg.map{width:100%}svg.map{display:block;max-width:100%;height:auto;font-family:Inter,system-ui,-apple-system,'Segoe UI',sans-serif}")
    c.append(".gobar{position:sticky;z-index:3;display:flex;align-items:center;justify-content:space-between;gap:12px;background:var(--surface);line-height:1.35}")
    c.append(".phone .gobar{bottom:0;padding:10px 14px 14px;border-top:3px solid var(--btn-edge)}.desk .gobar{top:0;padding:10px 32px;border-bottom:3px solid var(--btn-edge)}")
    c.append(".where{display:flex;flex-direction:column;gap:3px;min-width:0;font-size:13px}.where strong{font-size:13.5px;white-space:nowrap}.phone .go{padding:0 20px}.where .next{color:var(--text3);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}")
    c.append(".desk .where{flex-direction:row;align-items:center;gap:14px;font-size:14px}.desk .where strong{font-size:15px}")
    c.append(".track{display:flex;gap:3px}.track i{display:block;width:22px;height:7px;border-radius:4px;background:var(--track)}.track i.on{background:var(--teal)}.track i.half{background:linear-gradient(90deg,var(--teal) 50%,var(--track) 50%)}")
    c.append(".go{display:inline-flex;align-items:center;justify-content:center;gap:8px;flex:0 0 auto;min-height:52px;padding:0 26px;border:3px solid var(--btn-edge);border-radius:16px;background:var(--accent);color:var(--on-accent);font-weight:800;font-size:18px;text-decoration:none;box-shadow:0 5px 0 var(--btn-edge);transform:translateY(-3px)}")
    c.append(".go:hover{box-shadow:0 3px 0 var(--btn-edge);transform:translateY(-1px)}.go:active{box-shadow:0 0 0 var(--btn-edge);transform:translateY(2px)}")
    # map drawing rules
    c.append("svg.map .o *{stroke:var(--m-ol);stroke-width:3;stroke-linejoin:round;stroke-linecap:round}svg.map .o .n,svg.map .o text{stroke:none}")
    c.append("".join(f"svg.map .{k}{{fill:var(--m-{k})}}" for k in FILLS))
    c.append("svg.map .road{fill:var(--m-road)}svg.map .o .thin{fill:none;stroke-width:2}svg.map .o .wl{opacity:.25}svg.map .o .tiles{fill:none;stroke-width:2;stroke-dasharray:1 9}")
    c.append("svg.map .o .shine{fill:none;stroke:var(--m-water2);stroke-width:2.5;opacity:.9}svg.map .o .gloss{fill:none;stroke:#fff;stroke-width:5;opacity:.55}svg.map .s-locked .gloss{opacity:.25}")
    c.append("svg.map .o .hillline,svg.map .o .arch,svg.map .o .string,svg.map .o .pole,svg.map .o .shackle{fill:none}svg.map .o .pole{stroke-width:5}svg.map .o .shackle{stroke:var(--m-labelink);stroke-width:2.5}svg.map .lockbody{fill:var(--m-labelink)}")
    c.append("svg.map .o .ray{stroke:var(--m-sun);stroke-width:5}svg.map .o .moonspot{fill:#000;opacity:.12}svg.map .sunonly{display:var(--m-sunv)}svg.map .moononly{display:var(--m-moonv)}")
    c.append("svg.map .o .steam{fill:none;stroke:#fff;stroke-width:3;opacity:.85}svg.map .o .tassel{fill:none;stroke:var(--m-gold);stroke-width:3}svg.map .o .glow{fill:var(--m-gold);opacity:var(--m-glowo)}")
    c.append("svg.map .tuft,svg.map .tuft2{fill:none;stroke-width:2;stroke-linecap:round}svg.map .tuft{stroke:var(--m-tuft)}svg.map .tuft2{stroke:var(--m-tuft2)}")
    c.append("svg.map .rv-o,svg.map .rv,svg.map .rv-s,svg.map .rd-o,svg.map .rd-new,svg.map .rd-done,svg.map .rd-dash{fill:none;stroke-linecap:round;stroke-linejoin:round}")
    c.append("svg.map .o .rv-o{stroke:var(--m-ol)}svg.map .o .rv{stroke:var(--m-water)}svg.map .o .rv-s{stroke:var(--m-water2);stroke-dasharray:14 26}")
    c.append("svg.map .rd-o{stroke:var(--m-ol)}svg.map .rd-new{stroke:var(--m-roadnew)}svg.map .rd-done{stroke:var(--m-road);stroke-linecap:butt}svg.map .rd-dash{stroke:var(--m-ol);stroke-width:2;stroke-dasharray:2 9;opacity:.45}")
    c.append("svg.map .o .trail{fill:none;stroke:var(--m-wood2);stroke-width:4;stroke-dasharray:1 9}")
    c.append("svg.map .o .ringout{fill:none;stroke-width:14}svg.map .o .ringtrack{fill:none;stroke:var(--m-labelbg);stroke-width:8}svg.map .o .ringfill{fill:none;stroke:var(--m-ring);stroke-width:8;stroke-linecap:butt}")
    c.append("svg.map .o .ringready{fill:none;stroke:var(--m-ready);stroke-width:5;opacity:.5}svg.map .o .ringready2{fill:none;stroke:#fff;stroke-width:6}")
    c.append("svg.map .pulse{transform-box:fill-box;transform-origin:center;animation:pulse 2.2s ease-in-out infinite}@keyframes pulse{0%,100%{transform:scale(.94);opacity:.75}50%{transform:scale(1.08);opacity:.2}}@media (prefers-reduced-motion:reduce){svg.map .pulse{animation:none}}")
    c.append("svg.map .crown{fill:var(--m-gold)}svg.map .spark{fill:#fff}svg.map .dotoff{fill:var(--m-labelbg)}svg.map .dotlock{fill:var(--m-locked)}svg.map .onflag{fill:#fff}")
    c.append("svg.map text{font-weight:500}svg.map .zh{font-family:" + ZH + ";font-weight:700}svg.map .ch1{font-size:36px}svg.map .ch2{font-size:25px}")
    c.append("svg.map .t11{font-size:11px}svg.map .t11b{font-size:11px;font-weight:700}svg.map .t12b{font-size:12px;font-weight:700}svg.map .t13b{font-size:13px;font-weight:700}")
    c.append("svg.map .kick{font-size:10px;font-weight:800;letter-spacing:1.5px;fill:var(--m-boardink)}svg.map .title{font-size:21px;font-weight:800;fill:var(--m-boardink)}")
    c.append("svg.map a.stop{cursor:pointer}svg.map a.stop:hover .labelbg{fill:var(--m-board)}svg.map a.stop:hover .labelink,svg.map a.stop:hover .labelsub{fill:var(--m-boardink)}")
    # mockup page scaffolding
    c.append(".live .phone{display:block}.live .desk{display:none}@media (min-width:720px){.live .phone{display:none}.live .desk{display:block;max-width:1040px;margin:0 auto}}")
    c.append(".doc{max-width:1040px;margin:0 auto;padding:28px 20px 60px;display:flex;flex-direction:column;gap:22px}.doc h1{font-size:22px}.doc h2{font-size:17px;margin-top:8px}.doc p,.doc li{max-width:72ch;color:#2A2E37}.doc ul{margin:0;padding-left:20px;display:flex;flex-direction:column;gap:6px}")
    c.append(".frames{display:flex;flex-wrap:wrap;gap:24px;align-items:flex-start}.frame{display:flex;flex-direction:column;gap:8px;min-width:0;max-width:100%}.frame>span{font-weight:700;font-size:13px}")
    c.append(".device{width:381px;max-width:100%;height:700px;overflow:auto;border:3px solid #16181D;border-radius:22px;background:#16181D}.device.wide{width:1006px;height:640px}.device.crop{height:560px}")
    c.append(".only-wide{display:none}@media (min-width:720px){.only-wide{display:flex}.only-narrow{display:none}}")
    c.append(".legend{display:flex;flex-wrap:wrap;gap:6px 10px;padding:14px;border-radius:16px;background:var(--m-grass);border:3px solid #16181D}.legend figure{display:flex;flex-direction:column;align-items:center;width:112px}.legend svg{width:104px;height:auto}.legend figcaption{font-size:12.5px;font-weight:700;background:#fff;border-radius:999px;padding:1px 10px;text-align:center}")
    c.append(".sw{display:flex;flex-wrap:wrap;gap:8px}.sw span{display:inline-flex;align-items:center;gap:6px;font:12px ui-monospace,Menlo,monospace;background:#fff;border:1px solid #D3D0C8;border-radius:8px;padding:3px 8px 3px 4px}.sw i{width:18px;height:18px;border-radius:5px;border:2px solid #1F2430}")
    c.append(".banner{background:#16181D;color:#fff;padding:8px 20px;font-size:13px}.banner b{color:#FFC83D}")
    return "\n".join(c)

def swatches(d, keys):
    return '<div class="sw">' + "".join(f'<span><i style="background:{d[k]}"></i>{k} {d[k]}</span>' for k in keys) + '</div>'

def page():
    keys = ["ol", "sky", "grass", "grass2", "grass3", "paddy", "water", "bamboo", "stone", "plaza", "plaza2", "wall", "roof", "roof2", "lantern", "gold", "wood", "board",
            "mtn", "alp", "road", "roadnew", "mastered", "done", "progress", "ready", "locked", "ring", "flag"]
    h = ['<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">',
         '<title>Learning path map - StepByStep mockup</title><style>', css(), '</style></head><body>',
         '<div class="banner"><b>Mockup</b> · StepByStep learning path. The page below is live: phone layout under 720 px, desktop layout above. Notes and frames follow the map.</div>',
         '<div class="live">', app("phone"), app("desk"), '</div>',
         '<div class="doc"><h1>Frames and notes</h1>',
         '<h2>Every state</h2><div class="legend">', legend(), '</div>',
         '<h2>Other frames</h2><div class="frames">',
         '<div class="frame only-wide"><span>Phone, 375 px (scroll inside the frame; the Continue bar sticks to the bottom)</span><div class="device">', app("phone"), '</div></div>',
         '<div class="frame"><span>Dark mode, region 1 and the gate (night version of the same art)</span><div class="device crop">', app("phone", "dark"), '</div></div>',
         '<div class="frame only-narrow"><span>Desktop, 1000 px (scroll sideways)</span><div class="device wide"><div style="width:1000px">', app("desk"), '</div></div></div>',
         '</div>',
         '<h2>Light palette</h2>', swatches(LIGHT, keys), '<h2>Dark palette</h2>', swatches(DARK, keys),
         '<h2>How dark mode shifts</h2><ul>'
         '<li>Same shapes, one set of CSS custom properties swapped (in the app: under <code>prefers-color-scheme: dark</code>; here the <code>.dark</code> class forces it for the frame).</li>'
         '<li>Day becomes night: indigo sky, the sun turns into a moon, land and plaza drop to deep greens and browns, lanterns and windows gain a glow.</li>'
         '<li>Stop tiles, the travelled road, flags and rings keep their bright colours, so progress stands out more at night. Label pills use the app surface colour with light text.</li></ul>',
         '<h2>Fixed art and generated parts</h2><ul>'
         '<li><b>Fixed per region</b> (drawn once, two layouts each): background bands, sky and hills, river and bridge, terraces, bamboo, trees, market houses, stalls, lantern strings, mountains, pagoda, clouds, the region sign, the garden wall.</li>'
         '<li><b>Generated from course data</b>: the road (a list of lines and arcs: rows joined by U-turns), stop positions along it, the stop tile with its character, number, title and state, the step dots (count and how many are filled), the travelled part of the road (one <code>stroke-dasharray</code> on the same path), the fork loop, gate state and its skill chips, the review badge number, the "You are here" banner, and the Continue bar text.</li>'
         '<li>Everything is circles, rects, ellipses and short paths with one outline rule; no gradients, filters, images, ids or scripts. The pulse on a ready stop is a CSS animation and stops under <code>prefers-reduced-motion</code>.</li></ul>',
         '<h2>Reading the map</h2><ul>'
         '<li>A stop is a word group. The dots after a stop are its steps (word batches, sentences, story, questions); filled dots are finished steps, and the ring on the current stop shows the same count.</li>'
         '<li>The side loop marked "Any order" holds Numbers: it leaves and rejoins the main road, so the gate can be reached either way.</li>'
         '<li>The moon gate in the wall ends a region. Its plaque lists the skill ids it needs; a met skill is teal with a tick. The second gate is locked.</li></ul>',
         '</div></body></html>']
    return "\n".join(h)

if __name__ == "__main__":
    open(sys.argv[1], "w", encoding="utf-8").write(page())

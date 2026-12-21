"""Build a road-following guide from the player's own track meshes."""
import math
import os
from pathlib import Path
import struct
import sys
import zlib


def sections(path):
    raw = path.read_bytes()
    d = zlib.decompress(raw[8:]) if raw[:4] == b"SBZ1" else raw
    def u(i):
        return struct.unpack_from("<I", d, i)[0]
    for k in range(u(20)):
        h = u(28 + k*8)
        if u(h) != 5 or u(h+8) < 1_000_000:
            continue
        ext = h + 20 + u(h+16)*4
        b = ext + 4 + u(ext)*4
        # Road v5 contains transverse strips spaced about one metre apart.
        n = u(b+8)
        if u(b) != 5 or not 1000 < n < 8000 or u(b+28) != 48:
            continue
        end = b+u(h+8)
        if end > len(d) or b+48+n*136 > end:
            raise ValueError(f"Invalid strip table in {path}")
        rows = []
        for i in range(n):
            start = b+u(b+48+136*i+120)
            width = u(start)
            if not 6 <= width <= u(b+4) <= 128 or start+48*(width+2) > end:
                raise ValueError(f"Invalid cross section in {path}")
            row = [struct.unpack_from("<fff", d, start+48*j) for j in range(1,width+2)]
            if not all(math.isfinite(f) for p in row for f in p):
                raise ValueError(f"Invalid road position in {path}")
            rows.append(row)
        return rows
    raise ValueError(f"Unrecognized road mesh in {path}")


def road(rows):
    # Align the transverse axis with the left normal used by the corner planner.
    n = len(rows)
    mid = [tuple((x+y)*.5 for x,y in zip(r[0],r[-1])) for r in rows]
    centers = []
    for i,row in enumerate(rows):
        dx, dz = (mid[(i+4)%n][k]-mid[i-4][k] for k in (0,2))
        if dx*(row[-1][2]-row[0][2])-dz*(row[-1][0]-row[0][0]) < 0:
            row.reverse()
        x,_,z = mid[i]
        ux, uz = row[-1][0]-row[0][0], row[-1][2]-row[0][2]
        width = math.hypot(ux,uz)
        if not 4 < width < 100:
            raise ValueError(f"Invalid road width at {i}: {width}")
        ux,uz = ux/width,uz/width
        # Smooth changes of width without straightening elevation changes.
        shift = sum((mid[(i+j)%n][0]-x)*ux+(mid[(i+j)%n][2]-z)*uz for j in range(-6,7))/13
        centers.append((x+ux*shift, mid[i][1], z+uz*shift))
    length = [0.]
    for i,p in enumerate(centers):
        length.append(length[-1]+math.dist(p,centers[(i+1)%n]))
    count = round(length[-1]/4)*2
    points, spans = [], []
    j = 0
    for i in range(count):
        s = length[-1]*i/count
        while length[j+1] <= s:
            j+=1
        t = (s-length[j])/(length[j+1]-length[j])
        points.append(tuple(a+(b-a)*t for a,b in zip(centers[j],centers[(j+1)%n])))
        spans.append((rows[j],rows[(j+1)%n],t))
    return points, spans


def surface(span,x,z):
    # Sample the pavement at the actual lateral position, including banking.
    def across(row):
        a, c = row[0],row[-1]
        dx,dz = c[0]-a[0],c[2]-a[2]
        u = (x-a[0])*dx+(z-a[2])*dz
        prev = 0.
        for p,q in zip(row,row[1:]):
            at = (q[0]-a[0])*dx+(q[2]-a[2])*dz
            if at >= u and at > prev:
                t = max(0.,(u-prev)/(at-prev))
                return tuple(v+(w-v)*t for v,w in zip(p,q))
            prev = at
        return c
    a,b,t = span
    return tuple(v+(w-v)*t for v,w in zip(across(a),across(b)))


def plan(p, spans, name):
    n = len(p)
    def bend(pts, i, step):
        x,_,z = pts[i]
        a,_,b = pts[i-step]
        c,_,d = pts[(i+step)%n]
        return 2*((x-a)*(d-z)-(z-b)*(c-x))/max(.01, math.hypot(x-a,z-b)*math.hypot(c-x,d-z)*math.hypot(c-a,d-b))
    # Approach from outside, clip the apex, then open up on exit.
    curve = [bend(p,i,9) for i in range(n)]
    shift = [max(-1.9,min(1.9, 155*(curve[i]-.62*(curve[i-18]+curve[(i+18)%n])))) for i in range(n)]
    for _ in range(4):
        shift = [sum(shift[(i+j)%n] for j in range(-5,6))/11 for i in range(n)]
    pts, banks = [], []
    for i,(x,y,z) in enumerate(p):
        a,_,b = p[i-2]
        c,_,d = p[(i+2)%n]
        off = shift[i]/max(.01,math.hypot(c-a,d-b))
        x,z = x-(d-b)*off,z+(c-a)*off
        span = spans[i]
        center = surface(span,x,z)
        pts.append(center)
        norm = max(.01,math.hypot(c-a,d-b))
        ux,uz = -(d-b)/norm,(c-a)/norm
        banks.append((surface(span,x+ux,z+uz)[1]-surface(span,x-ux,z-uz)[1])*.5)
    grip = 15.0 if name.startswith("arctic") else 18.5 if name.startswith("canyon") else 17.0
    limits = [min(69.,math.sqrt(grip/max(.0001,abs(bend(pts,i,9)),.88*abs(bend(pts,i,5))))) for i in range(n)]
    def envelope(step):
        speed = limits.copy()
        for k in range(n*2):
            i = (-step*k)%n
            j = (i+step)%n
            length = math.dist(pts[i],pts[j])
            speed[i] = min(speed[i],math.sqrt(speed[j]**2 + 2*9.5*length + 19.62*(pts[j][1]-pts[i][1])))
        return speed
    return list(zip(pts,envelope(1),envelope(-1),banks))


def build(game):
    tracks = game / "Main_release/tracks"
    paths = sorted(f for f in tracks.glob("*/*") if f.name.lower() == f.parent.name.lower()+"_master_gfx_xdata.sbf")
    if len(paths) != 24:
        raise ValueError("Expected all 24 tracks")
    out = bytearray(b"SRL2")
    for path in paths:
        name = path.parent.name.lower()
        points = plan(*road(sections(path)),name)
        out.extend(struct.pack("<16sI",name.encode(),len(points)))
        for xyz,fwd,rev,bank in points:
            assert all(math.isfinite(x) for x in (*xyz,fwd,rev,bank)) and min(fwd,rev)>0
            out.extend(struct.pack("<6f",*xyz,fwd,rev,bank))
        print(name,len(points),round(min(p[1] for p in points)*3.6),"km/h")
    tmp = game/"revo-line.tmp"
    tmp.write_bytes(out)
    os.replace(tmp,game/"revo-line.bin")


if __name__ == "__main__":
    build(Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parent/"game")

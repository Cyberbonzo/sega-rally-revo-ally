"""Generate driving guides from the player's own route splines. No game data included."""
import math
import os
from pathlib import Path
import struct
import sys
import zlib


def route(path):
    raw = path.read_bytes()
    d = zlib.decompress(raw[8:]) if raw[:4] == b"SBZ1" else raw
    def u(i):
        return struct.unpack_from("<I", d, i)[0]
    for k in range(u(20)):
        h = u(28 + k*8)
        ext = h + 20 + u(h+16)*4
        b = ext + 4 + u(ext)*4
        if d[b:b+8] != struct.pack("<II", 1, 1) or u(b+20) != 32:
            continue
        n, offset = u(b+24), u(b+28)
        if not 500 < n < 4096 or offset + 12*n > u(h+8):
            continue
        pts = [struct.unpack_from("<fff", d, b+offset+i*12) for i in range(n)]
        if math.dist(pts[0], pts[-1]) < .1 and all(0 < math.dist(p,q) < 2.1 for p,q in zip(pts,pts[1:])):
            # Some authored splines briefly retrace a straight segment.
            turns = []
            for i in range(1,n-1):
                if sum((b-a)*(c-b) for a,b,c in zip(*pts[i-1:i+2])) < 0:
                    turns.append(i)
            if turns:
                if len(turns)!=2:
                    raise ValueError(f"Unexpected direction changes in {path}")
                a,b = turns
                right = b+1
                while right+1<n and math.dist(pts[a],pts[right+1])<math.dist(pts[a],pts[right]):
                    right+=1
                if math.dist(pts[a],pts[right])>1.5:
                    raise ValueError(f"Ambiguous crossover in {path}")
                pts = pts[:a+1]+pts[right+1:]
            lengths=[0.]
            for a,b in zip(pts,pts[1:]):
                lengths.append(lengths[-1]+math.dist(a,b))
            samples=round(lengths[-1]/4)*2
            result=[]
            j=0
            for i in range(samples):
                s=lengths[-1]*i/samples
                while lengths[j+1]<s:
                    j+=1
                t=(s-lengths[j])/(lengths[j+1]-lengths[j])
                result.append(tuple(a+t*(b-a) for a,b in zip(pts[j],pts[j+1])))
            return result
    raise ValueError(f"Unrecognized route in {path}")


def plan(p, name):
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
    pts = []
    for i,(x,y,z) in enumerate(p):
        a,_,b = p[i-2]
        c,_,d = p[(i+2)%n]
        off = shift[i]/max(.01,math.hypot(c-a,d-b))
        pts.append((x-(d-b)*off,y,z+(c-a)*off))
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
    return list(zip(pts,envelope(1),envelope(-1)))


def build(game):
    tracks = game / "Main_release/tracks"
    paths = sorted(f for f in tracks.glob("*/*") if f.name.lower().endswith("_master_xdata.sbf"))
    if len(paths) != 24:
        raise ValueError("Expected all 24 tracks")
    out = bytearray(b"SRL1")
    for path in paths:
        name = path.parent.name.lower()
        points = plan(route(path),name)
        out.extend(struct.pack("<16sI",name.encode(),len(points)))
        for xyz,fwd,rev in points:
            assert all(math.isfinite(x) for x in (*xyz,fwd,rev)) and min(fwd,rev)>0
            out.extend(struct.pack("<5f",*xyz,fwd,rev))
        print(name,len(points),round(min(p[1] for p in points)*3.6),"km/h")
    tmp = game/"revo-line.tmp"
    tmp.write_bytes(out)
    os.replace(tmp,game/"revo-line.bin")


if __name__ == "__main__":
    build(Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parent/"game")

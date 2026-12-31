"""Reads recorded people (.bvh), and finds the strides in a recording that join up with themselves best:

    python3 strides.py FILE.bvh START STOP [shortest longest, in seconds]
"""
import sys
import numpy as np

def read(path):
    names, parents, offsets, channels, stack, lines = [], [], [], [], [], open(path).read().split("\n")
    i = 0
    while not lines[i].startswith("MOTION"):
        w = lines[i].split()
        if w and w[0] in ("ROOT", "JOINT"):
            names.append(w[1]); parents.append(stack[-1] if stack else -1)
        elif w and w[0] == "End":
            names.append(names[stack[-1]] + "End"); parents.append(stack[-1]); channels.append([])
        elif w and w[0] == "{": stack.append(len(names) - 1)
        elif w and w[0] == "}": stack.pop()
        elif w and w[0] == "OFFSET": offsets.append([float(x) for x in w[1:4]])
        elif w and w[0] == "CHANNELS": channels.append(w[2:])
        i += 1
    seconds = float(lines[i + 2].split()[-1])
    return names, parents, np.array(offsets), channels, seconds, np.array([[float(x) for x in l.split()] for l in lines[i + 3:] if l.strip()])

def about(axis, degrees):
    a = np.radians(degrees); c, s, o, z = np.cos(a), np.sin(a), np.ones_like(a), np.zeros_like(a)
    rows = {"X": [[o, z, z], [z, c, -s], [z, s, c]], "Y": [[c, z, s], [z, o, z], [-s, z, c]], "Z": [[c, -s, z], [s, c, z], [z, z, o]]}[axis]
    return np.moveaxis(np.array(rows), 2, 0)

def solve(path):
    names, parents, offsets, channels, seconds, data = read(path)
    many = len(data); turns = np.zeros((many, len(names), 3, 3)); places = np.zeros((many, len(names), 3)); at = 0
    for j, name in enumerate(names):
        own = np.repeat(np.eye(3)[None], many, 0); moved = np.repeat(offsets[j][None], many, 0)
        for c in channels[j]:
            if c.endswith("position"): moved[:, "XYZ".index(c[0])] = data[:, at] + offsets[j]["XYZ".index(c[0])]
            else: own = own @ about(c[0], data[:, at])
            at += 1
        if parents[j] < 0: turns[:, j], places[:, j] = own, moved
        else:
            up = parents[j]
            turns[:, j] = turns[:, up] @ own
            places[:, j] = places[:, up] + (turns[:, up] @ moved[..., None])[..., 0]
    return names, parents, offsets, seconds, turns, places

def heading(n, X):
    """Where the hips point to on the ground, in radians, without the to and fro of the steps."""
    across = X[:, n["LeftHip"]] - X[:, n["RightHip"]]
    head = np.unwrap(np.arctan2(across[:, 0], across[:, 2]))
    return np.convolve(np.pad(head, 60, mode="edge"), np.ones(121) / 121, "valid")

if __name__ == "__main__":
    path, start, stop = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    low, high = (float(x) for x in sys.argv[4:6]) if len(sys.argv) > 5 else (0.8, 1.4)
    names, parents, offsets, dt, R, X = solve(path)
    R, X = R[start:stop], X[start:stop]
    n = {name: i for i, name in enumerate(names)}
    hips = X[:, n["Hips"]]
    smooth = heading(n, X)
    # What is seen from the hips, turned so that the way ahead is always the same.
    turn = about("Y", np.degrees(-smooth)); seen = np.einsum("tij,tkj->tki", turn, X - hips[:, None] * [1, 0, 1])
    speed = np.linalg.norm(np.gradient(hips[:, [0, 2]], axis=0), axis=1) / dt / 100
    best = []
    for a in range(60, len(X) - int(high / dt) - 60, 2):
        for period in range(int(low / dt), int(high / dt)):
            b = a + period
            if abs(smooth[b] - smooth[a]) > 0.12: continue
            gap = np.abs(seen[b] - seen[a]).max() + 4 * np.abs((seen[b + 1] - seen[b - 1]) - (seen[a + 1] - seen[a - 1])).max()
            best.append((gap, a, b))
    best.sort()
    print(path.split("/")[-1], "typical speed", np.round(np.percentile(speed, [10, 50, 90]), 2), "hip height", hips[:, 1].mean().round(1))
    for gap, a, b in best[:6]:
        way = np.linalg.norm(hips[b, [0, 2]] - hips[a, [0, 2]]) / 100
        print(f"  gap {gap:5.2f} cm  frames {a + start}..{b + start}  {(b - a) * dt:.2f} s  {way:.2f} m  {way / ((b - a) * dt):.2f} m/s")

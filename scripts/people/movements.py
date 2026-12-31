"""How our people move. They stand, walk and run as a recorded person does (100STYLE by Ian Mason and others, CC BY 4.0, doi.org/10.5281/zenodo.8127870);
greeting, jumping and landing are made by eye on top of how that person stands.

A stance is a turn for each bone about the person's own axes (x to the left, y to the back, z up), each on top of its parent's, and where the hips are."""
import math

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

from bones import way_of
from strides import heading, solve

A_SECOND = 30
MIXED = 12  # frames over which the end of a recorded round goes over into its beginning
# File, first frame, frame after the last, does a foot stand on the ground all the time.
RECORDED = {"idle": ("Neutral_ID.bvh", 867, 1073, True), "walk": ("Neutral_FW.bvh", 535, 613, True), "run": ("Neutral_FR.bvh", 487, 534, False)}
FOLLOWS = {"hips": "Hips", "spine": "Chest", "back": "Chest3", "chest": "Chest4", "neck": "Neck", "head": "Head"}
for side, their in (("left", "Left"), ("right", "Right")):
    FOLLOWS |= {f"{side} {ours}": their + theirs for ours, theirs in (("shoulder", "Collar"), ("arm", "Shoulder"), ("forearm", "Elbow"), ("hand", "Wrist"), ("thigh", "Hip"), ("shin", "Knee"), ("foot", "Ankle"), ("toes", "Toe"))}
HEAD_UP = {"neck": -7, "head": -13}  # degrees: whoever was recorded looked at the floor
OURS = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)  # theirs: x to the left, y up, z ahead


def quat(matrix):
    return Matrix(matrix.tolist()).to_quaternion()


class Mover:
    def __init__(self, rig, soles):
        """`soles`: for "left" and "right" the places of heel, ball and tip of the toes under the shoe, at rest."""
        self.rig, self.bones = rig, rig.pose.bones
        self.parents = {bone.name: bone.parent.name if bone.parent else None for bone in self.bones}
        self.order = [bone.name for bone in rig.data.bones]
        self.soles = soles
        self.turns, self.hips = {}, Vector()
        self.leg = sum((rig.data.bones[f"left {a}"].head_local - rig.data.bones[f"left {b}"].head_local).length for a, b in (("thigh", "shin"), ("shin", "foot")))

    # --- One stance ---

    def turn(self, name, axis, degrees):
        self.turns[name] = Quaternion({"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[axis], math.radians(degrees)) @ self.turns[name]

    def twist(self, name, degrees):
        """About its own length."""
        self.turns[name] = self.turns[name] @ Quaternion(way_of(self.rig.data.bones[name]), math.radians(degrees))

    def bend_elbow(self, side, degrees):
        along = way_of(self.rig.data.bones[f"{side} forearm"])
        self.turns[f"{side} forearm"] = Quaternion(Vector((-along.z, 0, along.x)).normalized(), math.radians(-degrees)) @ self.turns[f"{side} forearm"]

    def bend_leg(self, side, hip, knee, ankle):
        self.turn(f"{side} thigh", "x", -hip)
        self.turn(f"{side} shin", "x", knee)
        self.turn(f"{side} foot", "x", -ankle)

    def from_whole(self, whole):
        """From turns that are not on top of the parent's."""
        self.turns = {name: (whole[self.parents[name]].inverted() if self.parents[name] else Quaternion()) @ whole[name] for name in self.order}

    def put(self):
        for bone in self.bones:
            rest = bone.bone.matrix_local.to_quaternion()
            bone.rotation_quaternion = rest.inverted() @ self.turns[bone.name] @ rest
            bone.location = rest.inverted() @ self.hips if bone.name == "hips" else Vector()
        bpy.context.view_layer.update()

    def lowest(self):
        self.put()
        points = []
        for side, (heel, ball, tip) in self.soles.items():
            for name, at in ((f"{side} foot", heel), (f"{side} foot", ball), (f"{side} toes", tip)):
                points.append((self.bones[name].matrix @ self.bones[name].bone.matrix_local.inverted() @ at).z)
        return min(points)

    # --- Recorded ---

    def fitted(self, names, parents, offsets):
        """For each bone the turn from how ours is at rest to how theirs is."""
        n = {name: i for i, name in enumerate(names)}
        fits = {}
        for ours, theirs in FOLLOWS.items():
            limb = any(ours.endswith(part) for part in (" arm", "forearm", "thigh", "shin", "hand", "foot"))
            child = next((i for i, parent in enumerate(parents) if parent == n[theirs]), None)
            if not limb or child is None:
                fits[ours] = Quaternion()
                continue
            bone = self.rig.data.bones[ours]
            ends = next((one.head_local for one in bone.children), bone.tail_local)
            a, b = (ends - bone.head_local).normalized(), Vector((OURS @ offsets[child]).tolist()).normalized()
            if ours.endswith("foot"):  # flat in both: only where it points to
                a, b = Vector((a.x, a.y, 0)).normalized(), Vector((b.x, b.y, 0)).normalized()
            fits[ours] = a.rotation_difference(b)
        return fits

    def recorded(self, folder, name):
        """Returns the round as a list of (turns, hips), and how fast the ground goes by, in metres a second."""
        file, first, last, stands = RECORDED[name]
        names, parents, offsets, dt, R, X = solve(f"{folder}/{file}")
        n = {one: i for i, one in enumerate(names)}
        ways = heading(n, X)
        fits = self.fitted(names, parents, offsets)
        scale = self.leg / np.linalg.norm(offsets[[n["LeftKnee"], n["LeftAnkle"]]], axis=1).sum()
        count = last - first
        way = (X[last, n["Hips"]] - X[first, n["Hips"]]) * (1, 0, 1)
        mean = X[first:last, n["Hips"]].mean(axis=0) - way * 0.5
        frames = []
        for frame in range(first, last + MIXED):
            c, s = math.cos(ways[frame]), math.sin(ways[frame])
            ahead = OURS @ self.facing(c, s)
            whole = {ours: quat(ahead @ R[frame, n[theirs]] @ OURS.T) @ fits[ours] for ours, theirs in FOLLOWS.items()}
            for bone, degrees in HEAD_UP.items():
                whole[bone] = Quaternion((1, 0, 0), math.radians(degrees)) @ whole[bone]
            gone = way * (frame - first) / count
            place = ahead @ (X[frame, n["Hips"]] - mean - gone) * scale
            frames.append((whole, Vector(place.tolist())))
        made = []
        for i in range(count):
            whole, hips = frames[i]
            if i < MIXED:
                share = (1 - math.cos(math.pi * (i + 0.5) / MIXED)) / 2
                before = frames[i + count]
                whole = {bone: before[0][bone].slerp(whole[bone], share) for bone in whole}
                hips = before[1].lerp(hips, share)
            made.append((whole, hips))
        start = self.left_stands(n, X[first:last], way) if name != "idle" else 0
        made = made[start:] + made[:start]
        return self.grounded(made, stands), np.linalg.norm(way) * scale / (count * dt), count * dt

    @staticmethod
    def left_stands(n, X, way):
        """The frame in which the left foot goes back right below the hips. Each round starts there: walking and running can only be mixed, at the speeds
        between them, if both have the same foot on the ground at the same time."""
        ahead = (X[:, n["LeftAnkle"]] - X[:, n["Hips"]]) @ (way / np.linalg.norm(way))
        return next(i for i in range(len(ahead)) if ahead[i - 1] > 0 >= ahead[i])

    @staticmethod
    def facing(c, s):
        """Turns their hips' way on the ground to straight ahead. The heading is that of the line from the right hip to the left one."""
        return np.array([[s, 0, c], [0, 1, 0], [-c, 0, s]], float)

    def grounded(self, frames, stands):
        """Toes stay flat while the heel lifts, and the lowest sole touches the ground."""
        above, stances = [], []
        for whole, hips in frames:
            self.from_whole(whole), setattr(self, "hips", hips)
            self.put()
            for side in self.soles:
                foot, toes = self.bones[f"{side} foot"], f"{side} toes"
                ball = foot.matrix @ foot.bone.matrix_local.inverted() @ self.soles[side][1]
                heel = foot.matrix @ foot.bone.matrix_local.inverted() @ self.soles[side][0]
                if heel.z > ball.z:
                    level = whole[f"{side} foot"].to_matrix() @ Vector((0, -1, 0))
                    flat = Quaternion((0, 0, 1), math.atan2(level.x, -level.y))
                    whole[toes] = whole[f"{side} foot"].slerp(flat, 0.8 * min(1.0, max(0.0, (0.10 - (ball.z - min(ball.z, self.lowest()))) / 0.06)))
            self.from_whole(whole)
            above.append(self.lowest())
            stances.append((dict(self.turns), hips.copy()))
        above = np.array(above)
        if stands:
            near = np.exp(-0.5 * (np.arange(-4, 5) / 1.5) ** 2)
            lift = np.convolve(np.concatenate((above[-4:], above, above[:4])), near / near.sum(), "valid")
        else:
            lift = np.full(len(above), np.percentile(above, 8))
        return [(turns, hips - Vector((0, 0, float(up)))) for (turns, hips), up in zip(stances, lift)]

    # --- By eye ---

    def made(self, stands, name, t):
        turns, hips = stands[int(t * len(stands)) % len(stands)] if name == "wave" else stands[0]
        self.turns, self.hips = dict(turns), hips.copy()
        if name == "wave":
            self.turn("right shoulder", "y", 12), self.turn("right arm", "y", 112), self.turn("right arm", "x", -14)
            self.twist("right forearm", 85)  # the palm to the front
            self.turn("right forearm", "y", 46 + 20 * math.sin(2 * math.pi * 3 * t))
            self.turn("right hand", "y", 8 * math.sin(2 * math.pi * 3 * t - 0.8)), self.turn("head", "z", -8)
            return
        points = {"jump": (((0, 0.12), (0.25, 0.15), (0.55, 0.62), (1, 0.22)), ((0, 0.2), (0.3, 1), (0.6, 0.8), (1, 0.45)), ((0, 1), (0.4, 0.6), (1, 0.25))),
                  "land": (((0, 0.25), (0.28, 0.85), (0.6, 0.45), (1, 0.04)), ((0, 0.4), (0.3, -0.25), (1, 0)), ((0, 0), (1, 0)))}[name]
        crouch, arms, down = (through(line, t) for line in points)
        for side, more in (("left", 1), ("right", 0.72)):
            self.bend_leg(side, 60 * crouch * more, 92 * crouch * more, 28 * crouch * more - 32 * down)
            self.turn(f"{side} arm", "x", -62 * arms * (1 if side == "right" else 0.8))
            self.bend_elbow(side, 10 + 30 * abs(arms))
        self.turn("hips", "x", 20 * crouch), self.turn("spine", "x", 10 * crouch), self.turn("neck", "x", -16 * crouch)
        self.hips.z -= self.lowest()

    # --- Into Blender ---

    def record(self, name, seconds, at, goes_round):
        action = bpy.data.actions.new(name)
        action.use_fake_user = True
        self.rig.animation_data_create()
        self.rig.animation_data.action = action
        frames, last = round(seconds * A_SECOND), {}
        for frame in range(frames + 1):
            at(0.0 if goes_round and frame == frames else frame / frames)
            self.put()
            for bone in self.bones:
                if bone.name in last and last[bone.name].dot(bone.rotation_quaternion) < 0:
                    bone.rotation_quaternion.negate()
                last[bone.name] = bone.rotation_quaternion.copy()
                bone.keyframe_insert("rotation_quaternion", frame=frame)
            self.bones["hips"].keyframe_insert("location", frame=frame)

    def play(self, stances, t):
        """Between two frames of a round."""
        at = t * len(stances)
        (a, x), (b, y) = stances[int(at) % len(stances)], stances[(int(at) + 1) % len(stances)]
        self.turns = {name: a[name].slerp(b[name], at % 1) for name in a}
        self.hips = x.lerp(y, at % 1)

    def record_all(self, folder):
        stands = None
        for name in RECORDED:
            stances, speed, seconds = self.recorded(folder, name)
            stands = stands or stances
            print(f"MOVES {self.rig.name}: {name} {seconds:.2f} s, {speed:.3f} m/s")
            self.record(name, seconds, lambda t, all=stances: self.play(all, t), True)
        for name, seconds, goes_round in (("wave", 4.0, True), ("jump", 0.7, False), ("land", 0.5, False)):
            self.record(name, seconds, lambda t, what=name: self.made(stands, what, t), goes_round)


def through(points, t):
    """From the first to the last (when, value), at rest at each."""
    for (t0, v0), (t1, v1) in zip(points, points[1:]):
        if t <= t1:
            u = (t - t0) / (t1 - t0)
            return v0 + (v1 - v0) * u * u * (3 - 2 * u)
    return points[-1][1]

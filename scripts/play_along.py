#!/usr/bin/env python3
"""A pretend player who does things: gets into a car, drives it, gets out, buys something, takes a lift.
For scripts/e2e.sh, on a throwaway server where the player is an operator, so that it can jump about with /tp.

Usage: play_along.py PORT NAME BUTTON_X BUTTON_Y BUTTON_Z LANDING_X LANDING_Y LANDING_Z
Ends with 0 only if everything worked. Packet numbers are those of Minecraft 26.3, see log_in.py.
"""
import io
import math
import queue
import struct
import sys
import threading
import time

from log_in import log_in, text, varint

INTERACTION, BLOCK_DISPLAY, VILLAGER = 70, 15, 143
FORWARD, BACK, LEFT, RIGHT, JUMP, CROUCH = 1, 2, 4, 8, 16, 32


class Player:
    def __init__(self, port, name):
        self.link = log_in(port, name, sight=8)
        self.entities = {}  # id: [type, x, y, z]
        self.me = None
        self.seat = None
        self.place = None
        self.screen = None
        self.words = []
        self.link.send(44)
        self.sequence = 0
        self.mail = queue.Queue()
        threading.Thread(target=self.listen, daemon=True).start()

    def listen(self):
        try:
            while True:
                self.mail.put(self.link.receive())
        except (OSError, ValueError) as error:
            self.mail.put((32, repr(error).encode()))

    def number(self, body):
        return self.link.read_varint(body)

    def hear(self, number, payload):
        body = io.BytesIO(payload)
        if number == 32:
            raise ConnectionError(f"thrown out: {payload!r}")
        if number == 50:  # the world, with our own number first
            self.me = struct.unpack(">i", body.read(4))[0]
        elif number == 45:
            self.link.send(28, payload)
        elif number == 62:
            self.link.send(45, payload)
        elif number == 73:
            teleport = self.number(body)
            place, look = body.read(24), body.read(24 + 8)[24:]
            self.place = list(struct.unpack(">ddd", place))
            self.link.send(0, varint(teleport) + place + look)
        elif number == 11:
            self.link.send(11, struct.pack(">f", 20))
        elif number == 1:
            entity = self.number(body)
            body.read(16)
            self.entities[entity] = [self.number(body), *struct.unpack(">ddd", body.read(24))]
        elif number == 78:
            for _ in range(self.number(body)):
                self.entities.pop(self.number(body), None)
        elif number == 35:
            entity = self.number(body)
            if self.number(body) == 0:
                place = struct.unpack(">ddd", body.read(24))
            else:
                for _ in range(self.number(body)):
                    place = struct.unpack(">ddd", body.read(24))
                    self.number(body)
            self.moved(entity, place)
        elif number == 128:
            self.moved(self.number(body), struct.unpack(">ddd", body.read(24)))
        elif number in (54, 55):
            entity = self.number(body)
            if entity in self.entities:
                step = struct.unpack(">hhh", body.read(6))
                self.moved(entity, [a + b / 4096 for a, b in zip(self.entities[entity][1:], step)])
        elif number == 109:
            carrier = self.number(body)
            riders = [self.number(body) for _ in range(self.number(body))]
            if self.me in riders:
                self.seat = carrier
            elif self.seat == carrier:
                self.seat = None
        elif number == 60:
            self.screen = self.number(body)
        elif number == 17:
            self.screen = None
        elif number in (89, 124, 116):
            self.words.append(payload.decode("utf-8", "replace"))

    def moved(self, entity, place):
        if entity in self.entities:
            self.entities[entity][1:] = place

    def wait(self, seconds, done=lambda: False):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if done():
                return True
            try:
                self.hear(*self.mail.get(timeout=0.02))
            except queue.Empty:
                pass
        return done()

    def heard(self, words):
        return any(words in one for one in self.words)

    def command(self, line):
        self.link.send(7, text(line))

    def go(self, x, y, z):
        self.command(f"tp @s {x:.2f} {y:.2f} {z:.2f}")
        self.wait(3, lambda: self.place and math.dist(self.place, (x, y, z)) < 1)

    def press(self, keys):
        self.link.send(43, bytes([keys]))

    def click(self, entity):
        self.link.send(26, varint(entity) + varint(0) + b"\0" + b"\0")

    def click_block(self, x, y, z, face):
        self.sequence += 1
        position = ((x & 0x3FFFFFF) << 38) | ((z & 0x3FFFFFF) << 12) | (y & 0xFFF)
        self.link.send(66, varint(0) + struct.pack(">Q", position) + varint(face) + struct.pack(">fff", 0.5, 0.5, 0.5) + b"\0\0" + varint(self.sequence))

    def choose(self, slot):
        self.link.send(18, varint(self.screen) + varint(0) + struct.pack(">hb", slot, 0) + varint(0) + varint(0) + b"\0")

    def near(self, kind, place, reach):
        found = [(math.dist(e[1:], place), number) for number, e in self.entities.items() if e[0] == kind]
        return [number for away, number in sorted(found) if away < reach]

    def at(self):
        return self.entities[self.seat][1:] if self.seat in self.entities else self.place


def drive(player):
    """Tries whatever stands about until something can be driven."""
    tried = []
    end = time.monotonic() + 120
    while time.monotonic() < end:
        home = player.place
        models = [n for n in player.near(BLOCK_DISPLAY, home, 70) if all(math.dist(player.entities[n][1:], t) > 3 for t in tried)]
        if not models:
            tried.clear()
            player.wait(2)
            continue
        there = list(player.entities[models[0]][1:])
        tried.append(there)
        player.go(there[0] + 2.2, there[1] + 0.3, there[2])
        player.wait(0.8, lambda: player.near(INTERACTION, player.place, 5))
        handles = player.near(INTERACTION, player.place, 5)
        if not handles:
            continue
        player.words.clear()
        player.click(handles[0])
        if not player.wait(1.5, lambda: player.seat is not None):
            continue
        player.wait(0.5)
        if not player.heard("You drive"):
            player.press(CROUCH)  # a lift with somebody else; not now
            player.wait(6, lambda: player.seat is None)
            player.press(0)
            continue
        kind = next(one for one in player.words if "You drive" in one)
        print("in:", kind[kind.index("You drive"):].split(".")[0])
        start = player.at()
        way, before, stuck, turn, longest = 0.0, start, 0, LEFT, 0.0
        until = time.monotonic() + 60
        while way < 60 and time.monotonic() < until:
            player.press(FORWARD if stuck < 3 else BACK | turn)
            player.wait(0.25)
            now = player.at()
            step = math.dist(now, before)
            way, before, longest = way + step, now, max(longest, step)
            stuck = stuck + 1 if step < 0.2 and stuck < 3 else stuck + 1 if 3 <= stuck < 9 else 0
            if stuck == 9:
                turn = LEFT + RIGHT - turn
        print(f"drove {way:.0f} blocks, {math.dist(player.at(), start):.0f} from where it began; at most {longest / 0.25:.0f} blocks a second")
        player.press(JUMP)
        player.wait(2.5)
        player.press(CROUCH)
        out = player.wait(4, lambda: player.seat is None)
        player.press(0)
        player.wait(0.5)
        if way < 50:
            player.go(*start)
            continue
        assert out, "could not get out"
        print("got out")
        return True
    return False


def buy(player):
    for villager in player.near(VILLAGER, player.place, 120):
        if villager not in player.entities:
            continue
        _, x, y, z = player.entities[villager]
        player.go(x + 1, y + 0.2, z)
        player.words.clear()
        player.screen = None
        player.click(villager)
        if not player.wait(1.5, lambda: player.screen is not None):
            continue
        player.choose(0)
        if player.wait(3, lambda: player.heard("You have")):
            line = next(one for one in player.words if "You have" in one)
            print("bought:", "".join(c for c in line if c.isprintable()).strip())
            return True
    return False


def ride_lift(player, button, landing):
    player.go(*landing)
    player.wait(3)
    player.screen = None
    player.click_block(*button, 3)
    assert player.wait(5, lambda: player.screen is not None), "the button brings no menu"
    player.choose(3)
    assert player.wait(4, lambda: player.seat is not None), "the lift did not take the player"
    highest = 0
    before = player.at()[1]
    end = time.monotonic() + 30
    while player.seat is not None and time.monotonic() < end:
        player.wait(0.1)
        if player.seat is not None:
            highest = max(highest, abs(player.at()[1] - before))
            before = player.at()[1]
    assert player.seat is None, "the lift never let the player out"
    player.wait(1)
    print(f"the lift went from {landing[1]:.0f} to {player.place[1]:.1f}, at most {highest:.1f} blocks in a tenth of a second")
    return player.place[1] > landing[1] + 8


if __name__ == "__main__":
    player = Player(int(sys.argv[1]), sys.argv[2])
    numbers = [float(word) for word in sys.argv[3:9]]
    player.wait(20, lambda: player.heard("Welcome!"))
    print("greeted" if player.heard("Welcome!") else "NOT greeted")
    player.wait(12)
    done = {"lift": ride_lift(player, [int(n) for n in numbers[:3]], numbers[3:])}
    player.go(numbers[3], numbers[4], numbers[5])
    player.wait(3)
    done["buy"] = buy(player)
    done["drive"] = drive(player)
    print(done)
    sys.exit(0 if all(done.values()) else 1)

#!/usr/bin/env python3
"""Logs in to a throwaway server that has online-mode off, like a player would, then leaves. For scripts/e2e.sh.

Usage: log_in.py PORT NAME. Packet numbers are those of Minecraft 26.3; the server's own report lists them:
java -DbundlerMainClass=net.minecraft.data.Main -jar server.jar --reports
"""
import io
import json
import socket
import struct
import sys
import time
import uuid
import zlib


def varint(value):
    out = b""
    while True:
        byte, value = value & 0x7F, value >> 7
        out += bytes([byte | (0x80 if value else 0)])
        if not value:
            return out


def text(value):
    return varint(len(value.encode())) + value.encode()


class Connection:
    def __init__(self, port):
        self.socket = socket.create_connection(("127.0.0.1", port), timeout=20)
        self.stream = self.socket.makefile("rb")
        self.port = port
        self.compressed = False

    def send(self, number, payload=b""):
        body = varint(number) + payload
        if self.compressed:
            body = varint(0) + body  # 0: this one is not compressed
        self.socket.sendall(varint(len(body)) + body)

    def read_varint(self, stream):
        value = shift = 0
        while True:
            byte = stream.read(1)
            if not byte:
                raise ConnectionError("the server closed the connection")
            value |= (byte[0] & 0x7F) << shift
            shift += 7
            if not byte[0] & 0x80:
                return value

    def receive(self):
        """Returns the packet's number and the rest of it."""
        body = io.BytesIO(self.stream.read(self.read_varint(self.stream)))
        if self.compressed and self.read_varint(body):
            body = io.BytesIO(zlib.decompress(body.read()))
        return self.read_varint(body), body.read()

    def greet(self, version, next_state):
        self.send(0, varint(version) + text("127.0.0.1") + struct.pack(">H", self.port) + varint(next_state))


def protocol_version(port):
    status = Connection(port)
    status.greet(0, 1)
    status.send(0)
    _, answer = status.receive()
    return json.loads(answer[answer.index(b"{"):])["version"]["protocol"]


def log_in(port, name):
    player = Connection(port)
    player.greet(protocol_version(port), 2)
    player.send(0, text(name) + uuid.uuid3(uuid.NAMESPACE_DNS, name).bytes)
    while True:  # the login phase
        number, payload = player.receive()
        if number == 0:
            raise ConnectionError(f"refused: {payload!r}")
        if number == 3:
            player.compressed = True
        if number == 2:
            break
    player.send(3)
    # Language, view distance, chat, colours, skin parts, right hand, no filter, listed, all particles.
    player.send(0, text("en_us") + bytes([2]) + varint(0) + bytes([1, 127]) + varint(1) + bytes([0, 1]) + varint(0))
    while True:  # the configuration phase
        number, payload = player.receive()
        if number == 2:
            raise ConnectionError(f"refused: {payload!r}")
        if number == 15:
            player.send(7, varint(0))  # no packs known, so the server sends everything
        elif number == 4:
            player.send(4, payload)
        elif number == 5:
            player.send(5, payload)
        elif number == 20:
            player.send(9)
        elif number == 3:
            player.send(3)
            break
    time.sleep(8)  # stay long enough for even a busy server to place the player in the world


if __name__ == "__main__":
    log_in(int(sys.argv[1]), sys.argv[2])

#!/usr/bin/env python3
"""Gets something from your own console: receive.py CONSOLE-ADDRESS for the image of the running game, and with --log for Chancla's log.

With --log it sends out/Chancla-log.elf, and saves the log of now and the one before in logs/. Without it
it sends out/Chancla-dump.elf to the console's ELF loader and saves what comes back in dumps/. It reads only: nothing changes
in the game or on the console's disk. The file is part of the game, so keep it to yourself.
"""
import argparse
import hashlib
import os
import secrets
import socket
import struct
import sys
import time
from pathlib import Path

MARK, HEAD, RANGE, TAIL = b"CHANCLA-DUMP-TO:", struct.Struct("<8s16s16sQII"), struct.Struct("<QQII"), struct.Struct("<Q32s")
root = Path(__file__).resolve().parent.parent


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument("console", help="the console's address in your network, such as 192.168.1.20")
    ask.add_argument("--port", type=int, default=9021, help="of the ELF loader")
    ask.add_argument("--log", action="store_true", help="Chancla's own log, not the game")
    ask.add_argument("--elf", type=Path)
    ask.add_argument("--to", type=Path, help="folder for the file")
    a = ask.parse_args()
    a.elf = a.elf or root / ("out/Chancla-log.elf" if a.log else "out/Chancla-dump.elf")
    a.to = a.to or root / ("logs" if a.log else "dumps")
    console = socket.gethostbyname(a.console)

    elf = a.elf.read_bytes()
    if elf.count(MARK) != 1:
        sys.exit(f"{a.elf} is not a tool that sends something back")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as way:  # sends nothing, only asks which way leads there
        way.connect((console, a.port))
        own = way.getsockname()[0]
    token = secrets.token_bytes(16)
    with socket.create_server((own, 0)) as server:
        at = elf.index(MARK) + len(MARK)
        target = socket.inet_aton(own) + struct.pack(">H", server.getsockname()[1]) + token
        with socket.create_connection((console, a.port), 10) as loader:
            loader.sendall(elf[:at] + target + elf[at + len(target):])
        print("sent. Waiting for the console")
        server.settimeout(60)
        while True:
            try:
                line, who = server.accept()
            except TimeoutError:
                sys.exit("nothing came back in 60 s. Is a firewall on this computer asking whether Python may take connections?")
            if who[0] == console:
                break
            line.close()
    line.settimeout(60)
    a.to.mkdir(parents=True, exist_ok=True)
    (save_log if a.log else save)(line, token, a.to)


def taker(line):
    def take(size):
        out = bytearray()
        while len(out) < size:
            piece = line.recv(min(size - len(out), 1 << 20))
            if not piece:
                sys.exit("it ended too early: see the message on the console. Nothing was saved")
            out += piece
        return bytes(out)
    return take


def save_log(line, token, folder):
    take = taker(line)
    if take(8) != b"CHANCLOG" or take(16) != token:
        sys.exit("this is not from our log tool")
    texts = [take(struct.unpack("<I", take(4))[0]) for _ in range(2)]
    for name, text in zip(("chancla.log", "chancla.old.log"), texts):
        if text:
            (folder / name).write_bytes(text)
            print(f"{folder / name}, {len(text.splitlines())} lines")
    if not any(texts):
        sys.exit("there is no log on the console yet")


def save(line, token, folder):
    total, take = hashlib.sha256(), taker(line)

    first = take(HEAD.size)
    magic, theirs, title, base, version, count = HEAD.unpack(first)
    if magic != b"CHANDUMP" or theirs != token or version != 1 or not 0 < count < 1000:
        sys.exit("this is not from our dump tool")
    second = take(RANGE.size * count)
    ranges = list(RANGE.iter_unpack(second))
    size = sum(end - start for start, end, _, _ in ranges)
    if size > 1 << 30:
        sys.exit("this is too large to be the game")
    total.update(first + second)
    part, done, start = folder / f"{os.getpid()}.part", 0, time.time()
    try:
        with part.open("wb") as out:
            out.write(first[:8] + bytes(16) + first[24:] + second)  # without the token
            while done < size:
                piece = take(min(size - done, 1 << 20))
                total.update(piece), out.write(piece)
                done += len(piece)
                print(f"\r{done >> 20} of {size >> 20} MB", end="", flush=True)
            unread, theirs = TAIL.unpack(take(TAIL.size))
            out.write(struct.pack("<Q", unread))
        total.update(struct.pack("<Q", unread))
        if total.digest() != theirs:
            sys.exit("\nthe checksum is wrong. Nothing was saved")
        code = base  # the parts of the code follow each other, and the data comes after them
        for low, high, protection, _ in ranges:
            if low == code and protection & 4:
                code = high
        name = folder / f"{title.rstrip(bytes(1)).decode()}-code-{code - base:x}.dump"
        part.replace(name)
    finally:
        part.unlink(missing_ok=True)
    print(f"\n{name}\n{size >> 20} MB in {count} ranges, at {base:#x}, {unread >> 10} KB could not be read, {time.time() - start:.0f} s\nchecksum good. SHA-256 of the file: {hashlib.sha256(name.read_bytes()).hexdigest()}")


main()

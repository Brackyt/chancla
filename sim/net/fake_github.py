#!/usr/bin/env python3
"""fake_github.py FOLDER: a pretended GitHub and a pretended loader of the console, only on this computer, for test-update.sh.
FOLDER has the certificates. Writes the two ports into FOLDER/ports when it is ready, and what the loader got into FOLDER/given."""
import socket
import ssl
import sys
import threading
import time
from pathlib import Path

folder = Path(sys.argv[1])
FILE = bytes((i * 7 + i // 251) % 256 for i in range(3_000_000))
ASSET = "https://release-assets.githubusercontent.com/github-production-release-asset/1/2?sp=r&sig=a%2Fb%3D&rscd=attachment%3B+filename%3DChancla.elf"


def head(status, *lines):
    return ("\r\n".join([f"HTTP/1.1 {status}", "Server: pretended", *lines]) + "\r\n\r\n").encode()


def whole(body, *lines):
    return head("200 OK", f"Content-Length: {len(body)}", *lines) + body


def answer(path, send, asked):
    if path == "/list":
        send(whole(b'{"name": "Chancla"}'))
    elif path == "/asked":  # what it was asked, back again
        send(whole(asked))
    elif path.startswith("/release"):
        send(head("302 Found", "Location: " + ASSET, "Content-Length: 0"))
    elif path.startswith("/github-production"):
        send(whole(FILE, "Content-Type: application/octet-stream", 'ETag: "0x8DE"'))
    elif path == "/pieces":
        send(head("200 OK", "Transfer-Encoding: chunked"))
        for at in range(0, len(FILE), 70_001):
            part = FILE[at:at + 70_001]
            send(f"{len(part):x};x=y\r\n".encode() + part + b"\r\n")
        send(b"0\r\n\r\n")
    elif path == "/pieces-cut":
        send(head("200 OK", "Transfer-Encoding: chunked") + b"100\r\nabc")
    elif path == "/pieces-wrong":
        send(head("200 OK", "Transfer-Encoding: chunked") + b"fffffffffffffff\r\nabc")
    elif path == "/no-length":
        send(head("200 OK") + FILE)
    elif path == "/cut":
        send(head("200 OK", f"Content-Length: {len(FILE)}") + FILE[:1_000_000])
    elif path == "/stalls":
        send(head("200 OK", f"Content-Length: {len(FILE)}") + FILE[:5000])
        time.sleep(4)
    elif path == "/large":
        send(head("200 OK", "Content-Length: 99999999") + FILE[:5000])
    elif path == "/endless":
        send(head("200 OK"))
        for _ in range(200):
            send(FILE[:100_000])
    elif path == "/wrong-length":
        send(head("200 OK", "Content-Length: -5"))
    elif path == "/circle":
        send(head("302 Found", "Location: /circle"))
    elif path == "/to-plain":
        send(head("302 Found", "Location: http://github.com/list"))
    elif path == "/endless-head":
        send(head("200 OK", *["X-Row: " + "y" * 200] * 400))
    elif path == "/not-http":
        send(b"SSH-2.0-pretended\r\n\r\n")
    elif path == "/login":  # as in a hotel
        send(head("511 Network Authentication Required", "Content-Length: 0"))
    else:
        send(head("404 Not Found", "Content-Length: 9") + b"Not Found")


def context(name, most=None):
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    c.load_cert_chain(folder / f"{name}.pem", folder / f"{name}.key")
    if most:
        c.maximum_version = most
    return c


ways = {"old.test": context("good", ssl.TLSVersion.TLSv1_2), "expired.test": context("expired"), "future.test": context("future"), "stranger.test": context("stranger"), "other.test": context("good"), "self.test": context("self")}
main = context("good")
main.sni_callback = lambda s, name, _: setattr(s, "context", ways.get(name, main))


def serve(line):
    try:
        with main.wrap_socket(line, server_side=True) as s:
            s.settimeout(10)
            asked = b""
            while b"\r\n\r\n" not in asked:
                part = s.recv(4096)
                if not part:
                    return
                asked += part
            path = asked.split()[1].decode()
            answer(path, s.sendall, asked)
            if "cut" not in path and path != "/stalls":
                s.unwrap()
    except OSError:
        pass


def loader(line, count=[0]):
    count[0] += 1
    got = b""
    line.settimeout(1)
    try:
        while part := line.recv(1 << 16):
            got += part
    except OSError:
        pass
    if got[:4] != b"\x7fELF":
        line.sendall(b"[elfldr.elf] Unknown payload format\n\r\0")
    else:
        (folder / "given").write_bytes(got)
        if b"SPEAKS" in got[:100]:
            line.sendall(b"hello\n")
    line.close()


def manager(line):
    """A pretended PS5 Payload Manager. It answers as PAYLOAD_API.md of the real one says."""
    line.settimeout(5)
    got = b""
    while b"\r\n\r\n" not in got:
        got += line.recv(4096) or b"\r\n\r\n"
    first, _, body = got.partition(b"\r\n\r\n")
    method, path = first.decode().split()[:2]
    length = int(next(r for r in first.decode().lower().split("\r\n") if r.startswith("content-length")).split(":")[1])
    how = (folder / "how").read_text() if (folder / "how").exists() else "good"
    status, text = "200 OK", '{"ok":true}'
    if path == "/list_payloads":
        text = (folder / "has").read_text() if (folder / "has").exists() else '{"items": [], "usb": []}'
    elif path == "/history_list":
        text = '{"history":[\n  "' + how + '",\n  "/data/pldmgr/payloads/local/chancla/Chancla.elf"\n]}\n'
    elif how == "old":
        status, text = "404 Not Found", "Not found"
    elif path == "/api/v1/info":
        text = '{"ok":true,"version":"0.6.7","api":1,"enabled":' + ("false" if how == "off" else "true") + "}"
    elif method == "POST" and b"X-PLDMGR-Request: 1" not in first:
        status = "403 Forbidden"
    elif path.startswith("/api/v1/update?slot=repo%2Fchancla%401a2b3c4d"):
        if how == "busy":
            status, text = "409 Conflict", '{"ok":false,"error":"busy","message":"Another install"}'
        else:
            text = '{"ok":true,"updated":true,"slot":"repo/chancla@1a2b3c4d","previous_version":"v1.1.0","version":"' + ("v1.1.0" if how == "behind" else "v1.3.0") + '"}'
    elif path.startswith("/manage:upload"):
        if how == "full":
            status, text, length = "500 Internal Server Error", "Failed", 0
        while len(body) < length:
            body += line.recv(1 << 16)
        (folder / "stored").write_bytes(path.encode() + b"\n" + body)
        text = "OK"
    line.sendall(f"HTTP/1.1 {status}\r\nConnection: close\r\nContent-Length: {len(text)}\r\n\r\n{text}".encode())
    line.close()


def names():
    """A name server as it can be: another name first, then the address. And some that are no use."""
    door = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    door.bind(("127.0.0.1", 0))

    def run():
        while True:
            text, who = door.recvfrom(1500)
            asked, at = text[12:], 0
            labels = []
            while asked[at]:
                labels.append(asked[at + 1:at + 1 + asked[at]].decode())
                at += 1 + asked[at]
            name, question = ".".join(labels), asked[:at + 5]
            start = text[:2] + b"\x81\x80\0\1\0\2\0\0\0\0" + question
            other = b"\xc0\x0c\0\5\0\1\0\0\0\x3c\0\6\3abc\xc0\x0c"
            good = start + other + b"\3abc\xc0\x0c\0\1\0\1\0\0\0\x3c\0\4" + bytes([140, 82, 121, 4])
            if name == "github.com":
                door.sendto(b"\0\0" + good[2:], who)  # somebody else's
                door.sendto(good, who)
            elif name == "cut.test":
                door.sendto(good[:-3], who)
            elif name == "loop.test":
                door.sendto(start[:-len(question)] + b"\x3f" * 40, who)
            elif name == "none.test":
                door.sendto(text[:2] + b"\x81\x83\0\1\0\0\0\0\0\0" + question, who)
    threading.Thread(target=run, daemon=True).start()
    return door.getsockname()[1]


def listen(what):
    door = socket.create_server(("127.0.0.1", 0))

    def run():
        while True:
            threading.Thread(target=what, args=(door.accept()[0],), daemon=True).start()
    threading.Thread(target=run, daemon=True).start()
    return door.getsockname()[1]


ports = f"{listen(serve)} {listen(loader)} {listen(manager)} {names()}\n"
(folder / "ports.new").write_text(ports)
(folder / "ports.new").rename(folder / "ports")
time.sleep(float(sys.argv[2]) if len(sys.argv) > 2 else 90)

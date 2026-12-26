#!/usr/bin/env python3
"""mqttbroker.py - the local MQTT broker mqttxt's engine tests talk to.

A small MQTT 3.1.1 broker and a small client, in Python's standard library
only. The broker listens on 127.0.0.1 and nowhere else: nothing the tests do
can reach a broker that belongs to anyone, or a device.

Why not Mosquitto alone? The tests run against Mosquitto too, where it is
installed (tools/run-engine-tests.py), and that is what says mqttxt talks to
a real broker. But a real broker behaves. This one can be told to misbehave,
which is where a client's faults are: a listener takes a MODE, and each mode
is one way a broker or a network goes wrong.

    ok          a broker that behaves
    silent      takes the connection and never says a word
    refuse:N    answers CONNECT with the CONNACK return code N (1 to 5)
    closing     closes instead of answering CONNECT
    garbage     answers CONNECT with bytes that are not MQTT
    fragment    behaves, but sends every byte in a segment of its own
    noping      behaves, but never answers a PINGREQ
    late        behaves, but takes its time over a CONNACK and a PINGRESP, and
                over hanging up on a client it hears nothing from
    late-tls:N  behaves, but waits N seconds before it starts TLS
    qos1        behaves, but does not do QoS 2: it grants 1 for it, and takes
                a message sent at 2 as one sent at 1, as RabbitMQ does
    inject      behaves, and takes orders on some topics (below)
    ws-404      (WebSocket listeners) answers the upgrade with 404
    ws-badaccept    answers with the wrong Sec-WebSocket-Accept
    ws-noprotocol   answers without Sec-WebSocket-Protocol
    ws-wrongprotocol  answers with a protocol nobody asked for
    ws-text     sends a text frame after CONNACK
    ws-pieces   sends every packet as fragmented frames, a ping between

A listener in mode "inject" obeys what a client publishes to these topics,
so a test can make ONE connection go wrong at the moment it chooses:

    $test/inject   the payload is sent back to that client, as it is
    $test/drop     the connection is cut, with no goodbye
    $test/mute     from now on nothing is sent to that connection at all,
                   and the broker does not end it by itself either
    $test/sleep    nothing is read for as many milliseconds as the payload
                   says, so what the client sends meanwhile has to wait
    $test/cut      the beginning of the next packet is read, then nothing
                   for as many milliseconds as the payload says, and then
                   the connection is cut: a large packet is cut off while
                   its client is still writing it
    $test/wsclose  (WebSocket) the server closes, with the payload as the
                   close frame's body

Everything the broker receives is RECORDED (Broker.record), decoded strictly:
after a run, Python checks what the library really put on the wire, byte by
byte where it matters, and Broker.faults lists every packet that broke the
protocol.

Run it by hand to have a broker to try things against:

    python3 tools/mqttbroker.py --port 1883 [--ws 9001] [--log]
"""

import argparse
import base64
import hashlib
import os
import socket
import ssl
import struct
import subprocess
import sys
import threading
import time

WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
# How long, in seconds, a listener in mode "late" takes over an answer, and
# how much longer than a client's keep-alive allows it waits for a client.
LATE = 0.6
LATE_PATIENCE = 30
# The most this broker takes in one WebSocket frame. RFC 6455 has no such
# limit, but brokers do: ActiveMQ Artemis hangs up on a frame of more than
# 65536 bytes, which is what Netty, the library under it, allows by default.
MAX_FRAME = 65536

TYPES = {1: "connect", 2: "connack", 3: "publish", 4: "puback", 5: "pubrec",
         6: "pubrel", 7: "pubcomp", 8: "subscribe", 9: "suback",
         10: "unsubscribe", 11: "unsuback", 12: "pingreq", 13: "pingresp",
         14: "disconnect"}
NUMBERS = dict((v, k) for k, v in TYPES.items())


class ProtocolError(Exception):
    pass


# --------------------------------------------------------------------------
# The packet codec
# --------------------------------------------------------------------------

def varint(n):
    out = bytearray()
    while True:
        d = n % 128
        n //= 128
        if n:
            d |= 128
        out.append(d)
        if not n:
            return bytes(out)


def field(b):
    if isinstance(b, str):
        b = b.encode("utf-8")
    return struct.pack(">H", len(b)) + b


def packet(first, body=b""):
    return bytes([first]) + varint(len(body)) + body


def encode(p):
    """A packet from a dict with the keys decode() gives."""
    t = p["type"]
    if t == "connect":
        flags = 0
        body = field(p.get("clientId", ""))
        if p.get("cleanSession", True):
            flags |= 2
        if p.get("willTopic"):
            flags |= 4 | (p.get("willQos", 0) << 3)
            if p.get("willRetain"):
                flags |= 32
            body += field(p["willTopic"]) + field(p.get("willData", b""))
        if p.get("username") is not None:
            flags |= 128
            body += field(p["username"])
        if p.get("password") is not None:
            flags |= 64
            body += field(p["password"])
        head = field(p.get("protocol", "MQTT")) + bytes([p.get("level", 4), flags]) \
            + struct.pack(">H", p.get("keepAlive", 60))
        return packet(0x10, head + body)
    if t == "connack":
        return packet(0x20, bytes([1 if p.get("sessionPresent") else 0, p.get("code", 0)]))
    if t == "publish":
        first = 0x30 | (p.get("qos", 0) << 1)
        if p.get("retain"):
            first |= 1
        if p.get("dup"):
            first |= 8
        body = field(p["topic"])
        if p.get("qos", 0):
            body += struct.pack(">H", p["id"])
        return packet(first, body + p.get("data", b""))
    if t in ("puback", "pubrec", "pubcomp", "unsuback"):
        return packet(NUMBERS[t] << 4, struct.pack(">H", p["id"]))
    if t == "pubrel":
        return packet(0x62, struct.pack(">H", p["id"]))
    if t == "subscribe":
        body = struct.pack(">H", p["id"])
        for f, q in p["filters"]:
            body += field(f) + bytes([q])
        return packet(0x82, body)
    if t == "unsubscribe":
        body = struct.pack(">H", p["id"])
        for f in p["filters"]:
            body += field(f)
        return packet(0xA2, body)
    if t == "suback":
        return packet(0x90, struct.pack(">H", p["id"]) + bytes(p["codes"]))
    if t in ("pingreq", "pingresp", "disconnect"):
        return packet(NUMBERS[t] << 4)
    raise ValueError("no such packet type: %r" % (t,))


class Reader(object):
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def take(self, n):
        if self.pos + n > len(self.data):
            raise ProtocolError("a field runs past the packet's end")
        out = self.data[self.pos:self.pos + n]
        self.pos += n
        return out

    def u8(self):
        return self.take(1)[0]

    def u16(self):
        return struct.unpack(">H", self.take(2))[0]

    def bytes(self):
        return self.take(self.u16())

    def text(self, what):
        raw = self.bytes()
        try:
            s = raw.decode("utf-8")
        except UnicodeDecodeError:
            raise ProtocolError("%s is not UTF-8" % what)
        if "\x00" in s:
            raise ProtocolError("%s holds a null character" % what)
        return s

    def left(self):
        return len(self.data) - self.pos


def filter_ok(f):
    if not f or "\x00" in f:
        return False
    levels = f.split("/")
    for i, lv in enumerate(levels):
        if "#" in lv and (lv != "#" or i != len(levels) - 1):
            return False
        if "+" in lv and lv != "+":
            return False
    return True


def topic_ok(t):
    return bool(t) and "+" not in t and "#" not in t and "\x00" not in t


def matches(flt, topic):
    """MQTT 3.1.1, 4.7: does a subscription to flt receive topic?"""
    if flt.startswith("$share/"):
        parts = flt.split("/", 2)
        if len(parts) < 3:
            return False
        flt = parts[2]
    if topic.startswith("$") and flt[:1] in ("#", "+"):
        return False
    f = flt.split("/")
    t = topic.split("/")
    for i, lv in enumerate(f):
        if lv == "#":
            return i == len(f) - 1
        if i >= len(t):
            return False
        if lv != "+" and lv != t[i]:
            return False
    return len(f) == len(t)


def decode(first, body):
    """One packet, strictly: anything MQTT 3.1.1 forbids is a ProtocolError."""
    kind = first >> 4
    flags = first & 15
    name = TYPES.get(kind)
    if name is None:
        raise ProtocolError("packet type %d does not exist" % kind)
    r = Reader(body)
    p = {"type": name}
    if name == "publish":
        p["qos"] = (flags >> 1) & 3
        p["retain"] = bool(flags & 1)
        p["dup"] = bool(flags & 8)
        if p["qos"] == 3:
            raise ProtocolError("a publish with qos 3")
        if p["dup"] and p["qos"] == 0:
            raise ProtocolError("a qos 0 publish marked as a duplicate")
        p["topic"] = r.text("a topic")
        if not topic_ok(p["topic"]):
            raise ProtocolError("a publish to %r, which is not a topic" % p["topic"])
        if p["qos"]:
            p["id"] = r.u16()
            if p["id"] == 0:
                raise ProtocolError("a publish with id 0")
        p["data"] = r.take(r.left())
        return p
    want = 2 if name in ("pubrel", "subscribe", "unsubscribe") else 0
    if flags != want:
        raise ProtocolError("a %s packet with flags %d" % (name, flags))
    if name == "connect":
        p["protocol"] = r.text("the protocol name")
        p["level"] = r.u8()
        cf = r.u8()
        p["keepAlive"] = r.u16()
        if cf & 1:
            raise ProtocolError("connect with its reserved flag set")
        p["cleanSession"] = bool(cf & 2)
        p["clientId"] = r.text("the clientId")
        if cf & 4:
            p["willQos"] = (cf >> 3) & 3
            if p["willQos"] == 3:
                raise ProtocolError("a will with qos 3")
            p["willRetain"] = bool(cf & 32)
            p["willTopic"] = r.text("the will's topic")
            if not topic_ok(p["willTopic"]):
                raise ProtocolError("a will whose topic is not a topic")
            p["willData"] = r.bytes()
        elif cf & 0x38:
            raise ProtocolError("will flags without a will")
        if cf & 128:
            p["username"] = r.text("the user name")
        if cf & 64:
            if not cf & 128:
                raise ProtocolError("a password without a user name")
            p["password"] = r.bytes()
    elif name == "connack":
        ack = r.u8()
        if ack > 1:
            raise ProtocolError("connack with reserved flags")
        p["sessionPresent"] = bool(ack)
        p["code"] = r.u8()
    elif name in ("puback", "pubrec", "pubrel", "pubcomp", "unsuback"):
        p["id"] = r.u16()
        if p["id"] == 0:
            raise ProtocolError("a %s with id 0" % name)
    elif name == "subscribe":
        p["id"] = r.u16()
        if p["id"] == 0:
            raise ProtocolError("a subscribe with id 0")
        p["filters"] = []
        while r.left():
            f = r.text("a filter")
            q = r.u8()
            if not filter_ok(f):
                raise ProtocolError("a subscribe to %r, which is not a filter" % f)
            if q > 2:
                raise ProtocolError("a subscription with qos %d" % q)
            p["filters"].append((f, q))
        if not p["filters"]:
            raise ProtocolError("a subscribe with no filter")
    elif name == "unsubscribe":
        p["id"] = r.u16()
        if p["id"] == 0:
            raise ProtocolError("an unsubscribe with id 0")
        p["filters"] = []
        while r.left():
            f = r.text("a filter")
            if not filter_ok(f):
                raise ProtocolError("an unsubscribe from %r, which is not a filter" % f)
            p["filters"].append(f)
        if not p["filters"]:
            raise ProtocolError("an unsubscribe with no filter")
    elif name == "suback":
        p["id"] = r.u16()
        p["codes"] = list(r.take(r.left()))
    if r.left():
        raise ProtocolError("a %s packet with bytes after its end" % name)
    return p


# --------------------------------------------------------------------------
# Byte streams: a socket, or a WebSocket on one
# --------------------------------------------------------------------------

class Stream(object):
    """Exactly-n reads and whole writes over a socket."""

    def __init__(self, sock, piecewise=False):
        self.sock = sock
        self.piecewise = piecewise
        self.wlock = threading.Lock()

    def read(self, n):
        out = bytearray()
        while len(out) < n:
            chunk = self.sock.recv(min(65536, n - len(out)))
            if not chunk:
                raise EOFError
            out += chunk
        return bytes(out)

    def write(self, data):
        with self.wlock:
            if self.piecewise:
                for i in range(len(data)):
                    self.sock.sendall(data[i:i + 1])
                    time.sleep(0.0005)
            else:
                self.sock.sendall(data)

    def close(self):
        try:
            self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        try:
            self.sock.close()
        except OSError:
            pass


def ws_frame(opcode, payload, fin=True, mask=None):
    head = bytes([(0x80 if fin else 0) | opcode])
    n = len(payload)
    m = 0x80 if mask is not None else 0
    if n < 126:
        head += bytes([m | n])
    elif n < 65536:
        head += bytes([m | 126]) + struct.pack(">H", n)
    else:
        head += bytes([m | 127]) + struct.pack(">Q", n)
    if mask is not None:
        payload = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        head += mask
    return head + payload


class WsStream(object):
    """MQTT's byte stream over WebSocket binary frames, on a Stream.

    server=True reads masked frames and writes unmasked ones; a client does
    the reverse. What a peer must never send is noted in self.faults."""

    def __init__(self, stream, server, pieces=False, on_fault=None, on_large=None):
        self.stream = stream
        self.server = server
        self.pieces = pieces
        self.buf = bytearray()
        self.faults = []
        self.on_fault = on_fault
        self.on_large = on_large
        self.open_message = False
        self.closing = False    # our own close frame has gone out
        self.frames = 0
        self.pongs = []

    def fault(self, text):
        self.faults.append(text)
        if self.on_fault is not None:
            self.on_fault(text)

    def read_frame(self):
        b1, b2 = self.stream.read(2)
        fin = bool(b1 & 0x80)
        if b1 & 0x70:
            self.fault("a frame with reserved bits set")
        opcode = b1 & 15
        masked = bool(b2 & 0x80)
        n = b2 & 127
        if n == 126:
            n = struct.unpack(">H", self.stream.read(2))[0]
        elif n == 127:
            n = struct.unpack(">Q", self.stream.read(8))[0]
        if self.server and not masked:
            self.fault("a client frame that is not masked")
        if not self.server and masked:
            self.fault("a server frame that is masked")
        if self.server and n > MAX_FRAME:
            if self.on_large is not None:
                self.on_large(n)
            raise EOFError
        mask = self.stream.read(4) if masked else None
        payload = self.stream.read(n)
        if mask:
            payload = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        self.frames += 1
        return fin, opcode, payload

    def fill(self):
        fin, opcode, payload = self.read_frame()
        if opcode == 8:
            # a close is answered once: this may be the answer to ours
            if not self.closing:
                try:
                    self.write_close(payload[:2])
                except OSError:
                    pass
            raise EOFError
        if opcode == 9:
            self.stream.write(ws_frame(10, payload, mask=self.mask()))
            return
        if opcode == 10:
            self.pongs.append(payload)
            return
        if opcode == 1:
            self.fault("a text frame")
            return
        if opcode == 0 and not self.open_message:
            self.fault("a continuation frame with nothing to continue")
        if opcode == 2 and self.open_message:
            self.fault("a new message inside a fragmented one")
        self.open_message = not fin
        self.buf += payload

    def mask(self):
        return None if self.server else os.urandom(4)

    def read(self, n):
        while len(self.buf) < n:
            self.fill()
        out = bytes(self.buf[:n])
        del self.buf[:n]
        return out

    def write(self, data):
        if self.pieces and len(data) > 1:
            # three frames with a ping in the middle of the message, which
            # RFC 6455 allows and a client has to live with
            a = len(data) // 3 or 1
            b = 2 * a
            self.stream.write(ws_frame(2, data[:a], fin=False, mask=self.mask()))
            self.stream.write(ws_frame(9, b"are you there", mask=self.mask()))
            self.stream.write(ws_frame(0, data[a:b], fin=False, mask=self.mask()))
            self.stream.write(ws_frame(0, data[b:], fin=True, mask=self.mask()))
        elif self.server:
            # one packet, one frame, however large: this is where a client
            # meets the 8-byte length
            self.stream.write(ws_frame(2, data))
        else:
            # what a broker takes in one frame at most, and the rest in the
            # next: MQTT lets a packet lie in more than one
            for at in range(0, max(len(data), 1), MAX_FRAME):
                self.stream.write(ws_frame(2, data[at:at + MAX_FRAME], mask=self.mask()))

    def write_text(self, text):
        self.stream.write(ws_frame(1, text.encode("utf-8"), mask=self.mask()))

    def write_close(self, body):
        self.closing = True
        self.stream.write(ws_frame(8, body, mask=self.mask()))

    def close(self):
        self.stream.close()


def read_http_head(stream, limit=16384):
    data = bytearray()
    while b"\r\n\r\n" not in data:
        data += stream.read(1)
        if len(data) > limit:
            raise ProtocolError("an HTTP head over %d bytes" % limit)
    lines = data.decode("latin-1").split("\r\n")
    headers = {}
    for line in lines[1:]:
        if ":" in line:
            k, v = line.split(":", 1)
            headers[k.strip().lower()] = v.strip()
    return lines[0], headers


def ws_accept(key):
    return base64.b64encode(hashlib.sha1((key + WS_GUID).encode()).digest()).decode()


# --------------------------------------------------------------------------
# The broker
# --------------------------------------------------------------------------

class Session(object):
    def __init__(self, client_id):
        self.client_id = client_id
        self.subs = {}          # filter -> qos
        self.queue = []         # messages kept for a client that is away
        self.out = {}           # packet id -> message sent with qos 1 or 2
        self.released = set()   # packet ids we sent PUBREL for
        self.incoming2 = set()  # qos 2 packet ids received, not yet released
        self.next_id = 0
        self.conn = None

    def new_id(self):
        for _ in range(65535):
            self.next_id = self.next_id % 65535 + 1
            if self.next_id not in self.out:
                return self.next_id
        raise ProtocolError("no packet id left")


class Listener(object):
    def __init__(self, broker, mode, transport, ctx):
        self.broker = broker
        self.mode = mode
        self.transport = transport
        self.ctx = ctx
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(64)
        self.port = self.sock.getsockname()[1]
        self.closed = False
        self.thread = threading.Thread(target=self.accept_loop, daemon=True)
        self.thread.start()

    def accept_loop(self):
        while not self.closed:
            try:
                sock, _addr = self.sock.accept()
            except OSError:
                return
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            conn = Conn(self.broker, self, sock)
            threading.Thread(target=conn.run, daemon=True).start()

    def close(self):
        self.closed = True
        try:
            self.sock.close()
        except OSError:
            pass


class Conn(object):
    def __init__(self, broker, listener, sock):
        self.broker = broker
        self.listener = listener
        self.raw = sock
        self.sock = sock
        self.stream = None
        self.session = None
        self.client_id = None
        self.clean = True
        self.will = None
        self.keepalive = 0
        self.muted = False
        self.alive = True
        self.number = broker.next_conn()

    # ---- what happened, for the checks after the run

    def note(self, event, **more):
        self.broker.note(self, event, **more)

    def fault(self, text):
        self.broker.fault(self, text)

    # ---- sending

    def send(self, p):
        if self.muted or not self.alive:
            return
        if self.listener.mode == "late" and p["type"] in ("connack", "pingresp"):
            time.sleep(LATE)
        data = encode(p)
        self.note("out", packet=p, raw=data)
        try:
            self.stream.write(data)
        except (OSError, ValueError):
            self.alive = False

    def send_raw(self, data):
        if not self.alive:
            return
        try:
            self.stream.write(data)
        except (OSError, ValueError):
            self.alive = False

    def small_window(self):
        """A small receive buffer, so that a large message really stays
        with the client that is sending it."""
        try:
            self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 65536)
        except OSError:
            pass

    # ---- the connection's life

    def run(self):
        clean_goodbye = False
        mode = self.listener.mode
        try:
            sock = self.raw
            if self.listener.ctx is not None:
                if mode.startswith("late-tls:"):
                    time.sleep(float(mode.split(":")[1]))
                try:
                    sock = self.listener.ctx.wrap_socket(sock, server_side=True)
                except (ssl.SSLError, OSError) as e:
                    self.note("tls-failed", error=str(e))
                    return
            # wrap_socket detaches the socket it was given: from here on the
            # connection's timeouts are set on the one that is really read
            self.sock = sock
            base = Stream(sock, piecewise=(mode == "fragment"))
            self.stream = base
            self.note("open")
            if self.listener.transport in ("ws", "wss"):
                if not self.ws_handshake(base, mode):
                    return
            if mode == "silent":
                while True:
                    if not sock.recv(4096):
                        return
            clean_goodbye = self.loop(mode)
        except (EOFError, OSError, ssl.SSLError):
            pass
        except ProtocolError as e:
            self.fault(str(e))
        finally:
            self.alive = False
            if isinstance(self.stream, WsStream):
                self.note("ws-closed", pongs=list(self.stream.pongs), frames=self.stream.frames)
            if self.stream is not None:
                self.stream.close()
            else:
                try:
                    self.raw.close()
                except OSError:
                    pass
            self.broker.gone(self, clean_goodbye)

    def ws_handshake(self, base, mode):
        line, headers = read_http_head(base)
        self.note("ws-request", line=line, headers=headers)
        parts = line.split(" ")
        if len(parts) != 3 or parts[0] != "GET" or parts[2] != "HTTP/1.1":
            self.fault("not a WebSocket request line: %r" % line)
        if headers.get("upgrade", "").lower() != "websocket":
            self.fault("the request has no Upgrade: websocket")
        if "upgrade" not in headers.get("connection", "").lower():
            self.fault("the request has no Connection: Upgrade")
        if headers.get("sec-websocket-version") != "13":
            self.fault("Sec-WebSocket-Version is not 13")
        key = headers.get("sec-websocket-key", "")
        try:
            if len(base64.b64decode(key, validate=True)) != 16:
                self.fault("Sec-WebSocket-Key is not 16 bytes")
        except ValueError:
            self.fault("Sec-WebSocket-Key is not base64")
        offered = [x.strip() for x in headers.get("sec-websocket-protocol", "").split(",")]
        if "mqtt" not in offered:
            self.fault("the request does not offer the mqtt protocol")
        if "host" not in headers:
            self.fault("the request has no Host")
        if mode == "ws-404":
            base.write(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n")
            return False
        accept = ws_accept(key)
        if mode == "ws-badaccept":
            accept = ws_accept("someone else's key")
        answer = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n" \
                 "Connection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n" % accept
        if mode == "ws-wrongprotocol":
            answer += "Sec-WebSocket-Protocol: chat\r\n"
        elif mode != "ws-noprotocol":
            answer += "Sec-WebSocket-Protocol: mqtt\r\n"
        base.write((answer + "\r\n").encode())
        self.stream = WsStream(base, server=True, pieces=(mode == "ws-pieces"), on_fault=self.fault,
                               on_large=lambda size: self.note("ws-large", size=size))
        return True

    def read_packet(self):
        first = self.stream.read(1)[0]
        mult = 1
        size = 0
        for i in range(4):
            d = self.stream.read(1)[0]
            size += (d & 127) * mult
            if not d & 128:
                break
            mult *= 128
        else:
            raise ProtocolError("a packet length of more than four bytes")
        body = self.stream.read(size) if size else b""
        raw = bytes([first]) + varint(size) + body
        try:
            p = decode(first, body)
        except ProtocolError:
            self.note("in", packet={"type": "?"}, raw=raw)
            raise
        if p["type"] == "connect" and self.client_id is None:
            # the record names a connection by the id it claimed, from its
            # first packet on, whether or not the broker then takes it
            self.client_id = p["clientId"] or None
        self.note("in", packet=p, raw=raw)
        return p

    def loop(self, mode):
        b = self.broker
        p = self.read_packet()
        if p["type"] != "connect":
            raise ProtocolError("the first packet is %s, not connect" % p["type"])
        if mode == "closing":
            return False
        if mode == "garbage":
            self.send_raw(b"HTTP/1.1 400 Bad Request\r\n\r\n")
            time.sleep(30)
            return False
        if mode.startswith("refuse:"):
            self.send({"type": "connack", "code": int(mode.split(":")[1])})
            return False
        if p["protocol"] != "MQTT" or p["level"] != 4:
            self.send({"type": "connack", "code": 1})
            return False
        if not p["clientId"] and not p["cleanSession"]:
            self.send({"type": "connack", "code": 2})
            return False
        if b.users is not None:
            user = p.get("username")
            if user is None and not b.anonymous:
                self.send({"type": "connack", "code": 5})
                return False
            if user is not None and b.users.get(user) != p.get("password", b""):
                self.send({"type": "connack", "code": 4})
                return False
        self.client_id = p["clientId"] or "auto-%d" % self.number
        self.clean = p["cleanSession"]
        self.keepalive = p["keepAlive"]
        if p.get("willTopic"):
            self.will = {"topic": p["willTopic"], "data": p["willData"],
                         "qos": p["willQos"], "retain": p["willRetain"]}
        present = b.attach(self)
        self.send({"type": "connack", "code": 0, "sessionPresent": present})
        if self.keepalive:
            # The tests of a busy app use mode "late", and how long the app
            # is then silent is up to the computer: that a client gives a
            # good connection up is what they look for, not that a broker
            # gives a silent client up.
            self.sock.settimeout(self.keepalive * 1.5 + (LATE_PATIENCE if mode == "late" else 0))
        b.resume(self)
        if mode == "ws-text":
            self.stream.write_text("this is not MQTT")
        seen_disconnect = False
        while True:
            try:
                p = self.read_packet()
            except socket.timeout:
                self.note("keepalive-timeout")
                return False
            t = p["type"]
            if seen_disconnect:
                raise ProtocolError("a %s packet after disconnect" % t)
            if t == "publish":
                if mode == "inject" and p["topic"].startswith("$test/"):
                    if p["topic"] == "$test/inject":
                        self.note("injected", raw=p["data"])
                        self.send_raw(p["data"])
                    elif p["topic"] == "$test/drop":
                        self.note("dropped")
                        return False
                    elif p["topic"] == "$test/mute":
                        self.muted = True
                        # who ends it now is the client: its keep-alive
                        # time is not held against it any more
                        self.sock.settimeout(None)
                        self.note("muted")
                    elif p["topic"] == "$test/sleep":
                        self.small_window()
                        time.sleep(int(p["data"]) / 1000.0)
                    elif p["topic"] == "$test/cut":
                        self.small_window()
                        self.stream.read(1000)
                        time.sleep(int(p["data"]) / 1000.0)
                        self.note("dropped")
                        return False
                    elif p["topic"] == "$test/wsclose" and isinstance(self.stream, WsStream):
                        self.note("closing", raw=p["data"])
                        self.stream.write_close(p["data"])
                    continue
                b.publish_in(self, p)
            elif t == "puback":
                b.acked(self, p["id"], 1)
            elif t == "pubrec":
                b.received(self, p["id"])
            elif t == "pubcomp":
                b.acked(self, p["id"], 2)
            elif t == "pubrel":
                with b.lock:
                    self.session.incoming2.discard(p["id"])
                self.send({"type": "pubcomp", "id": p["id"]})
            elif t == "subscribe":
                b.subscribe(self, p)
            elif t == "unsubscribe":
                with b.lock:
                    for f in p["filters"]:
                        self.session.subs.pop(f, None)
                self.send({"type": "unsuback", "id": p["id"]})
            elif t == "pingreq":
                if mode != "noping":
                    self.send({"type": "pingresp"})
            elif t == "disconnect":
                seen_disconnect = True
                self.will = None
                # A broker hangs up when it has read DISCONNECT, as
                # Mosquitto does: the half it sends on is closed at once.
                # What the client still sends is read to its end, because
                # none of it may be another packet.
                self.alive = False
                if isinstance(self.sock, ssl.SSLSocket):
                    # (half-closing a TLS socket in Python drops its TLS
                    # state, and what is read after that is ciphertext)
                    return True
                try:
                    self.sock.shutdown(socket.SHUT_WR)
                except OSError:
                    pass
                self.sock.settimeout(5)
                try:
                    self.read_packet()
                except (EOFError, OSError, ssl.SSLError):
                    return True
                raise ProtocolError("a packet after disconnect")
            else:
                raise ProtocolError("a %s packet from a client" % t)


class Broker(object):
    """An MQTT 3.1.1 broker for tests. users=None takes anyone; with a dict
    of user name -> password (bytes), a wrong password is refused with
    code 4, and anonymous=False refuses a client with no user name."""

    def __init__(self, users=None, anonymous=True, log=False):
        self.lock = threading.RLock()
        self.sessions = {}
        self.retained = {}
        self.record = []
        self.faults = []
        self.listeners = []
        self.users = users
        self.anonymous = anonymous
        self.log = log
        self.conns = 0
        self.started = time.time()

    # ---- listeners

    def listen(self, mode="ok", transport="tcp", ctx=None):
        if transport in ("tls", "wss") and ctx is None:
            raise ValueError("a %s listener needs an SSL context" % transport)
        ls = Listener(self, mode, transport, ctx if transport in ("tls", "wss") else None)
        self.listeners.append(ls)
        return ls.port

    def close(self):
        for ls in self.listeners:
            ls.close()
        with self.lock:
            conns = [s.conn for s in self.sessions.values() if s.conn is not None]
        for c in conns:
            c.alive = False
            if c.stream is not None:
                c.stream.close()

    def next_conn(self):
        with self.lock:
            self.conns += 1
            return self.conns

    # ---- the record

    def note(self, conn, event, **more):
        entry = {"t": time.time() - self.started, "conn": conn.number,
                 "port": conn.listener.port, "mode": conn.listener.mode,
                 "client": conn.client_id, "event": event}
        entry.update(more)
        with self.lock:
            self.record.append(entry)
        if self.log:
            shown = dict((k, v) for k, v in more.items() if k != "raw")
            if "packet" in shown and "password" in shown["packet"]:
                shown["packet"] = dict(shown["packet"], password="(given)")
            sys.stderr.write("%8.3f #%d %s %s %r\n" % (entry["t"], conn.number, conn.client_id, event, shown))

    def fault(self, conn, text):
        with self.lock:
            self.faults.append("connection %d (%s, port %d): %s"
                               % (conn.number, conn.client_id, conn.listener.port, text))
        self.note(conn, "fault", text=text)

    def packets(self, client=None, kind=None, direction="in", port=None):
        """The packets recorded, oldest first, as dicts."""
        out = []
        with self.lock:
            for e in self.record:
                if e["event"] != direction:
                    continue
                if client is not None and e["client"] != client:
                    continue
                if port is not None and e["port"] != port:
                    continue
                if kind is not None and e["packet"]["type"] != kind:
                    continue
                out.append(dict(e["packet"], raw=e["raw"], t=e["t"], conn=e["conn"]))
        return out

    def events(self, event, port=None):
        with self.lock:
            return [e for e in self.record if e["event"] == event and (port is None or e["port"] == port)]

    # ---- sessions

    def attach(self, conn):
        """Gives conn its session; returns whether one was already there."""
        with self.lock:
            old = self.sessions.get(conn.client_id)
            if old is not None and old.conn is not None:
                # a second client with the same id throws the first out
                other = old.conn
                other.alive = False
                other.note("taken-over")
                if other.stream is not None:
                    other.stream.close()
                old.conn = None
            present = False
            if conn.clean or old is None:
                sess = Session(conn.client_id)
                self.sessions[conn.client_id] = sess
            else:
                sess = old
                present = True
            sess.conn = conn
            conn.session = sess
            return present

    def resume(self, conn):
        """What a kept session owes its client: unfinished deliveries again,
        then what was queued while it was away."""
        with self.lock:
            sess = conn.session
            for pid in sorted(sess.out):
                if pid in sess.released:
                    conn.send({"type": "pubrel", "id": pid})
                else:
                    m = sess.out[pid]
                    conn.send({"type": "publish", "topic": m["topic"], "data": m["data"],
                               "qos": m["qos"], "retain": False, "dup": True, "id": pid})
            queued, sess.queue = sess.queue, []
            for m in queued:
                self.deliver(sess, m["topic"], m["data"], m["qos"], False)

    def gone(self, conn, clean_goodbye):
        self.note(conn, "close", clean=clean_goodbye)
        will = None
        with self.lock:
            sess = conn.session
            if sess is not None and sess.conn is conn:
                sess.conn = None
                if conn.clean:
                    self.sessions.pop(conn.client_id, None)
                if not clean_goodbye:
                    will = conn.will
        if will:
            self.route(will["topic"], will["data"], will["qos"], will["retain"])

    # ---- messages

    def publish_in(self, conn, p):
        sess = conn.session
        qos = p["qos"]
        if conn.listener.mode == "qos1":
            qos = min(qos, 1)
        if qos == 2:
            with self.lock:
                again = p["id"] in sess.incoming2
                sess.incoming2.add(p["id"])
            if not again:
                self.route(p["topic"], p["data"], 2, p["retain"])
            conn.send({"type": "pubrec", "id": p["id"]})
            return
        self.route(p["topic"], p["data"], qos, p["retain"])
        if qos == 1:
            conn.send({"type": "puback", "id": p["id"]})

    def route(self, topic, data, qos, retain):
        with self.lock:
            if retain:
                if data:
                    self.retained[topic] = (data, qos)
                else:
                    self.retained.pop(topic, None)
            for sess in list(self.sessions.values()):
                granted = [q for f, q in sess.subs.items() if matches(f, topic)]
                if granted:
                    self.deliver(sess, topic, data, min(qos, max(granted)), False)

    def deliver(self, sess, topic, data, qos, retain):
        with self.lock:
            conn = sess.conn
            if conn is None:
                if qos:
                    sess.queue.append({"topic": topic, "data": data, "qos": qos})
                return
            p = {"type": "publish", "topic": topic, "data": data, "qos": qos, "retain": retain}
            if qos:
                p["id"] = sess.new_id()
                sess.out[p["id"]] = {"topic": topic, "data": data, "qos": qos}
            conn.send(p)

    def acked(self, conn, pid, qos):
        with self.lock:
            m = conn.session.out.get(pid)
            if m is None:
                return
            if m["qos"] != qos:
                self.fault(conn, "packet %d was acknowledged as qos %d, sent as qos %d" % (pid, qos, m["qos"]))
            del conn.session.out[pid]
            conn.session.released.discard(pid)

    def received(self, conn, pid):
        with self.lock:
            m = conn.session.out.get(pid)
            if m is not None and m["qos"] != 2:
                self.fault(conn, "a pubrec for packet %d, which was sent as qos %d" % (pid, m["qos"]))
            if m is not None:
                conn.session.released.add(pid)
        conn.send({"type": "pubrel", "id": pid})

    def subscribe(self, conn, p):
        codes = []
        owed = []
        with self.lock:
            for f, q in p["filters"]:
                if f.startswith("refused/"):
                    # a filter this broker's "access list" does not allow
                    codes.append(128)
                    continue
                if conn.listener.mode == "qos1":
                    q = min(q, 1)
                conn.session.subs[f] = q
                codes.append(q)
                for topic, (data, rq) in sorted(self.retained.items()):
                    if matches(f, topic):
                        owed.append((topic, data, min(q, rq)))
        conn.send({"type": "suback", "id": p["id"], "codes": codes})
        for topic, data, q in owed:
            self.deliver(conn.session, topic, data, q, True)


# --------------------------------------------------------------------------
# A small client, for testing the broker and for cross-checks
# --------------------------------------------------------------------------

class Client(object):
    """A blocking MQTT 3.1.1 client: enough to check a broker, or to be the
    other end of a conversation with the library under test."""

    def __init__(self, port, client_id, clean=True, username=None, password=None,
                 will=None, keepalive=30, ctx=None, ws=False, path="/mqtt",
                 host="127.0.0.1", server_hostname="localhost", connect=True):
        self.port = port
        self.client_id = client_id
        self.messages = []
        self.acks = []
        self.lock = threading.Condition()
        self.next_id = 0
        self.closed = False
        self.connack = None
        sock = socket.create_connection((host, port), timeout=10)
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        if ctx is not None:
            sock = ctx.wrap_socket(sock, server_hostname=server_hostname)
        self.sock = sock
        self.stream = Stream(sock)
        if ws:
            key = base64.b64encode(os.urandom(16)).decode()
            self.stream.write(("GET %s HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\n"
                               "Connection: Upgrade\r\nSec-WebSocket-Key: %s\r\n"
                               "Sec-WebSocket-Protocol: mqtt\r\nSec-WebSocket-Version: 13\r\n\r\n"
                               % (path, host, port, key)).encode())
            line, headers = read_http_head(self.stream)
            if " 101 " not in line + " ":
                raise ProtocolError("the WebSocket request was answered %r" % line)
            if headers.get("sec-websocket-accept") != ws_accept(key):
                raise ProtocolError("a wrong Sec-WebSocket-Accept")
            self.stream = WsStream(self.stream, server=False)
        if connect:
            p = {"type": "connect", "clientId": client_id, "cleanSession": clean,
                 "keepAlive": keepalive}
            if username is not None:
                p["username"] = username
            if password is not None:
                p["password"] = password
            if will:
                p.update({"willTopic": will[0], "willData": will[1],
                          "willQos": will[2] if len(will) > 2 else 0,
                          "willRetain": will[3] if len(will) > 3 else False})
            self.stream.write(encode(p))
            self.connack = self.read_packet()
            if self.connack["type"] != "connack":
                raise ProtocolError("connect was answered with %s" % self.connack["type"])
            sock.settimeout(None)
            self.thread = threading.Thread(target=self.reader, daemon=True)
            self.thread.start()

    def read_packet(self):
        first = self.stream.read(1)[0]
        mult, size = 1, 0
        while True:
            d = self.stream.read(1)[0]
            size += (d & 127) * mult
            if not d & 128:
                break
            mult *= 128
        return decode(first, self.stream.read(size) if size else b"")

    def reader(self):
        try:
            while True:
                p = self.read_packet()
                t = p["type"]
                if t == "publish":
                    with self.lock:
                        self.messages.append(p)
                        self.lock.notify_all()
                    if p["qos"] == 1:
                        self.stream.write(encode({"type": "puback", "id": p["id"]}))
                    elif p["qos"] == 2:
                        self.stream.write(encode({"type": "pubrec", "id": p["id"]}))
                elif t == "pubrel":
                    self.stream.write(encode({"type": "pubcomp", "id": p["id"]}))
                elif t == "pubrec":
                    self.stream.write(encode({"type": "pubrel", "id": p["id"]}))
                else:
                    with self.lock:
                        self.acks.append(p)
                        self.lock.notify_all()
        except (EOFError, OSError, ssl.SSLError, ProtocolError):
            pass
        with self.lock:
            self.closed = True
            self.lock.notify_all()

    def pid(self):
        self.next_id = self.next_id % 65535 + 1
        return self.next_id

    def wait_ack(self, kind, pid, timeout=10):
        end = time.time() + timeout
        with self.lock:
            while True:
                for a in self.acks:
                    if a["type"] == kind and a.get("id") == pid:
                        self.acks.remove(a)
                        return a
                left = end - time.time()
                if left <= 0 or self.closed:
                    raise TimeoutError("no %s for packet %s" % (kind, pid))
                self.lock.wait(left)

    def subscribe(self, flt, qos=0):
        pid = self.pid()
        self.stream.write(encode({"type": "subscribe", "id": pid, "filters": [(flt, qos)]}))
        return self.wait_ack("suback", pid)["codes"][0]

    def unsubscribe(self, flt):
        pid = self.pid()
        self.stream.write(encode({"type": "unsubscribe", "id": pid, "filters": [flt]}))
        self.wait_ack("unsuback", pid)

    def publish(self, topic, data=b"", qos=0, retain=False):
        if isinstance(data, str):
            data = data.encode("utf-8")
        p = {"type": "publish", "topic": topic, "data": data, "qos": qos, "retain": retain}
        if qos:
            p["id"] = self.pid()
        self.stream.write(encode(p))
        if qos == 1:
            self.wait_ack("puback", p["id"])
        elif qos == 2:
            self.wait_ack("pubcomp", p["id"])

    def ping(self):
        self.stream.write(encode({"type": "pingreq"}))
        end = time.time() + 10
        with self.lock:
            while True:
                for a in self.acks:
                    if a["type"] == "pingresp":
                        self.acks.remove(a)
                        return True
                left = end - time.time()
                if left <= 0 or self.closed:
                    return False
                self.lock.wait(left)

    def wait_message(self, timeout=10, topic=None):
        """The next message (of a topic, if one is named), or None."""
        end = time.time() + timeout
        with self.lock:
            while True:
                for m in self.messages:
                    if topic is None or m["topic"] == topic:
                        self.messages.remove(m)
                        return m
                left = end - time.time()
                if left <= 0:
                    return None
                self.lock.wait(left)

    def wait_closed(self, timeout=10):
        end = time.time() + timeout
        with self.lock:
            while not self.closed:
                left = end - time.time()
                if left <= 0:
                    return False
                self.lock.wait(left)
        return True

    def disconnect(self):
        try:
            self.stream.write(encode({"type": "disconnect"}))
        except (OSError, ValueError):
            pass
        self.stream.close()

    def drop(self):
        """Gone without a goodbye: the broker publishes the will."""
        self.stream.close()


# --------------------------------------------------------------------------
# Certificates for the TLS listeners
# --------------------------------------------------------------------------

def _run(cmd):
    try:
        subprocess.run(cmd, check=True, capture_output=True)
    except subprocess.CalledProcessError as e:
        raise RuntimeError("%s failed: %s" % (" ".join(cmd), e.stderr.decode("utf-8", "replace")))


def make_certs(folder):
    """Throwaway certificates, made with the openssl command:

        ca.pem          an authority of the tests' own
        good.pem/key    for "localhost", signed by it
        wrong.pem/key   for "other.example.test", signed by it
        stray.pem/key   for "localhost", signed by nobody the tests trust
        ip.pem/key      for the address 127.0.0.1 (as its common name and
                        as an IP subjectAltName), signed by the authority:
                        how a broker on a home network is often reached
        nocn.pem/key    for "other.example.test" in its subjectAltName
                        only, with NO common name, signed by the
                        authority: what public authorities issue now

    Returns a dict of paths and of server contexts (good, wrong, stray,
    ip, nocn).
    MQTTXT_OPENSSL names the command where the one on PATH will not do.
    Nothing here needs -addext, so LibreSSL does."""
    openssl = os.environ.get("MQTTXT_OPENSSL", "openssl")
    j = lambda name: os.path.join(folder, name)

    def conf(name, cn, ca, org=None):
        text = "[req]\ndistinguished_name=dn\nprompt=no\n"
        if ca:
            text += "x509_extensions=v3\n"
        if org is not None:
            # a subject with no common name at all
            text += "[dn]\nO=%s\n" % org
        else:
            text += "[dn]\nCN=%s\n" % cn
        if ca:
            text += "[v3]\nbasicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign,cRLSign\n" \
                    "subjectKeyIdentifier=hash\n"
        with open(j(name), "w") as f:
            f.write(text)

    def authority(stem, cn):
        conf(stem + ".cnf", cn, True)
        _run([openssl, "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", j(stem + ".key"),
              "-out", j(stem + ".pem"), "-days", "2", "-config", j(stem + ".cnf")])

    def leaf(stem, cn, ca, san=None, org=None):
        conf(stem + ".cnf", cn, False, org)
        with open(j(stem + ".ext"), "w") as f:
            f.write("basicConstraints=CA:FALSE\nkeyUsage=critical,digitalSignature,keyEncipherment\n"
                    "extendedKeyUsage=serverAuth\nsubjectAltName=%s\n" % (san or "DNS:" + cn))
        _run([openssl, "req", "-new", "-newkey", "rsa:2048", "-nodes", "-keyout", j(stem + ".key"),
              "-out", j(stem + ".csr"), "-config", j(stem + ".cnf")])
        _run([openssl, "x509", "-req", "-in", j(stem + ".csr"), "-CA", j(ca + ".pem"),
              "-CAkey", j(ca + ".key"), "-CAcreateserial", "-out", j(stem + ".pem"),
              "-days", "2", "-extfile", j(stem + ".ext")])

    authority("ca", "mqttxt test authority")
    authority("otherca", "an authority the tests do not trust")
    leaf("good", "localhost", "ca")
    leaf("wrong", "other.example.test", "ca")
    leaf("stray", "localhost", "otherca")
    leaf("ip", "127.0.0.1", "ca", san="IP:127.0.0.1")
    leaf("nocn", None, "ca", san="DNS:other.example.test", org="mqttxt tests, no common name")
    out = {"ca": j("ca.pem"), "folder": folder}
    for stem in ("good", "wrong", "stray", "ip", "nocn"):
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(j(stem + ".pem"), j(stem + ".key"))
        out[stem] = ctx
        out[stem + "_cert"] = j(stem + ".pem")
        out[stem + "_key"] = j(stem + ".key")
    return out


def client_context(ca):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.load_verify_locations(ca)
    return ctx


def spki_hash(cert):
    """The base64 SHA-256 of a certificate's public key (its
    SubjectPublicKeyInfo): how Chromium names a key that it is told to
    accept (--ignore-certificate-errors-spki-list)."""
    openssl = os.environ.get("MQTTXT_OPENSSL", "openssl")
    try:
        pub = subprocess.run([openssl, "x509", "-in", cert, "-noout", "-pubkey"],
                             check=True, capture_output=True).stdout
        der = subprocess.run([openssl, "pkey", "-pubin", "-outform", "DER"], input=pub,
                             check=True, capture_output=True).stdout
    except subprocess.CalledProcessError as e:
        raise RuntimeError("openssl could not read the key of %s: %s"
                           % (cert, e.stderr.decode("utf-8", "replace")))
    return base64.b64encode(hashlib.sha256(der).digest()).decode()


def main():
    ap = argparse.ArgumentParser(description="A local MQTT 3.1.1 broker for tests, on 127.0.0.1 only.")
    ap.add_argument("--port", type=int, default=0, help="a plain listener (0: any free port)")
    ap.add_argument("--ws", type=int, default=None, help="a WebSocket listener too")
    ap.add_argument("--mode", default="ok", help="the listeners' mode (see the top of this file)")
    ap.add_argument("--log", action="store_true", help="print every packet")
    args = ap.parse_args()
    broker = Broker(log=args.log)

    def fixed(port, transport):
        ls = Listener(broker, args.mode, transport, None)
        if port:
            ls.close()
            ls.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            if os.name != "nt":
                # a port this program had a moment ago; on Windows the
                # option would let two programs have one port instead
                ls.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            ls.sock.bind(("127.0.0.1", port))
            ls.sock.listen(64)
            ls.port = port
            ls.closed = False
            ls.thread = threading.Thread(target=ls.accept_loop, daemon=True)
            ls.thread.start()
        broker.listeners.append(ls)
        return ls.port

    print("mqtt://127.0.0.1:%d" % fixed(args.port, "tcp"))
    if args.ws is not None:
        print("ws://127.0.0.1:%d/mqtt" % fixed(args.ws, "ws"))
    sys.stdout.flush()
    try:
        while True:
            time.sleep(3600)
    except KeyboardInterrupt:
        broker.close()


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""test-mqttbroker.py - holds the test broker to MQTT 3.1.1.

mqttxt's engine tests are only as good as the broker they talk to: a broker
that forgot to resend, or that let a malformed packet by, would turn a real
fault of the library into a green run. So the broker is tested first, with
the small client beside it (and, where it is installed, with Mosquitto's own
mosquitto_pub and mosquitto_sub, which nobody here wrote).

    python3 tools/test-mqttbroker.py

Standard library only. Everything listens on 127.0.0.1.
"""

import base64
import hashlib
import os
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mqttbroker as mb  # noqa: E402


class Codec(unittest.TestCase):
    def roundtrip(self, p):
        raw = mb.encode(p)
        first = raw[0]
        # the remaining length is short in every packet tried here
        self.assertLess(raw[1], 128)
        got = mb.decode(first, raw[2:])
        for k, v in p.items():
            self.assertEqual(got[k], v, k)
        return raw

    def test_known_bytes(self):
        # MQTT 3.1.1, figure 3.6 and the like: bytes worked out by hand
        self.assertEqual(mb.encode({"type": "pingreq"}), b"\xc0\x00")
        self.assertEqual(mb.encode({"type": "disconnect"}), b"\xe0\x00")
        self.assertEqual(mb.encode({"type": "publish", "topic": "a/b", "data": b"hi"}),
                         b"\x30\x07\x00\x03a/bhi")
        self.assertEqual(mb.encode({"type": "publish", "topic": "a/b", "data": b"hi", "qos": 1,
                                    "id": 10, "retain": True, "dup": True}),
                         b"\x3b\x09\x00\x03a/b\x00\x0ahi")
        self.assertEqual(mb.encode({"type": "subscribe", "id": 1, "filters": [("a/#", 1)]}),
                         b"\x82\x08\x00\x01\x00\x03a/#\x01")
        self.assertEqual(mb.encode({"type": "connect", "clientId": "c", "keepAlive": 60}),
                         b"\x10\x0d\x00\x04MQTT\x04\x02\x00\x3c\x00\x01c")
        self.assertEqual(mb.encode({"type": "pubrel", "id": 2}), b"\x62\x02\x00\x02")

    def test_varint(self):
        self.assertEqual(mb.varint(0), b"\x00")
        self.assertEqual(mb.varint(127), b"\x7f")
        self.assertEqual(mb.varint(128), b"\x80\x01")
        self.assertEqual(mb.varint(16383), b"\xff\x7f")
        self.assertEqual(mb.varint(16384), b"\x80\x80\x01")
        self.assertEqual(mb.varint(268435455), b"\xff\xff\xff\x7f")

    def test_roundtrips(self):
        self.roundtrip({"type": "connect", "clientId": "x", "cleanSession": False, "keepAlive": 5,
                        "username": "u", "password": b"p\x00q", "willTopic": "w/t",
                        "willData": b"gone", "willQos": 2, "willRetain": True})
        self.roundtrip({"type": "connack", "sessionPresent": True, "code": 0})
        self.roundtrip({"type": "suback", "id": 7, "codes": [0, 1, 2, 128]})
        self.roundtrip({"type": "unsubscribe", "id": 9, "filters": ["a", "b/+"]})

    def refused(self, first, body):
        with self.assertRaises(mb.ProtocolError):
            mb.decode(first, body)

    def test_refusals(self):
        self.refused(0x00, b"")                          # no such type
        self.refused(0xF0, b"")                          # no such type
        self.refused(0x36, b"\x00\x01a\x00\x01")         # qos 3
        self.refused(0x38, b"\x00\x01a")                 # dup at qos 0
        self.refused(0x30, b"\x00\x02a+")                # a wildcard in a topic
        self.refused(0x30, b"\x00\x00")                  # an empty topic
        self.refused(0x32, b"\x00\x01a\x00\x00")         # id 0
        self.refused(0x80, b"\x00\x01\x00\x01a\x00")     # subscribe without flags 2
        self.refused(0x82, b"\x00\x01")                  # subscribe with no filter
        self.refused(0x82, b"\x00\x01\x00\x02a#\x00")    # "a#" is not a filter
        self.refused(0x82, b"\x00\x01\x00\x01a\x03")     # qos 3 asked for
        self.refused(0x60, b"\x00\x01")                  # pubrel without flags 2
        self.refused(0xC0, b"\x00")                      # a ping with a body
        self.refused(0x30, b"\x00\x02\xc3\x28")          # a topic that is not UTF-8
        self.refused(0x10, b"\x00\x04MQTT\x04\x03\x00\x3c\x00\x01c")   # reserved flag
        self.refused(0x10, b"\x00\x04MQTT\x04\x42\x00\x3c\x00\x01c\x00\x01p")  # password, no user
        self.refused(0x40, b"\x00\x01\x00")              # bytes after the end

    def test_matching(self):
        yes = [("a/b", "a/b"), ("a/+", "a/b"), ("a/#", "a/b/c"), ("a/#", "a"), ("#", "a/b"),
               ("+/+", "a/b"), ("a/+/c", "a/b/c"), ("+", "a"), ("a/+", "a/"), ("/+", "/a"),
               ("$SYS/#", "$SYS/x"), ("$share/g/a/+", "a/b")]
        no = [("a/b", "a/c"), ("a/+", "a/b/c"), ("a/#", "b"), ("+", "a/b"), ("a", "a/b"),
              ("#", "$SYS/x"), ("+/x", "$SYS/x"), ("a/+", "a"), ("A/b", "a/b")]
        for f, t in yes:
            self.assertTrue(mb.matches(f, t), (f, t))
        for f, t in no:
            self.assertFalse(mb.matches(f, t), (f, t))


class BrokerCase(unittest.TestCase):
    def setUp(self):
        self.broker = mb.Broker()
        self.port = self.broker.listen()
        self.clients = []

    def tearDown(self):
        for c in self.clients:
            c.drop()
        self.broker.close()

    def client(self, cid, port=None, **kw):
        c = mb.Client(port or self.port, cid, **kw)
        self.clients.append(c)
        return c

    def until(self, what, limit=10):
        """Waits until what() is true: a slow computer lets the broker's
        threads take their time."""
        end = time.time() + limit
        while not what() and time.time() < end:
            time.sleep(0.01)
        self.assertTrue(what())

    def no_faults(self):
        time.sleep(0.1)
        self.assertEqual(self.broker.faults, [])


class Behaviour(BrokerCase):
    def test_qos_levels(self):
        a = self.client("a")
        b = self.client("b")
        self.assertEqual(a.subscribe("q/#", 2), 2)
        for q in (0, 1, 2):
            b.publish("q/%d" % q, "m%d" % q, qos=q)
            m = a.wait_message(5)
            self.assertEqual((m["topic"], m["data"], m["qos"]), ("q/%d" % q, b"m%d" % q, q))
        self.no_faults()

    def test_granted_is_the_lower(self):
        a = self.client("a")
        b = self.client("b")
        self.assertEqual(a.subscribe("low/#", 0), 0)
        b.publish("low/x", "m", qos=2)
        self.assertEqual(a.wait_message(5)["qos"], 0)

    def test_retained(self):
        a = self.client("a")
        a.publish("r/one", "kept", qos=1, retain=True)
        a.publish("r/two", "not kept", qos=1)
        b = self.client("b")
        b.subscribe("r/#", 1)
        m = b.wait_message(5)
        self.assertEqual((m["topic"], m["data"], m["retain"]), ("r/one", b"kept", True))
        self.assertIsNone(b.wait_message(0.3))
        # a live message is not marked retained, whatever its publisher said
        a.publish("r/one", "new", qos=0, retain=True)
        self.assertFalse(b.wait_message(5)["retain"])
        # an empty retained message clears the topic
        a.publish("r/one", b"", qos=1, retain=True)
        b.wait_message(5)
        c = self.client("c")
        c.subscribe("r/#", 1)
        self.assertIsNone(c.wait_message(0.3))

    def test_will(self):
        a = self.client("a")
        a.subscribe("will/#", 1)
        b = self.client("b", will=("will/b", b"b is gone", 1, False))
        c = self.client("c", will=("will/c", b"c is gone", 1, False))
        c.disconnect()
        b.drop()
        m = a.wait_message(5)
        self.assertEqual((m["topic"], m["data"]), ("will/b", b"b is gone"))
        self.assertIsNone(a.wait_message(0.3))    # a clean goodbye leaves no will

    def test_session_is_kept(self):
        a = self.client("keeper", clean=False)
        self.assertFalse(a.connack["sessionPresent"])
        a.subscribe("s/#", 1)
        a.disconnect()
        time.sleep(0.2)
        b = self.client("b")
        b.publish("s/0", "lost", qos=0)
        b.publish("s/1", "kept", qos=1)
        b.publish("s/2", "kept too", qos=2)
        a2 = self.client("keeper", clean=False)
        self.assertTrue(a2.connack["sessionPresent"])
        got = [a2.wait_message(5), a2.wait_message(5)]
        self.assertEqual([m["topic"] for m in got], ["s/1", "s/2"])
        self.assertIsNone(a2.wait_message(0.3))
        a2.disconnect()
        time.sleep(0.2)
        a3 = self.client("keeper", clean=True)
        self.assertFalse(a3.connack["sessionPresent"])

    def test_unacknowledged_is_sent_again(self):
        port = self.broker.listen("inject")
        a = self.client("resend", port=port, clean=False)
        a.subscribe("d/#", 1)
        # from here on the client's acknowledgements never reach the broker
        a.stream.write(mb.encode({"type": "publish", "topic": "$test/mute", "data": b""}))
        self.until(lambda: self.broker.events("muted"))
        b = self.client("b")
        b.publish("d/x", "once", qos=1)
        time.sleep(0.3)
        a.drop()
        time.sleep(0.2)
        # the muted connection never got it, so the session still owes it
        a2 = self.client("resend", port=port, clean=False)
        m = a2.wait_message(5)
        self.assertEqual((m["topic"], m["data"], m["dup"]), ("d/x", b"once", True))

    def test_takeover(self):
        a = self.client("same")
        b = self.client("same")
        self.assertTrue(a.wait_closed(5))
        self.assertTrue(b.ping())

    def test_unsubscribe(self):
        a = self.client("a")
        a.subscribe("u/#", 0)
        a.unsubscribe("u/#")
        a.publish("u/x", "m")
        self.assertIsNone(a.wait_message(0.3))

    def test_refused_filter(self):
        a = self.client("a")
        self.assertEqual(a.subscribe("refused/x", 1), 128)

    def test_passwords(self):
        broker = mb.Broker(users={"ann": b"right"}, anonymous=False)
        port = broker.listen()
        try:
            good = mb.Client(port, "g", username="ann", password=b"right")
            self.assertEqual(good.connack["code"], 0)
            good.disconnect()
            bad = mb.Client(port, "b", username="ann", password=b"wrong")
            self.assertEqual(bad.connack["code"], 4)
            bad.drop()
            nobody = mb.Client(port, "n")
            self.assertEqual(nobody.connack["code"], 5)
            nobody.drop()
        finally:
            broker.close()

    def test_keepalive(self):
        b = self.client("b")
        b.subscribe("ka/#", 0)
        t0 = time.time()
        a = self.client("ka", keepalive=1, will=("ka/will", b"timed out", 0, False))
        self.assertTrue(a.wait_closed(5))
        self.assertGreater(time.time() - t0, 1.2)
        self.assertEqual(b.wait_message(5)["data"], b"timed out")

    def test_big_message(self):
        a = self.client("a")
        a.subscribe("big", 1)
        data = bytes(range(256)) * 2048        # 512 KB, every byte value
        a.publish("big", data, qos=1)
        self.assertEqual(a.wait_message(10)["data"], data)

    def test_protocol_fault_closes(self):
        a = self.client("a")
        a.stream.write(b"\x36\x05\x00\x01a\x00\x01")      # a publish with qos 3
        self.assertTrue(a.wait_closed(5))
        time.sleep(0.1)
        self.assertEqual(len(self.broker.faults), 1)
        self.assertIn("qos 3", self.broker.faults[0])

    def test_record(self):
        a = self.client("rec")
        a.publish("rec/x", "m", qos=1)
        got = self.broker.packets(client="rec", kind="publish")
        self.assertEqual(len(got), 1)
        self.assertEqual(got[0]["raw"], b"\x32\x0a\x00\x05rec/x\x00\x01m")
        self.assertEqual([p["type"] for p in self.broker.packets(client="rec", direction="out")],
                         ["connack", "puback"])


class Modes(BrokerCase):
    def raw(self, mode, transport="tcp"):
        port = self.broker.listen(mode, transport)
        s = socket.create_connection(("127.0.0.1", port), timeout=5)
        return s, port

    def test_silent(self):
        s, _ = self.raw("silent")
        s.sendall(mb.encode({"type": "connect", "clientId": "x"}))
        s.settimeout(0.5)
        with self.assertRaises(socket.timeout):
            s.recv(10)
        s.close()

    def test_refuse(self):
        for code in (1, 2, 3, 4, 5):
            port = self.broker.listen("refuse:%d" % code)
            c = self.client("x", port=port)
            self.assertEqual(c.connack["code"], code)
            self.assertTrue(c.wait_closed(5))

    def test_closing(self):
        s, _ = self.raw("closing")
        s.sendall(mb.encode({"type": "connect", "clientId": "x"}))
        self.assertEqual(s.recv(10), b"")
        s.close()

    def test_garbage(self):
        s, _ = self.raw("garbage")
        s.sendall(mb.encode({"type": "connect", "clientId": "x"}))
        self.assertTrue(s.recv(100).startswith(b"HTTP/1.1 400"))
        s.close()

    def test_fragment(self):
        port = self.broker.listen("fragment")
        a = self.client("a", port=port)
        a.subscribe("f/#", 2)
        a.publish("f/x", b"x" * 300, qos=2)
        self.assertEqual(a.wait_message(10)["data"], b"x" * 300)

    def test_noping(self):
        port = self.broker.listen("noping")
        a = self.client("a", port=port)
        a.stream.write(mb.encode({"type": "pingreq"}))
        time.sleep(0.3)
        self.assertEqual(a.acks, [])
        a.publish("still/alive", "m", qos=1)       # everything else is answered

    def test_late(self):
        """Only the two answers are late, and by no less than is said."""
        port = self.broker.listen("late")
        started = time.time()
        a = self.client("a", port=port)
        self.assertGreaterEqual(time.time() - started, mb.LATE)
        started = time.time()
        self.assertTrue(a.ping())
        self.assertGreaterEqual(time.time() - started, mb.LATE)
        a.publish("still/alive", "m", qos=1)

    def test_late_waits_for_a_silent_client(self):
        # with keepAlive 1 a silent client is dropped after 1.5 seconds
        # (test_keepalive); this broker gives a busy app more time than that
        a = self.client("a", port=self.broker.listen("late"), keepalive=1)
        self.assertFalse(a.wait_closed(2.5))
        self.assertEqual(self.broker.events("keepalive-timeout"), [])

    def test_qos1(self):
        """No QoS 2, as RabbitMQ has none: 1 is granted for it, and a
        message sent at 2 is answered with a PUBACK and passed on at 1."""
        port = self.broker.listen("qos1")
        a = self.client("a", port=port)
        self.assertEqual(a.subscribe("one/#", 2), 1)
        self.assertEqual(a.subscribe("none/#", 0), 0)
        b = self.client("b", port=port)
        b.stream.write(mb.encode({"type": "publish", "topic": "one/x", "data": b"m", "qos": 2, "id": 7}))
        b.wait_ack("puback", 7)
        m = a.wait_message(5)
        self.assertEqual((m["topic"], m["data"], m["qos"]), ("one/x", b"m", 1))
        b.publish("one/y", "n", qos=1)
        self.assertEqual(a.wait_message(5)["data"], b"n")
        self.no_faults()

    def test_mute_ends_nothing(self):
        # with keepAlive 1 a silent client is dropped after 1.5 seconds
        # (test_keepalive); a muted connection is the client's to end
        a = self.client("a", port=self.broker.listen("inject"), keepalive=1)
        a.publish("$test/mute", b"")
        self.until(lambda: self.broker.events("muted"))
        self.assertFalse(a.wait_closed(2.5))
        self.assertEqual(self.broker.events("keepalive-timeout"), [])

    def test_inject_and_drop(self):
        port = self.broker.listen("inject")
        a = self.client("a", port=port)
        a.publish("$test/inject", mb.encode({"type": "publish", "topic": "made/up", "data": b"x"}))
        self.assertEqual(a.wait_message(5)["topic"], "made/up")
        a.publish("$test/drop", b"")
        self.assertTrue(a.wait_closed(5))


    def test_sleep(self):
        # what is sent to a connection that is not reading waits; when the
        # broker reads again, all of it is there
        a = self.client("a", port=self.broker.listen("inject"))
        data = bytes(range(256)) * 16000
        started = time.time()
        a.publish("$test/sleep", "700")
        a.publish("s/large", data)
        a.disconnect()
        for _ in range(200):
            got = [p for p in self.broker.packets(client="a", kind="publish") if p["topic"] == "s/large"]
            if got and self.broker.packets(client="a", kind="disconnect"):
                break
            time.sleep(0.05)
        self.assertEqual([len(p["data"]) for p in got], [len(data)])
        self.assertEqual(got[0]["data"], data)
        self.assertGreater(time.time() - started, 0.6)

    def test_cut(self):
        # What comes next is cut off in its middle, however late it comes:
        # the order waits for its beginning, and not for a time.
        a = self.client("a", port=self.broker.listen("inject"))
        a.publish("$test/cut", "100")
        time.sleep(0.5)
        self.assertFalse(a.closed)
        with self.assertRaises(OSError):
            for _ in range(20):
                a.publish("s/large", b"x" * 8000000)
        self.assertTrue(a.wait_closed(10))
        self.assertEqual([p["topic"] for p in self.broker.packets(client="a", kind="publish")], ["$test/cut"])
        self.assertEqual(len(self.broker.events("dropped")), 1)

    def test_wsclose(self):
        port = self.broker.listen("inject", "ws")
        a = self.client("a", port=port, ws=True, connect=False)
        a.stream.write(mb.encode({"type": "connect", "clientId": "a", "cleanSession": True, "keepAlive": 30}))
        self.assertEqual(a.read_packet()["type"], "connack")
        a.publish("$test/wsclose", b"\x0f\xa1out of service")
        fin, opcode, payload = a.stream.read_frame()
        self.assertEqual((fin, opcode, payload), (True, 8, b"\x0f\xa1out of service"))
        # the answer to it is the last frame of all: a browser calls the
        # connection broken when another one follows
        a.stream.write_close(payload[:2])
        self.assertRaises(EOFError, a.stream.read_frame)
        a.drop()


class WebSockets(BrokerCase):
    def test_ws(self):
        port = self.broker.listen(transport="ws")
        a = self.client("a", port=port, ws=True)
        a.subscribe("w/#", 1)
        # over 65536 bytes: two frames on the way there, and one with the
        # 8-byte length on the way back
        data = bytes(range(256)) * 300
        frames = a.stream.frames
        a.publish("w/x", data, qos=1)
        self.assertEqual(a.wait_message(10)["data"], data)
        self.assertEqual(a.stream.frames - frames, 2)      # the message and its PUBACK
        a.publish("w/y", b"y" * 200, qos=0)   # 126..65535: the 2-byte length
        self.assertEqual(a.wait_message(10)["data"], b"y" * 200)
        self.assertEqual(a.stream.faults, [])
        self.no_faults()

    def test_ws_pieces(self):
        port = self.broker.listen("ws-pieces", "ws")
        a = self.client("a", port=port, ws=True)
        a.subscribe("w/#", 2)
        a.publish("w/x", b"0123456789" * 50, qos=2)
        self.assertEqual(a.wait_message(10)["data"], b"0123456789" * 50)
        self.assertEqual(a.stream.faults, [])

    def test_the_largest_frame(self):
        # one frame of MAX_FRAME bytes is taken; one of a byte more ends the
        # connection, and the record says how large it was
        a = self.client("a", port=self.broker.listen(transport="ws"), ws=True)

        def send(size, pid):
            p = {"type": "publish", "topic": "w/x", "qos": 1, "id": pid, "data": b""}
            # the packet's length takes three bytes here, not the one it
            # takes when the message is empty
            p["data"] = b"x" * (size - len(mb.encode(p)) - 2)
            packet = mb.encode(p)
            self.assertEqual(len(packet), size)
            a.stream.stream.write(mb.ws_frame(2, packet, mask=b"\x01\x02\x03\x04"))

        send(mb.MAX_FRAME, 1)
        a.wait_ack("puback", 1)
        self.assertEqual(self.broker.events("ws-large"), [])
        send(mb.MAX_FRAME + 1, 2)
        self.assertTrue(a.wait_closed(5))
        self.assertEqual([(e["client"], e["size"]) for e in self.broker.events("ws-large")],
                         [("a", mb.MAX_FRAME + 1)])
        self.assertEqual(len(self.broker.packets(client="a", kind="publish")), 1)

    def test_unmasked_client_frame_is_a_fault(self):
        port = self.broker.listen(transport="ws")
        a = self.client("a", port=port, ws=True)
        a.stream.stream.write(mb.ws_frame(2, mb.encode({"type": "pingreq"})))   # no mask
        self.assertTrue(a.ping())
        self.assertEqual(len(self.broker.faults), 1)
        self.assertIn("a client frame that is not masked", self.broker.faults[0])

    def answer(self, mode):
        port = self.broker.listen(mode, "ws")
        s = socket.create_connection(("127.0.0.1", port), timeout=5)
        s.sendall(b"GET /mqtt HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\n"
                  b"Connection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                  b"Sec-WebSocket-Protocol: mqtt\r\nSec-WebSocket-Version: 13\r\n\r\n")
        data = b""
        while b"\r\n\r\n" not in data:
            chunk = s.recv(4096)
            if not chunk:
                break
            data += chunk
        s.close()
        return data.decode()

    def test_handshake_answers(self):
        good = self.answer("ok")
        self.assertIn("101", good.split("\r\n")[0])
        # RFC 6455's own example key and its answer
        self.assertIn("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", good)
        self.assertIn("Sec-WebSocket-Protocol: mqtt", good)
        self.assertIn("404", self.answer("ws-404").split("\r\n")[0])
        self.assertNotIn("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", self.answer("ws-badaccept"))
        self.assertNotIn("Sec-WebSocket-Protocol", self.answer("ws-noprotocol"))
        self.assertIn("Sec-WebSocket-Protocol: chat", self.answer("ws-wrongprotocol"))
        self.no_faults()

    def test_bad_request_is_a_fault(self):
        port = self.broker.listen(transport="ws")
        s = socket.create_connection(("127.0.0.1", port), timeout=5)
        s.sendall(b"GET /mqtt HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                  b"Sec-WebSocket-Key: short\r\nSec-WebSocket-Version: 13\r\n\r\n")
        s.recv(4096)
        s.close()
        time.sleep(0.2)
        text = " ".join(self.broker.faults)
        self.assertIn("Sec-WebSocket-Key", text)
        self.assertIn("does not offer the mqtt protocol", text)


class Tls(BrokerCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.mkdtemp(prefix="mqttxt-certs-")
        cls.certs = mb.make_certs(cls.folder)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.folder, ignore_errors=True)

    def test_good(self):
        port = self.broker.listen(transport="tls", ctx=self.certs["good"])
        a = self.client("a", port=port, ctx=mb.client_context(self.certs["ca"]))
        a.publish("t/x", "m", qos=1)

    def test_late_tls(self):
        port = self.broker.listen("late-tls:0.4", "tls", self.certs["good"])
        started = time.time()
        self.client("a", port=port, ctx=mb.client_context(self.certs["ca"]))
        self.assertGreaterEqual(time.time() - started, 0.4)

    def test_wss(self):
        port = self.broker.listen(transport="wss", ctx=self.certs["good"])
        a = self.client("a", port=port, ctx=mb.client_context(self.certs["ca"]), ws=True)
        a.subscribe("t/#", 1)
        a.publish("t/x", "m", qos=1)
        self.assertEqual(a.wait_message(5)["data"], b"m")

    def test_wrong_name(self):
        port = self.broker.listen(transport="tls", ctx=self.certs["wrong"])
        with self.assertRaises(ssl.SSLCertVerificationError) as cm:
            mb.Client(port, "a", ctx=mb.client_context(self.certs["ca"]))
        self.assertIn("Hostname mismatch", str(cm.exception))

    def test_untrusted(self):
        port = self.broker.listen(transport="tls", ctx=self.certs["stray"])
        with self.assertRaises(ssl.SSLCertVerificationError):
            mb.Client(port, "a", ctx=mb.client_context(self.certs["ca"]))

    def test_address_and_no_common_name(self):
        # the two certificates the engine run needs Python's verdict on:
        # one for an IP address, one that names another host in its
        # subjectAltName and has no common name at all
        port = self.broker.listen(transport="tls", ctx=self.certs["ip"])
        ctx = mb.client_context(self.certs["ca"])
        raw = socket.create_connection(("127.0.0.1", port), timeout=5)
        with ctx.wrap_socket(raw, server_hostname="127.0.0.1") as tls:
            self.assertEqual(tls.getpeercert()["subjectAltName"], (("IP Address", "127.0.0.1"),))
        port = self.broker.listen(transport="tls", ctx=self.certs["nocn"])
        with self.assertRaises(ssl.SSLCertVerificationError) as cm:
            mb.Client(port, "a", ctx=mb.client_context(self.certs["ca"]))
        self.assertIn("Hostname mismatch", str(cm.exception))
        unchecked = mb.client_context(self.certs["ca"])
        unchecked.check_hostname = False
        raw = socket.create_connection(("127.0.0.1", port), timeout=5)
        with unchecked.wrap_socket(raw) as tls:
            cert = tls.getpeercert()
        names = [value for rdn in cert["subject"] for key, value in rdn if key == "commonName"]
        self.assertEqual(names, [], "the certificate has no common name")
        self.assertEqual(cert["subjectAltName"], (("DNS", "other.example.test"),))

    def test_spki_hash(self):
        # The page run tells Chromium to accept the good certificate's KEY
        # by this hash, so it must be the hash of the key and of nothing
        # else. Read here a second way: the SubjectPublicKeyInfo cut out of
        # the certificate's DER by hand, with no openssl in between.
        def spki(pem_path):
            with open(pem_path, encoding="ascii") as f:
                der = ssl.PEM_cert_to_DER_cert(f.read())

            def tlv(data, at):
                # (tag, where the value starts, where it ends)
                size = data[at + 1]
                start = at + 2
                if size & 0x80:
                    count = size & 0x7F
                    size = int.from_bytes(data[start:start + count], "big")
                    start += count
                return data[at], start, start + size

            _, cert_at, _ = tlv(der, 0)            # Certificate
            _, at, _ = tlv(der, cert_at)           # tbsCertificate
            tag, _, end = tlv(der, at)
            if tag == 0xA0:                        # [0] version, when there
                at = end
            for _ in range(5):                     # serial, signature, issuer, validity, subject
                _, _, at = tlv(der, at)
            _, _, end = tlv(der, at)               # subjectPublicKeyInfo, whole
            return der[at:end]

        for stem in ("good", "wrong", "stray"):
            want = base64.b64encode(hashlib.sha256(spki(self.certs[stem + "_cert"])).digest()).decode()
            self.assertEqual(mb.spki_hash(self.certs[stem + "_cert"]), want, stem)
        self.assertEqual(len(base64.b64decode(mb.spki_hash(self.certs["good_cert"]))), 32)
        self.assertNotEqual(mb.spki_hash(self.certs["good_cert"]), mb.spki_hash(self.certs["stray_cert"]))
        with self.assertRaises(RuntimeError):
            mb.spki_hash(os.path.join(self.folder, "no-such.pem"))


@unittest.skipUnless(shutil.which("mosquitto_pub") and shutil.which("mosquitto_sub"),
                     "mosquitto_pub and mosquitto_sub are not installed")
class WithMosquittoClients(BrokerCase):
    """A client nobody here wrote, against this broker."""

    def test_pub_and_sub(self):
        sub = subprocess.Popen(["mosquitto_sub", "-h", "127.0.0.1", "-p", str(self.port),
                                "-t", "mc/#", "-q", "2", "-C", "3", "-F", "%t %q %p"],
                               stdout=subprocess.PIPE)
        try:
            deadline = time.time() + 5
            while not self.broker.packets(kind="subscribe") and time.time() < deadline:
                time.sleep(0.05)
            for q in (0, 1, 2):
                subprocess.run(["mosquitto_pub", "-h", "127.0.0.1", "-p", str(self.port),
                                "-t", "mc/%d" % q, "-q", str(q), "-m", "from mosquitto %d" % q],
                               check=True, timeout=10)
            out, _ = sub.communicate(timeout=10)
        finally:
            if sub.poll() is None:
                sub.kill()
        self.assertEqual(out.decode().splitlines(),
                         ["mc/0 0 from mosquitto 0", "mc/1 1 from mosquitto 1", "mc/2 2 from mosquitto 2"])
        self.no_faults()


if __name__ == "__main__":
    unittest.main(verbosity=1)

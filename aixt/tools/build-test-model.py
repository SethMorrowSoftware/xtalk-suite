#!/usr/bin/env python3
"""build-test-model.py - the tiny language model the tests load, made here.

    python3 tools/build-test-model.py           write tests/fixtures/tiny.gguf
    python3 tools/build-test-model.py --check   make it in memory and compare
                                                (a gate: the committed file
                                                is what this script writes)

WHY A MODEL OF OUR OWN
    Every real model is megabytes to gigabytes, comes from a web site, and
    carries its own licence. The smoke and fuzz tests, the engine self-test
    and the sanitizer lane need one that is small, made from nothing, and the
    same bytes every time, so a failure is never "the download changed". This
    is that model: a llama-architecture network of two layers and 32 numbers
    a token, with a vocabulary of the byte tokens, a few letters and the
    ChatML markers, and RANDOM weights from a fixed seed. Its words are
    nonsense; every call it goes through is real (llama.cpp reads it,
    tokenises, decodes, samples, embeds and applies its chat template).
    What a model SAYS is tested with a real one, in native-aixt.yml.

THE FORMAT (GGUF version 3, llama.cpp's gguf.cpp is the reader)
    "GGUF", version, tensor count, key-value count; the key-values (a key is
    a length and UTF-8 bytes, then a type and the value); one line per
    tensor (name, dimensions with the fastest first, type, offset into the
    data); padding to 32 bytes; the tensors, each starting at a multiple of
    32. Every number is little-endian. Written with the standard library
    only: no numpy and no gguf package, so the gate runs anywhere.
"""

import argparse
import os
import random
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), "tests", "fixtures", "tiny.gguf")

ALIGN = 32
SEED = 20261130

# GGUF value types (gguf.h)
T_U32, T_I32, T_F32, T_BOOL, T_STR, T_ARR = 4, 5, 6, 7, 8, 9
# ggml tensor type
GGML_F32 = 0

N_EMBD, N_LAYER, N_HEAD, N_FF, N_CTX = 32, 2, 4, 64, 512

CHAT_TEMPLATE = (
    "{% for message in messages %}{{'<|im_start|>' + message['role'] + '\\n' + "
    "message['content'] + '<|im_end|>' + '\\n'}}{% endfor %}"
    "{% if add_generation_prompt %}{{ '<|im_start|>assistant\\n' }}{% endif %}")


def vocabulary():
    """(tokens, scores, types) of a SentencePiece-style vocabulary: unknown,
    begin and end, the two ChatML markers, the 256 byte tokens (so any text
    can be written), a word-start mark and the letters with and without it.
    Types: 1 normal, 2 unknown, 3 control, 6 byte."""
    toks, scores, types = [], [], []

    def add(text, kind, score=0.0):
        toks.append(text)
        types.append(kind)
        scores.append(score)

    add("<unk>", 2)
    add("<s>", 3)
    add("</s>", 3)
    add("<|im_start|>", 3)
    add("<|im_end|>", 3)
    for b in range(256):
        add("<0x%02X>" % b, 6)
    add("▁", 1, -1.0)
    for i, c in enumerate("etaoinshrdlucmfwypvbgkjqxz"):
        add("▁" + c, 1, -2.0 - i * 0.01)
        add(c, 1, -3.0 - i * 0.01)
    return toks, scores, types


def gstr(text):
    raw = text.encode("utf-8")
    return struct.pack("<Q", len(raw)) + raw


class Writer:
    def __init__(self):
        self.kv = []
        self.tensors = []

    def u32(self, key, value):
        self.kv.append(gstr(key) + struct.pack("<II", T_U32, value))

    def f32(self, key, value):
        self.kv.append(gstr(key) + struct.pack("<If", T_F32, value))

    def boolean(self, key, value):
        self.kv.append(gstr(key) + struct.pack("<IB", T_BOOL, 1 if value else 0))

    def text(self, key, value):
        self.kv.append(gstr(key) + struct.pack("<I", T_STR) + gstr(value))

    def array(self, key, kind, values):
        body = gstr(key) + struct.pack("<IIQ", T_ARR, kind, len(values))
        if kind == T_STR:
            body += b"".join(gstr(v) for v in values)
        elif kind == T_F32:
            body += struct.pack("<%df" % len(values), *values)
        elif kind == T_I32:
            body += struct.pack("<%di" % len(values), *values)
        else:
            raise ValueError(kind)
        self.kv.append(body)

    def tensor(self, name, dims, values):
        """dims fastest first, as ggml's ne[]; values row-major to match."""
        count = 1
        for d in dims:
            count *= d
        if len(values) != count:
            raise ValueError("%s: %d values for %r" % (name, len(values), dims))
        self.tensors.append((name, dims, struct.pack("<%df" % count, *values)))

    def bytes(self):
        out = bytearray(b"GGUF")
        out += struct.pack("<IQQ", 3, len(self.tensors), len(self.kv))
        for item in self.kv:
            out += item
        offset = 0
        offsets = []
        for name, dims, data in self.tensors:
            offsets.append(offset)
            offset += len(data)
            offset += (-offset) % ALIGN
        for (name, dims, data), at in zip(self.tensors, offsets):
            out += gstr(name) + struct.pack("<I", len(dims))
            out += struct.pack("<%dQ" % len(dims), *dims)
            out += struct.pack("<IQ", GGML_F32, at)
        out += b"\0" * ((-len(out)) % ALIGN)
        for name, dims, data in self.tensors:
            out += data
            out += b"\0" * ((-len(data)) % ALIGN)
        return bytes(out)


def build():
    toks, scores, types = vocabulary()
    n_vocab = len(toks)
    w = Writer()
    w.text("general.architecture", "llama")
    w.text("general.name", "aixt test model")
    w.u32("llama.context_length", N_CTX)
    w.u32("llama.embedding_length", N_EMBD)
    w.u32("llama.block_count", N_LAYER)
    w.u32("llama.feed_forward_length", N_FF)
    w.u32("llama.attention.head_count", N_HEAD)
    w.u32("llama.attention.head_count_kv", N_HEAD)
    w.u32("llama.rope.dimension_count", N_EMBD // N_HEAD)
    w.f32("llama.attention.layer_norm_rms_epsilon", 1e-5)
    w.u32("llama.vocab_size", n_vocab)
    w.text("tokenizer.ggml.model", "llama")
    w.array("tokenizer.ggml.tokens", T_STR, toks)
    w.array("tokenizer.ggml.scores", T_F32, scores)
    w.array("tokenizer.ggml.token_type", T_I32, types)
    w.u32("tokenizer.ggml.bos_token_id", 1)
    w.u32("tokenizer.ggml.eos_token_id", 4)
    w.u32("tokenizer.ggml.unknown_token_id", 0)
    w.boolean("tokenizer.ggml.add_bos_token", True)
    w.text("tokenizer.chat_template", CHAT_TEMPLATE)

    # Mersenne Twister from an integer seed and uniform() are the same
    # numbers on every Python 3, and each is rounded to a 32-bit float by
    # struct, so the file is the same bytes everywhere.
    rng = random.Random(SEED)

    def rand(count):
        return [rng.uniform(-0.8, 0.8) for _ in range(count)]

    def ones(count):
        return [1.0] * count

    w.tensor("token_embd.weight", [N_EMBD, n_vocab], rand(N_EMBD * n_vocab))
    for i in range(N_LAYER):
        p = "blk.%d." % i
        w.tensor(p + "attn_norm.weight", [N_EMBD], ones(N_EMBD))
        for part in ("attn_q", "attn_k", "attn_v", "attn_output"):
            w.tensor(p + part + ".weight", [N_EMBD, N_EMBD], rand(N_EMBD * N_EMBD))
        w.tensor(p + "ffn_norm.weight", [N_EMBD], ones(N_EMBD))
        w.tensor(p + "ffn_gate.weight", [N_EMBD, N_FF], rand(N_EMBD * N_FF))
        w.tensor(p + "ffn_up.weight", [N_EMBD, N_FF], rand(N_EMBD * N_FF))
        w.tensor(p + "ffn_down.weight", [N_FF, N_EMBD], rand(N_FF * N_EMBD))
    w.tensor("output_norm.weight", [N_EMBD], ones(N_EMBD))
    w.tensor("output.weight", [N_EMBD, n_vocab], rand(N_EMBD * n_vocab))
    return w.bytes(), n_vocab


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true",
                    help="compare the committed model with a fresh one, write nothing")
    ap.add_argument("--out", default=OUT, help="where to write (default tests/fixtures/tiny.gguf)")
    args = ap.parse_args()
    data, n_vocab = build()
    if args.check:
        try:
            with open(args.out, "rb") as fh:
                have = fh.read()
        except OSError as err:
            print("build-test-model: FAIL - %s: %s" % (args.out, err))
            return 1
        if have != data:
            print("build-test-model: FAIL - %s is not what this script writes "
                  "(%d bytes there, %d made): run it without --check and commit the result"
                  % (os.path.relpath(args.out), len(have), len(data)))
            return 1
        print("build-test-model: OK - tests/fixtures/tiny.gguf is this script's model "
              "(%d bytes, %d tokens)" % (len(data), n_vocab))
        return 0
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "wb") as fh:
        fh.write(data)
    print("build-test-model: wrote %s (%d bytes, %d tokens)" % (args.out, len(data), n_vocab))
    return 0


if __name__ == "__main__":
    sys.exit(main())

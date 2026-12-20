"""Makes basic-pitch.weights from Spotify Basic Pitch's nmp.onnx (Apache-2.0), which isn't in this repo:
https://github.com/spotify/basic-pitch  (basic_pitch/saved_models/icassp_2022/nmp.onnx)

    python extract_weights.py nmp.onnx basic-pitch.weights

Layout: "BPW1", then little-endian float32 values in the order src/songtomidi/internal/pitchmodel.cpp reads them.
The numbers are unchanged; only the container differs. Needs numpy."""
import struct
import sys

import numpy as np


def varint(b, i):
    r = s = 0
    while True:
        c = b[i]
        i += 1
        r |= (c & 127) << s
        s += 7
        if c < 128:
            return r, i


def message(b):
    i, out = 0, []
    while i < len(b):
        k, i = varint(b, i)
        field, wire = k >> 3, k & 7
        if wire == 0:
            v, i = varint(b, i)
        elif wire == 2:
            n, i = varint(b, i)
            v = b[i:i + n]
            i += n
        elif wire == 5:
            v = b[i:i + 4]
            i += 4
        else:
            v = b[i:i + 8]
            i += 8
        out.append((field, v))
    return out


def ints(v):
    if isinstance(v, int):
        return [v]
    i, out = 0, []
    while i < len(v):
        x, i = varint(v, i)
        out.append(x)
    return out


def tensor(b):
    dims, kind, name, raw, floats = [], 1, "", b"", []
    for f, v in message(b):
        if f == 1:
            dims += ints(v)
        elif f == 2:
            kind = v
        elif f == 4:
            floats += struct.unpack("<%df" % (len(v) // 4), v)
        elif f == 8:
            name = v.decode()
        elif f == 9:
            raw = v
    if kind != 1:
        return name, None
    return name, (np.frombuffer(raw, "<f4") if raw else np.array(floats, "<f4")).reshape(dims)


def main(src, dst):
    graph = [v for f, v in message(open(src, "rb").read()) if f == 7][0]
    tensors, convs, muls, adds = {}, [], [], []
    for f, v in message(graph):
        if f == 5:
            name, a = tensor(v)
            if a is not None:
                tensors[name] = a
    for f, v in message(graph):
        if f == 1:
            q = message(v)
            op = [z.decode() for k, z in q if k == 4][0]
            inputs = [z.decode() for k, z in q if k == 1]
            known = [tensors[x] for x in inputs if x in tensors]
            if op == "Conv":
                convs.append(known)
            elif op == "Mul" and known:
                muls.append(known[0])
            elif op == "Add" and known:
                adds.append(known[0])
    # Constant-Q filters (36 sines, 36 cosines, 256 long), the halving low-pass, one gain per bin
    out = [("cqt a", convs[0][0], (36, 1, 1, 256)), ("cqt b", convs[1][0], (36, 1, 1, 256)), ("low-pass", convs[2][0], (1, 1, 1, 256))]
    assert all(not np.any(c[1]) for c in convs[:26]), "the filter bank has no biases"
    out.append(("bin gain", [m for m in muls if m.size == 309][0], (309, 1, 1)))
    out.append(("norm scale", muls[-1], (1,)))
    out.append(("norm offset", adds[-1], (1,)))
    for shape in ((8, 8, 3, 39), (1, 8, 5, 5), (32, 1, 7, 7), (1, 32, 7, 3), (32, 8, 5, 5), (1, 33, 3, 3)):
        c = [c for c in convs if c[0].shape == shape]
        assert len(c) == 1, shape
        out += [("kernel", c[0][0], shape), ("bias", c[0][1], (shape[0],))]
    with open(dst, "wb") as f:
        f.write(b"BPW1")
        for name, a, shape in out:
            assert a.shape == shape, (name, a.shape)
            f.write(a.astype("<f4").tobytes())
    print(dst, sum(a.size for _, a, _ in out), "values")


if __name__ == "__main__":
    main(*sys.argv[1:3])

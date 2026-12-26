import numpy as np, struct, json, gzip, os
from pathlib import Path

os.chdir(Path(__file__).parent)


def quant(m):
    a = m.reshape(-1, 32)
    for i in range(0, len(a), 32768):
        x = a[i : i + 32768]
        mx = np.maximum(abs(x).max(1), 1e-10)
        best = np.full_like(mx, np.inf)
        out = np.zeros(len(x), dtype=[("s", "<f4"), ("q", "u1", 16)])
        for sign in [1, -1]:
            for div in [7.6, 8.5, 9.5]:
                s = sign * mx / div
                q = np.clip(np.rint(x / s[:, None]), -8, 7)
                s = (x * q).sum(1) / np.maximum((q * q).sum(1), 1)
                err = ((x - q * s[:, None]) ** 2).sum(1)
                mask = err < best
                best[mask] = err[mask]
                out["s"][mask] = s[mask]
                z = (q[mask] + 8).astype("u1")
                out["q"][mask] = z[:, :16] | (z[:, 16:] << 4)
        f.write(out.tobytes())


def norm(m):
    f.write(m.tobytes())


for mode in [2]:
    name = ["", "TALES", "LARGE"][mode]
    with gzip.open("../disc/" + name + ".S4", "wb", compresslevel=2) as f:
        f.write(b"SCD1")
        if mode == 1:
            fp = open("stories15M.bin", "rb")
            assert struct.unpack("7i", fp.read(28)) == (288, 768, 6, 6, 6, 32000, 256)

            def take(l, r, d):
                return np.fromfile(fp, "<f4", l * r * d).reshape(l, r, d)

            quant(take(1, 32000, 288))
            a = take(6, 1, 288)
            q, k, v, o = [take(6, 288, 288) for _ in range(4)]
            b = take(6, 1, 288)
            u = take(6, 768, 288)
            d = take(6, 288, 768)
            g = take(6, 768, 288)
            for i in range(6):
                norm(a[i])
                for m in [q, k, v, o]:
                    quant(m[i])
                norm(b[i])
                for m in [u, d, g]:
                    quant(m[i])
            norm(take(1, 1, 288))
            t = open("tokenizer.bin", "rb")
            t.read(4)
            for i in range(32000):
                sc, n = struct.unpack("fi", t.read(8))
                w = t.read(n)
                f.write(struct.pack("fi", sc, n) + w)
        else:
            fp = open("large/model.safetensors", "rb")
            meta = json.loads(fp.read(struct.unpack("Q", fp.read(8))[0]))
            offset = fp.tell()

            def get(name):
                info = meta["model." + name + ".weight"]
                lo, hi = info["data_offsets"]
                fp.seek(offset + lo)
                return (
                    (np.frombuffer(fp.read(hi - lo), "<u2").astype("u4") << 16)
                    .view("f4")
                    .reshape(info["shape"])
                )

            quant(get("embed_tokens"))
            for i in range(32):
                prefix = "layers.%d." % i
                norm(get(prefix + "input_layernorm"))
                for key in ["q", "k", "v", "o"]:
                    quant(get(prefix + "self_attn." + key + "_proj"))
                norm(get(prefix + "post_attention_layernorm"))
                for key in ["gate", "down", "up"]:
                    quant(get(prefix + "mlp." + key + "_proj"))
            norm(get("norm"))
            seq = list(range(33, 127)) + list(range(161, 173)) + list(range(174, 256))
            rest = [i for i in range(256) if i not in seq]
            inv = dict(
                zip(map(chr, seq + list(range(256, 256 + len(rest)))), seq + rest)
            )
            for w, i in sorted(
                json.load(open("tokenizer.json"))["model"]["vocab"].items(),
                key=lambda x: x[1],
            ):
                raw = bytes(inv[c] for c in w)
                f.write(struct.pack("fi", -i, len(raw)) + raw)
    print(name, os.stat("../disc/" + name + ".S4").st_size, flush=True)

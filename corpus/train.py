import torch as t, torch.nn.functional as F, numpy as np, struct, gzip, json, os, math
from pathlib import Path

t.set_num_threads(4)
t.manual_seed(33)
f = gzip.open("disc/SMOL.S4")
assert f.read(4) == b"SCD1"


def mat(r, d):
    a = np.frombuffer(f.read(r * d // 32 * 20), [("s", "<f4"), ("w", "u1", 16)])
    w = np.hstack([a["w"] & 15, a["w"] >> 4]).astype("f4") - 8
    return t.from_numpy((w * a["s"][:, None]).reshape(r, d))


def norm():
    return t.tensor(np.frombuffer(f.read(2304), "<f4"))


E = mat(49152, 576)
layers = [
    (
        norm(),
        mat(576, 576),
        mat(192, 576),
        mat(192, 576),
        mat(576, 576),
        norm(),
        mat(1536, 576),
        mat(576, 1536),
        mat(1536, 576),
    )
    for _ in range(30)
]
last = norm()
v = {}
for i in range(49152):
    s, n = struct.unpack("fi", f.read(8))
    w = f.read(n)
    if i >= 17:
        v[w] = i


def ids(text):
    a = [bytes([b]) for b in text.encode("ascii")]
    while len(a) > 1:
        k, j = min((v.get(a[j] + a[j + 1], 99999), j) for j in range(len(a) - 1))
        if k == 99999:
            break
        a[j : j + 2] = [a[j] + a[j + 1]]
    return [v[w] for w in a]


def features(a):
    x = E[a]
    n = a.size(1)
    phase = t.arange(n)[:, None] * 100000.0 ** (-t.arange(32) / 32.0)
    c = phase.cos()
    s = phase.sin()

    def rope(u):
        a, b = u.chunk(2, -1)
        return t.cat([a * c - b * s, b * c + a * s], -1)

    def norm(w):
        return F.rms_norm(x, (576,), w, eps=1e-5)

    def heads(w):
        return F.linear(z, w).unflatten(-1, (-1, 64)).transpose(1, 2)

    for A, Q, K, V, O, B, U, D, G in layers:
        z = norm(A)
        u = F.scaled_dot_product_attention(
            rope(heads(Q)),
            rope(heads(K)).repeat_interleave(3, 1),
            heads(V).repeat_interleave(3, 1),
            is_causal=True,
        )
        x = x + F.linear(u.transpose(1, 2).flatten(-2), O)
        z = norm(B)
        x = x + F.linear(F.silu(F.linear(z, U)) * F.linear(z, G), D)
    return norm(last)


def generate(data):
    inputs = []
    labs = []
    group = []
    for item in data:
        seq = ids(item["tag"] + ": ") + sum([ids(x) for x in item["spans"]], [])
        for i in range(0, min(240, len(seq) - 1), 80):
            row = seq[i : i + 81]
            n = len(row) - 1
            if n < 12:
                continue
            inputs.append(row[:-1] + [0] * (80 - n))
            labs.append(row[1:] + [-1] * (80 - n))
            group.extend([item["tag"]] * n)
    X = t.tensor(inputs)
    Y = t.tensor(labs)
    print(X.shape, flush=True)
    a = t.cat([features(x) for x in X.split(12)])
    return a[Y != -1], Y[Y != -1], np.array(group)


items = json.load(open("corpus/data.json"))
X, y, g = generate([u for u in items if u["split"] == "train"])
Z, w, h = generate([u for u in items if u["split"] == "test"])
print(
    "train",
    dict(zip(*np.unique(g, return_counts=True))),
    "test",
    dict(zip(*np.unique(h, return_counts=True))),
    flush=True,
)
t.save((X, y, g, Z, w, h), "corpus/features.pt")
A = t.nn.Parameter(t.randn(16, 576) * 0.025)
B = t.nn.Parameter(t.zeros(576, 16))
opt = t.optim.AdamW([A, B], lr=0.00065)


def delta(x):
    return F.linear(t.tanh(F.linear(x, A)), B)


def evaluate(r):
    with t.no_grad():
        return t.cat(
            [
                F.cross_entropy((x + r * delta(x)) @ E.T, z, reduction="none")
                for x, z in zip(Z.split(256), w.split(256))
            ]
        )


base = evaluate(0)
best = base.mean().item()
print("base", best, flush=True)
for ep in range(4):
    for batch in t.randperm(len(y)).split(256):
        x = X[batch]
        u = delta(x)
        loss = F.cross_entropy((x + u) @ E.T, y[batch]) + 0.2 * u.square().mean()
        opt.zero_grad()
        loss.backward()
        t.nn.utils.clip_grad_norm_([A, B], 1)
        opt.step()
    for ratio in [0.35, 0.7, 1.0]:
        loss = evaluate(ratio)
        detail = {
            k: round((loss - base)[h == k].mean().item(), 5) for k in sorted(set(h))
        }
        print(ep, ratio, loss.mean().item(), detail, flush=True)
        if loss.mean().item() < best:
            best = loss.mean().item()
            Path("disc/STUDY.BIN").write_bytes(
                b"SBL1"
                + A.detach().numpy().tobytes()
                + (B.detach().numpy() * ratio).tobytes()
            )
            Path("corpus/result").write_text(
                str((ep, ratio, base.mean().item(), best, detail))
            )

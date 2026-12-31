#!/usr/bin/env python3
"""Zufallsvergleich der eigenen Krypto (test_wpa_crypto -z) mit einer unabhaengigen Umsetzung: hashlib, hmac und cryptography (OpenSSL)."""
import hashlib, hmac, os, random, subprocess, sys
from cryptography.hazmat.primitives.keywrap import aes_key_wrap

R = random.Random(80211)
rb = lambda n: bytes(R.randrange(256) for _ in range(n))
hx = lambda b: b.hex() or "-"
q, want = [], []


def add(kind, a, b, n, res):
    q.append(f"{kind} {hx(a)} {hx(b)} {n}")
    want.append(res)


def prf(k, d, n):
    o = b"".join(hmac.new(k, b"Pairwise key expansion\0" + d + bytes([i]), "sha1").digest() for i in range(n // 20 + 1))
    return o[:n]


for i in range(1200):
    d = rb(R.randrange(300) if i > 200 else i)
    add("s", d, b"", 0, hashlib.sha1(d).hexdigest())
    k = rb(R.randrange(1, 65))
    add("h", k, d, 0, hmac.new(k, d, "sha1").hexdigest())
    d = rb(R.randrange(1, 120)); n = R.randrange(1, 81)
    add("f", k, d, n, prf(k, d, n).hex())
    k = rb(16); d = rb(8 * R.randrange(2, 60)); w = aes_key_wrap(k, d)
    if i % 3 == 2:
        w = bytearray(w); w[R.randrange(len(w))] ^= 1 << R.randrange(8)
        add("u", k, bytes(w), 0, "-")
    else:
        add("u", k, w, 0, d.hex())
for i in range(int(sys.argv[2])):
    pw = bytes(R.randrange(32, 127) for _ in range(R.randrange(8, 64))); ss = rb(R.randrange(1, 33))
    add("p", pw, ss, 0, hashlib.pbkdf2_hmac("sha1", pw, ss, 4096, 32).hex())
got = subprocess.run([sys.argv[1], "-z"], input="\n".join(q) + "\n", capture_output=True, text=True, check=True).stdout.split("\n")[:-1]
bad = sum(a != b for a, b in zip(got, want))
for a, b, c in zip(q, got, want):
    if b != c:
        print("ABWEICHUNG", a[:60], b[:40], c[:40]); break
print(f"test_wpa_crypto.py: {len(q)} Vergleiche mit Python/OpenSSL, {bad} Abweichungen")
sys.exit(bad != 0 or len(got) != len(q))

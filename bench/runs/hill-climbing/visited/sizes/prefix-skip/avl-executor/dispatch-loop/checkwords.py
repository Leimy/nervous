#!/usr/bin/env python3
"""Check the *linked* arm64 images. Run beside symbols.txt with the run directory as argv[1]."""
import struct
import sys
from pathlib import Path

path = Path(sys.argv[1])
symbols = {}
for line in Path("symbols.txt").read_text().splitlines():
    fields = line.split()
    if len(fields)==1:
        cur = symbols[fields[0]] = {}
    else:
        cur[fields[2]] = int(fields[0],16)

def changes(left,right):
    a,b=((path/name).read_bytes() for name in (left,right))
    assert len(a)==len(b) and symbols[left]==symbols[right]
    # 9front arm64's text starts at 0x10028 after the 40-byte header.
    lo = symbols[left]["run"] - 0x10000
    hi = symbols[left]["nvexecrun"] - 0x10000
    assert a[:lo]==b[:lo] and a[hi:]==b[hi:]
    return [(i,struct.unpack_from("<I",a,i)[0],struct.unpack_from("<I",b,i)[0])
            for i in range(lo,hi,4) if a[i:i+4]!=b[i:i+4]]

for stem in ("end","start32","start96","inner"):
    d=changes(stem+"0",stem+"1")
    assert len(d)>100
    for _,a,b in d:
        result=a
        for shift in (0,5,10,16):
            mask=31<<shift
            x=(a&mask)>>shift
            if (a&mask)!=(b&mask):
                y={18:20,19:18,20:19}[x]
                result=(result&~mask) | (y<<shift)
        assert result==b
    print(stem, len(d), "changed words, only GPR number fields; all other bytes identical")

for binary,probe,reg in [("oldexec","old-res",18),("stock","new-res",19)]:
    d=changes(binary,probe)
    assert len(d)==3
    for _,a,b in d:
        assert a&0xffc00000==0xf9400000 and ((a>>5)&31)==31
        assert b&0xffe0ffe0==0xaa0003e0 and ((b>>16)&31)==reg and (a&31)==(b&31)
    print(binary,"three SP loads became register moves at the same addresses; all other bytes identical")
for a,b in (("old0","new4"),("old96","new100")):
    assert all(symbols[a][s]==symbols[b][s] for s in ("run","nvexecrun"))
    print(a,b,"matched run / next function",hex(symbols[a]["run"]),hex(symbols[a]["nvexecrun"]))

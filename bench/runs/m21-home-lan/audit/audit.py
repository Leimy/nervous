from collections import Counter
from pathlib import Path
import re, statistics

def load_samples(files):
    rows = {}
    for file in files:
        for line in Path(file).read_text().splitlines()[1:]:
            rep, chunk, mode, duration = line.split()
            key = (int(rep),int(chunk),mode)
            assert key not in rows
            rows[key] = float(duration)
    return rows

small=load_samples(['wall.txt','extra-small.txt'])
large=load_samples(['wall250.txt','more250.txt','fine.txt'])
expected=Counter()
for (rows,limit,size) in ((small,10000,88),(large,250000,90)):
    assert len(rows)==size
    for rep,k,mode in rows:
        expected.update((lo,min(limit,lo+k-1)) for lo in range(2,limit+1,k))
for _ in range(2):
    expected.update((lo,min(100,lo+19)) for lo in range(2,101,20))
prime=bytearray(b'\x01')*250001
prime[:2]=bytes(2)
for d in range(2,501):
    if prime[d]:
        prime[d*d::d]=bytes(len(prime[d*d::d]))
prefix=[0]
for value in prime: prefix.append(prefix[-1]+value)
actual=Counter()
for file in ('arm64.log','amd64.log'):
    count=0
    for line in Path(file).read_text().splitlines():
        m=re.fullmatch(r"\$\{'computed, (\d+), (\d+), (\d+)\}",line)
        if not m: continue
        lo,hi,total=map(int,m.groups())
        assert prefix[hi+1]-prefix[lo]==total,(file,line)
        actual[lo,hi]+=1
        count+=1
    print(file,count,'verified chunks including smoke tests')
assert actual==expected, (actual-expected,expected-actual)
print('All ranges and counts verified across 178 timed runs and two smoke runs.')

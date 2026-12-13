import sys
from statistics import median
from collections import Counter
short = '--short' in sys.argv
tagged = short or '--tagged' in sys.argv
rows = [l.split() for l in open('short.limb' if short else 'tagged.limb' if tagged else 'limb.tsv')]
mac = [l.split() for l in open('tagged.mac' if tagged else 'mac.tsv')]
assert len(rows)==(100 if tagged else 150) and len(mac)==75
for t in (['main','part2'] if tagged else ['count','main','part2']):
    pairs=[]
    for i in range(25):
        x,y=sorted([r for r in rows if r[:2]==[str(i),t]],key=lambda r:r[2])
        [z]=[r for r in mac if r[:2]==[str(i),t]]
        assert x[2]=='0' and y[2]=='1' and x[3]==y[3]==z[2] and x[6]==y[6]
        if tagged:
            assert x[5:8] == y[5:8] and int(x[10]) == 0
            assert (int(y[10]) > 0) == (t == 'part2' or short)
        if i:pairs.append([int(x[4])/1e6,int(y[4])/1e6,int(z[3])/1e6])
    off,on,erl=map(median,zip(*pairs))
    print(t,off,on,erl,on/erl,'paired change %',median(100*(y/x-1) for x,y,_ in pairs),'on wins',sum(x>y for x,y,_ in pairs))
    if tagged:
        print('gap closed %', 100*(off-on)/(off-erl))
        print('median paired saving (ms)', median(x-y for x,y,_ in pairs))
    print(Counter(tuple(r[5:]) for r in rows if r[1]==t and r[2]=='1').most_common(3))

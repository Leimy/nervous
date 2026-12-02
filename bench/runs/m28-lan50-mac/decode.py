from pathlib import Path
from collections import defaultdict
from statistics import median
import struct,runpy,csv,math,sys
root=Path(__file__).resolve().parent
cap=Path(sys.argv[1])
audit=runpy.run_path(str(root/'counter-load-report.py'))['audit']
port=49183

def streams(path):
    raw=path.read_bytes()
    formats={b'\xd4\xc3\xb2\xa1':('<',1000),b'\x4d\x3c\xb2\xa1':('<',1),b'\xa1\xb2\xc3\xd4':('>',1000),b'\xa1\xb2\x3c\x4d':('>',1)}
    endian,unit=formats[raw[:4]];link=struct.unpack_from(endian+'I',raw,20)[0]&65535
    assert link==1,(path,link)
    pos=24; flows=defaultdict(lambda:[[],[]]);syns={}
    while pos<len(raw):
        sec,frac,n,full=struct.unpack_from(endian+'IIII',raw,pos);pos+=16
        pkt=raw[pos:pos+n];pos+=n
        assert len(pkt)==n
        if pkt[12:14]!=b'\x08\x00':continue
        ip=pkt[14:]; ih=(ip[0]&15)*4
        if ip[9]!=6:continue
        end=int.from_bytes(ip[2:4],'big'); tcp=ip[ih:end]
        src,dst,seq=struct.unpack_from('>HHI',tcp)
        assert port in (src,dst)
        direction=int(src==port);peerport=dst if direction else src
        peerip=ip[16:20] if direction else ip[12:16];key=(peerip,peerport)
        if tcp[13]&2:syns[key,direction]=seq
        h=(tcp[12]>>4)*4; size=end-ih-h
        if size:flows[key][direction].append((seq,tcp[h:],size,sec*10**9+frac*unit))
    out={}
    flow_order=sorted(flows.items(),key=lambda item:min(t for _,_,_,t in item[1][0]))
    for key,dirs in flow_order[:len(list((root/'lan50').glob('*-one')))]:
        decoded=[];hello=[];dups=[];first=min(t for _,_,_,t in dirs[0])
        for direction,segs in enumerate(dirs):
            base=(syns[key,direction]+1)%2**32
            bytes_seen={};times={};overlap=0
            for seq,pay,size,t in segs:
                start=(seq-base)%2**32
                if start in bytes_seen:overlap+=1
                for j,b in enumerate(pay,start):
                    if j in bytes_seen:assert bytes_seen[j]==b
                    else:bytes_seen[j]=b;times[j]=t
            data=bytes(bytes_seen[i] for i in range(max(bytes_seen)+1))
            assert data[:4]==(b'NVD1' if direction else b'NVA1')
            hello.append(data[4:20]); pos=20; indexed={}
            while pos<len(data):
                length=int.from_bytes(data[pos:pos+2],'big');end=pos+2+length
                assert length>0 and end<=len(data)
                val=data[pos+2:end];t=max(times[j] for j in range(pos,end));pos=end
                if not val.startswith(b'\x01\x0b\x02\x00\x04data'):continue
                assert val[9]==1 and val[18]==2
                inner=val[21:];arity=2+direction
                assert inner[0]==8+arity and len(inner)==1+9*arity
                nums=[]
                for i in range(1,len(inner),9):
                    assert inner[i]==1
                    nums.append(int.from_bytes(inner[i+1:i+9],'big',signed=True))
                rid=nums[1-direction];assert rid not in indexed
                indexed[rid]=(t,nums)
            decoded.append(indexed);dups.append(overlap)
        assert hello[0]==hello[1] and hello[0] not in out
        out[hello[0]]=(first,decoded,dups)
    return out
bridge=streams(cap/'bridge100.pcap');en=streams(cap/'en0.pcap')
assert bridge.keys()==en.keys()
result=[]
for rep,sid in enumerate(sorted(bridge,key=lambda k:bridge[k][0]),1):
    _,_,rows=audit(root/'lan50'/f'{rep}-one')
    _,(bq,br),bd=bridge[sid];_,(eq,er),ed=en[sid]
    assert rows.keys()==bq.keys()==br.keys()==eq.keys()==er.keys()
    print('trial',rep,'duplicate TCP payload segments',bd,ed)
    for i,r in rows.items():
        assert bq[i][1]==eq[i][1]==[r['op'],i] and br[i][1]==er[i][1]==[i,r['g'] if 'g' in r else 0,r['value']]
        a,b,c,d=bq[i][0],eq[i][0],er[i][0],br[i][0]
        rtt=r['done']-r['sent']
        result.append(dict(rep=rep,id=i,op=r['op'],rtt_ms=rtt/1e6,outbound_ms=(b-a)/1e6,
            en0_roundtrip_ms=(c-b)/1e6,inbound_ms=(d-c)/1e6,guest_residual_ms=(rtt-(d-a))/1e6))
with (root/'matched.csv').open('w') as f:
    w=csv.DictWriter(f,result[0]);w.writeheader();w.writerows(result)
for label,ls in [('all',result),('ordinary',[r for r in result if r['rtt_ms']<20]),('stalls',[r for r in result if r['rtt_ms']>=40])]:
    print(label,len(ls))
    if not ls:continue
    for k in list(ls[0])[3:]:
        v=sorted(r[k] for r in ls);print(k,*[round(a,3) for a in (min(v),median(v),v[math.ceil(.95*len(v))-1],max(v))])

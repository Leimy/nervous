from pathlib import Path
import csv,struct,sys,statistics,math,collections,runpy
root=Path(__file__).parent
audit=runpy.run_path(str(root/'counter-load-report.py'))['audit']
def quant(a,p):return sorted(a)[math.ceil(len(a)*p/100)-1]
def frames(path,port):
    streams=[[],[]];buf=path.read_bytes();pos=0
    while pos<len(buf):
        length,t=struct.unpack_from('>HQ',buf,pos);pos+=10
        pkt=buf[pos:pos+length];pos+=length
        assert len(pkt)==length
        if pkt[12:14]!=b'\x08\x00':continue
        ip=pkt[14:];ihl=(ip[0]&15)*4
        if ip[9]!=6:continue
        tcp=ip[ihl:int.from_bytes(ip[2:4],'big')];src,dst,seq=struct.unpack_from('>HHI',tcp)
        assert port in (src,dst)
        pay=tcp[(tcp[12]>>4)*4:]
        if pay:streams[int(src==port)].append((seq,pay,t))
    maps=[];dups=[]
    for direction,segs in enumerate(streams):
        data=bytearray();times=[];offset=min(x[0] for x in segs)
        duplicates=0
        for seq,pay,t in segs:
            start=seq-offset;overlap=len(data)-start
            assert overlap>=0,(path,'gap',overlap)
            if overlap:
                n=min(overlap,len(pay));assert data[start:start+n]==pay[:n];duplicates+=1
            fresh=pay[overlap:]; data.extend(fresh);times.extend([t]*len(fresh))
        assert data[:4] in (b'NVA1',b'NVD1'),(path,data[:4])
        pos=20;indexed={}
        while pos<len(data):
            size=int.from_bytes(data[pos:pos+2],'big');end=pos+2+size
            assert end<=len(data) and size>0
            body=data[pos+2:end];pos=end
            if not body.startswith(b'\x01\x0b\x02\x00\x04data'):continue
            assert body[9]==1 and body[18]==2
            val=body[21:];arity=2+direction
            assert val[0]==8+arity and len(val)==1+9*arity
            nums=[]
            for ix in range(arity):
                i=1+9*ix; assert val[i]==1
                nums.append(int.from_bytes(val[i+1:i+9],'big',signed=True))
            rid=nums[1-direction]
            assert rid not in indexed
            indexed[rid]=times[end-1]
        maps.append(indexed);dups.append(duplicates)
    return *maps,dups
def run(path):
    _,_,rows=audit(path);port=int((path/'addr').read_text().split('!')[-1])
    cq,ca,cldup=frames(path/'client.trace',port)
    sq,sa,svdup=frames(path/'server.trace',port)
    assert rows.keys()==cq.keys()==ca.keys()==sq.keys()==sa.keys()
    print(path.name,'repeated payload segments',cldup,svdup)
    times=[]
    for i,r in sorted(rows.items()):
        times.append(dict(rep=path.name,id=i,op=r['op'],scheduled=r['due'],sent=r['sent'],done=r['done'],
            end2end=(r['done']-r['due'])/1e6,pacing=(r['issued']-r['due'])/1e6,
            queue=(r['sent']-r['issued'])/1e6,rtt=(r['done']-r['sent'])/1e6,
            before=(cq[i]-r['sent'])/1e6,server=(sa[i]-sq[i])/1e6,after=(r['done']-ca[i])/1e6,
            wire=((ca[i]-cq[i])-(sa[i]-sq[i]))/1e6,
            forward=(sq[i]-cq[i])/1e6,reverse=(ca[i]-sa[i])/1e6))
    for i,r in enumerate(times):
        # Difference of differences: clock offset cancels against nearby ordinary requests.
        ref=[q for j,q in enumerate(times) if 0<abs(i-j)<=10 and q['rtt']<20]
        for k in ['forward','reverse']:
            r[k+'_excess']=r[k]-statistics.median(q[k] for q in ref)
    return times
if __name__=='__main__':
    data=sum([run(p) for p in sorted((root/'measured').glob('*-one'))],[])
    for label,subset in [('all',data),('fast',[r for r in data if r['rtt']<20]),('slow',[r for r in data if r['rtt']>=40])]:
        print(label,len(subset))
        if not subset:continue
        for k in ('rtt','before','server','after','wire','forward_excess','reverse_excess'):
            vals=[r[k] for r in subset];print(k,*(round(quant(vals,p),3) for p in [0.01,50,95,100]))
    with (root/'requests.csv').open('w') as f:
        w=csv.DictWriter(f,fieldnames=data[0]);w.writeheader();w.writerows(data)

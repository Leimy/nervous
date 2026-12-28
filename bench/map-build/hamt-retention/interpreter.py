import csv, os, re, subprocess
opts = "nervous_loopjit=1 nervous_avljit=1 nervous_direct=1 nervous_child=0 nervous_gcoffload=0 nervous_gcstress=0"
env={k:v for k,v in os.environ.items() if not k.startswith('nervous_')}
env.update(dict(i.split('=') for i in opts.split()))
with open("paired/trials.tsv") as f:
    for row in csv.DictReader(f,delimiter="\t"):
        if row["host"]!="mac" or row["round"]!="0" or row["trial"]!="1": continue
        i=["dense","spread","mixed","collision","prefix"].index(row["kind"])
        image="hretain" if row["mode"]=="hamt" else "retain"
        p=subprocess.run(["dev/build/darwin/nv-darwin","-p","1","-s","-X","images/"+image+".nvb","run",str(i),row["keep"],row["stride"]],capture_output=True,text=True,env=env,timeout=30)
        assert p.returncode==0 and p.stdout.strip()==row['answer'],p
        stats=re.search(r'^retain (.*)$',p.stderr,re.M).group(1).split()
        assert stats[12:15]==[row[k] for k in ("held","current","empty")],(row,stats)
        assert re.search(r" reductions (\d+)",p.stderr).group(1)==row["reductions"],(row,p.stderr)
        print("ok",row["kind"],row["mode"],row["keep"],row["stride"],row['answer'],row['reductions'],*stats[12:15])

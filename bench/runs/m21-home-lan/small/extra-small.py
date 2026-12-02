from pathlib import Path
import subprocess,time
runner='/Users/dave/srcs/9vz/vzrun/vzrun'
with open('extra-small.txt','x',buffering=1) as output:
 print('rep chunk mode host_seconds',file=output)
 for rep in range(4,12):
  for i,k in enumerate((1000,250,2500,25)):
   modes=('one','two') if (rep+i)%2 else ('two','one')
   for mode in modes:
    tag=f'{rep}.{k}.{mode}'
    p=subprocess.Popen([runner,'-t','450',f'cd /tmp/nervous && rc trial.rc {rep} {k} {mode}'],stdout=subprocess.PIPE,text=True)
    start=end=None
    valid=False
    for line in p.stdout:
     now=time.monotonic()
     line=line.strip()
     if line=='BEGIN '+tag:start=now
     elif line=='END '+tag:end=now
     elif line=='VALID '+tag:valid=True
     else:print(line,flush=True)
    if p.wait() or not valid or start is None or end is None:raise SystemExit('failed '+tag)
    print(rep,k,mode,round(end-start,3),file=output)
    print(tag,round(end-start,3),flush=True)

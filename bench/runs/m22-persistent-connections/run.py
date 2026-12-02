import subprocess,time
from pathlib import Path
runner='/Users/dave/srcs/9vz/vzrun/vzrun'
with open('host.txt','x',buffering=1) as output:
 print('rep chunk mode version seconds',file=output)
 for rep in range(1,6):
  for i,chunk in enumerate((1000,62500,25)):
   for mode in (('one','two') if (rep+i)%2 else ('two','one')):
    versions=(21,22) if (rep+i+(mode=='two'))%2 else (22,21)
    for v in versions:
     tag=f'{rep}.{chunk}.{mode}.{v}'
     p=subprocess.Popen([runner,'-t','180',f'cd /tmp/nervous/lan && rc trial.rc {rep} {chunk} {mode} {v}'],stdout=subprocess.PIPE,text=True)
     start=end=None
     valid=False
     for line in p.stdout:
      now=time.monotonic()
      if line.strip()=='BEGIN '+tag:start=now
      elif line.strip()=='END '+tag:end=now
      elif line.strip()=='VALID '+tag:valid=True
      else:print(line,flush=True)
     if p.wait() or not valid or start is None or end is None:raise SystemExit('failed '+tag)
     print(rep,chunk,mode,v,round(end-start,4),file=output)
     print(tag,round(end-start,4),flush=True)

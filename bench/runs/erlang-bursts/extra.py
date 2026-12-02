import csv, subprocess
from statistics import median
cases=[('arithmetic',1,'manyrings:work(1,700000,0)',1400000),('steady-ring',4,'manyrings:run()',400000)]
with open('extras.tsv','w') as f:
 w=csv.writer(f,delimiter='\t',lineterminator='\n')
 w.writerow(['case','trial','microseconds'])
 for name,n,expr,result in cases:
  code=('{module,manyrings}=code:ensure_loaded(manyrings),'
        f'lists:foreach(fun(_) -> {{T,{result}}}=timer:tc(fun() -> {expr} end),'
        'io:format("~p~n",[T]) end,lists:seq(1,13)),halt().')
  vals=list(map(int,subprocess.check_output(['erl','+S',f'{n}:{n}','-noshell','-eval',code],text=True).splitlines()))
  for i,x in enumerate(vals):w.writerow([name,i,x])
  print(name,'median measured us',median(vals[1:]))

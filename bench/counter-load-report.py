"""Audit and summarize counter-load.rc result directories (host Python 3)."""
import csv
import math
import re
import statistics
import struct
import sys
from pathlib import Path

def require(condition, message):
    if not condition:
        raise ValueError(message)

def percentile(xs, p):
    return sorted(xs)[math.ceil(p * len(xs) / 100) - 1]

def audit(path):
    mode, clients, split, crash, rate, total = (path / 'config').read_text().split()
    clients, split, crash, rate, total = map(int, (clients, split, crash, rate, total))
    rows = {}
    for line in (path / 'samples').read_text().splitlines():
        m = re.fullmatch(r"\$\{'(sample|crash), ([0-9, ]+)\}", line)
        if not m:
            require(line in ("'ok", "'load_ok"), (path, line))
            continue
        i, op, due, issued, sent, stamp, g, value = map(int, m[2].split(', '))
        failed = m[1] == 'crash'
        done = g if failed else stamp
        lane = i % clients
        target = lane if split else 0
        expected_crash = bool(crash and i == total // 2)
        expected_op = 2 if expected_crash else int((i // clients) % 2 == 0)
        require(i not in rows and op == expected_op and failed == expected_crash, (path, i, op))
        require(due <= issued <= sent <= stamp <= done, (path, i, 'clock'))
        if not failed:
            require(g == int(crash and target == 0 and i > total // 2), (path, i, 'generation'))
        rows[i] = dict(i=i, op=op, lane=lane, target=target, due=due, issued=issued,
                       sent=sent, down=stamp if failed else None, done=done, value=value)
    require(sorted(rows) == list(range(total)), (path, 'missing IDs'))
    for i, r in rows.items():
        require(r['due'] == rows[0]['due'] + i*(10**9//rate), (path, i, 'schedule'))
    for target, file in enumerate(('a.jnl', 'b.jnl')):
        data = (path / file).read_bytes()
        ids = [x[0] for x in struct.iter_unpack('>I', data)]
        expected = [i for i,r in rows.items() if r['target']==target and r['op'] in (1,2)]
        require(sorted(ids)==sorted(expected), (path, file, 'journal mismatch'))
        for count, i in enumerate(ids, 1):
            require(rows[i]['value']==count, (path,i,'committed or recovered count'))
        for i,r in rows.items():
            if r['target']==target:
                require(0<=r['value']<=len(ids), (path,i,'bad count'))
                if i>=clients:
                    require(r['value']>=rows[i-clients]['value'], (path,i,'backwards count'))
                if split or clients==1:
                    require(r['value']==1+(i//clients)//2, (path,i,'read value'))
    return mode, rate, rows

def write(out, headings, rows):
    with out.open('w',newline='') as f:
        w=csv.writer(f); w.writerow(headings); w.writerows(rows)

def main(out, dirs):
    out.mkdir(exist_ok=True)
    allrows = {}
    trials = []
    incidents = []
    overlap = []
    for directory in dirs:
        configs = sorted(directory.glob('*/config'))
        require(configs, (directory,'empty'))
        for config in configs:
            mode,rate,rows=audit(config.parent)
            rep=int(config.parent.name.split('-')[0])
            topo=directory.name
            key=(topo,rate,mode,rep)
            require(key not in allrows,key)
            allrows[key]=rows
            first=rows[0]['due']; last=max(r['done'] for r in rows.values())
            replies=sum(r['op']!=2 for r in rows.values())
            trials.append([*key,len(rows),replies,round(replies*1e9/(last-first),2)])
    summary=[]
    for topo,rate,mode in sorted({k[:3] for k in allrows}):
        group=[r for k,rs in allrows.items() if k[:3]==(topo,rate,mode) for r in rs.values()]
        hz=statistics.median(t[-1] for t in trials if t[:3]==[topo,rate,mode])
        for op,label in enumerate(('read','increment')):
            items=[r for r in group if r['op']==op]
            ms=lambda field,base,p: round(percentile([(r[field]-r[base])/1e6 for r in items],p),3)
            summary.append([topo,rate,mode,label,len(items),hz,
                            *[ms('done','due',p) for p in (50,95,99)],
                            ms('issued','due',95),ms('sent','issued',95),ms('done','sent',95)])
    for (topo,rate,mode,rep),rs in sorted(allrows.items()):
        if mode!='crash':
            continue
        ref=allrows[topo,rate,'split',rep]
        fault=next(r for r in rs.values() if r['op']==2)
        sibling=[r for r in rs.values() if r['target']==1 and r['due']<=fault['done'] and r['done']>=fault['sent']]
        sibling_replies = [r['done'] for r in rs.values() if r['target']==1 and r['done']>=fault['sent']]
        during = sum(t<=fault['done'] for t in sibling_replies)
        first_ms = round((min(sibling_replies)-fault['sent'])/1e6,3) if sibling_replies else ''
        incidents.append([topo,rate,rep,round((fault['down']-fault['sent'])/1e6,3),
                          round((fault['done']-fault['sent'])/1e6,3),len(sibling),during,first_ms])
        for r in sibling:
            control=ref[r['i']]
            overlap.append([topo,rate,rep,r['i'],r['op'],round((r['done']-r['due'])/1e6,3),
                            round((control['done']-control['due'])/1e6,3)])
    write(out/'trials.csv',['group','rate','mode','repeat','offers','replies','replies_per_s'],trials)
    write(out/'latency.csv',['group','rate','mode','operation','n','median_replies_per_s','p50_ms','p95_ms','p99_ms','issue_lag_p95_ms','client_queue_p95_ms','send_to_reply_p95_ms'],summary)
    write(out/'incidents.csv',['group','rate','repeat','fault_down_ms','replacement_reply_ms','overlapping_sibling_requests','sibling_replies_during_recovery','first_sibling_reply_ms'],incidents)
    write(out/'siblings.csv',['group','rate','repeat','id','operation','crash_ms','matched_control_ms'],overlap)
    print(f'{len(trials)} trials; {sum(t[4] for t in trials)} scheduled requests audited against journals')
if __name__=='__main__':
    main(Path(sys.argv[1]), [Path(p) for p in sys.argv[2:]])

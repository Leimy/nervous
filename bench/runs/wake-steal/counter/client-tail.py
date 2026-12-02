"""Decompose blocks 12 and 23 from the saved 450/s local counter experiment."""
from pathlib import Path
import csv
import math
import runpy
from statistics import mean
import sys

def decompose(rows):
    """Return per-request client intervals in nanoseconds, keyed by request ID."""
    history = [[], []]
    result = {}
    for i in sorted(rows):
        r = rows[i]
        lane = history[r['lane']]
        issued, sent, done = (r[k] for k in ('issued','sent','done'))
        assert not lane or lane[-1]['done'] <= sent
        remaining = max(0, lane[-1]['done'] - issued) if lane else 0
        # Several earlier requests can complete between issue and dispatch.
        reply_overlap = sum(max(0, prior['done'] - max(issued, prior['sent']))
                            for prior in lane if prior['done'] > issued)
        queue = sent - issued
        assert 0 <= reply_overlap <= remaining <= queue
        result[i] = dict(id=i, lane=r['lane'], late=issued-r['due'], queue=queue,
                         older_reply=reply_overlap, between_older=remaining-reply_overlap,
                         after_older=queue-remaining, own=done-sent, total=done-r['due'],
                         outstanding_at_issue=int(any(p['sent'] <= issued < p['done'] for p in lane)),
                         due=r['due'], issued=issued, sent=sent, done=done)
        assert result[i]['late'] + queue + result[i]['own'] == result[i]['total']
        lane.append(r)
    return result

def main(root, auditor, output):
    audit = runpy.run_path(str(auditor))['audit']
    records = []
    for block in (12,23):
        runs = {}
        for mode in ('sender','base'):
            folder = root/'trials'/f'{block}.{mode}'
            assert (folder/'config').read_text().split() == ['split','2','1','0','450','480']
            case, rate, rows = audit(folder)
            assert len(rows)==480 and (case,rate)==('split',450)
            runs[mode] = decompose(rows)
        selected = [i for i,r in runs['sender'].items() if r['total']>20_000_000]
        for mode, rows in runs.items():
            ordered = sorted(rows.values(),key=lambda r:r['total'])
            print(block,mode,'trial p99 ms',ordered[math.ceil(.99*len(ordered))-1]['total']/1e6)
            cohort = [rows[i] for i in selected]
            first, last = (405, 422) if block == 12 else (365, 396)
            print('issue gap, catch-up span (ms)',
                  (rows[first]['issued']-rows[first-1]['issued'])/1e6,
                  (rows[last]['issued']-rows[first]['issued'])/1e6)
            print('whole-trial means (ms)', {k: round(mean(r[k] for r in rows.values())/1e6,3)
                  for k in ('late','queue','older_reply','own','total')})
            print('selected IDs',selected, 'already in flight on this lane',
                  sum(r['outstanding_at_issue'] for r in cohort))
            print('matched means (ms)',{k:round(mean(r[k] for r in cohort)/1e6,3)
                  for k in ('late','queue','older_reply','between_older','after_older','own','total')})
            for r in rows.values():
                records.append(dict(block=block,mode=mode,selected=int(r['id'] in selected),**r))
    with output.open('w',newline='') as f:
        w=csv.DictWriter(f,records[0].keys())
        w.writeheader()
        w.writerows(records)

if __name__ == '__main__':
    main(*(Path(s) for s in sys.argv[1:]))

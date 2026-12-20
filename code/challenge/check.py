"""Check the two user workloads and derive metrics from QEMU output."""
from pathlib import Path
import re, sys
root = Path(sys.argv[1])
modes = dict(default_sched_class='RR_scheduler', fifo_class='FIFO',
             sjf_class='SJF', hrrn_class='HRRN', priority_class='Priority',
             srtf_class='SRTF', preprio_class='PrePriority')
print('policy       completion  mean_first  mean_wait  mean_turnaround  late_response  late_turnaround')
for mode, name in modes.items():
    log = (root/(mode+'.log')).read_text(errors='replace')
    assert 'sched class: '+name in log and 'ch1bench pass.' in log
    assert 'init check memory pass.' in log and 'panic at' not in log
    jobs = [tuple(map(int, m)) for m in re.findall(
        r'CH1 job=(\d+) service=(\d+) arrival=(\d+) first=(\d+) finish=(\d+)',log)]
    assert [(n, s) for n,s,_,_,_ in jobs] == [(1,12),(2,2),(3,6),(4,4)]
    assert all(0 <= a <= f <= c for _,_,a,f,c in jobs)
    completion = ''.join(str(j[0]) for j in sorted(jobs,key=lambda j:j[4]))
    first = sum(j[3]-j[2] for j in jobs)/4
    turn = sum(j[4]-j[2] for j in jobs)/4
    wait = turn - sum(j[1] for j in jobs)/4
    a,f,c,end = map(int,re.search(
        r'LATE arrival=(\d+) first=(\d+) finish=(\d+) long_end=(\d+)',log).groups())
    assert a <= f <= c
    if name in ('PrePriority','SRTF','RR_scheduler'):
        assert f < end, (name, 'expected preemption', f, end)
    else:
        assert f >= end, (name, 'unexpected preemption', f, end)
    print(f'{name:13} {completion:>6} {first:12.2f} {wait:10.2f} {turn:16.2f} {f-a:14} {c-a:16}')

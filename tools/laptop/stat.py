import csv,sys,statistics as st
d=sys.argv[1]; marks=[r for r in csv.DictReader(open(d+'/marks.csv',encoding='utf-8-sig'))]
F=1e7
for c in ['glass','none','blur','still','bare']:
    try: rows=list(csv.DictReader(open(f'{d}/{c}.csv',encoding='utf-8-sig')))
    except Exception as e: print(c,e); continue
    pass
    ms=[(int(m['qpc']),m['phase']) for m in marks if m['config']==c]
    key=[k for k in rows[0] if 'QPC' in k][0]
    out={}
    for r in rows:
        t=float(r[key]); ph=None
        for q,p in ms:
            if q<=t: ph=p
        out.setdefault(ph,[]).append(r)
    for ph,rs in out.items():
        def col(n):
            k=[k for k in rs[0] if k.startswith(n)]
            return sorted(float(r[k[0]]) for r in rs if k and r[k[0]] not in('NA',''))
        ft=[float(r['MsBetweenPresents'] if 'MsBetweenPresents' in r else r['FrameTime']) for r in rs]
        run=[x for x in ft if x<100]
        g=col('MsGPUBusy') or col('GPUBusy'); cb=col('MsCPUBusy') or col('CPUBusy')
        if not run: print(c,ph,len(rs),"frames"); continue
        q=lambda a,p:a[min(len(a)-1,int(len(a)*p))] if a else -1
        run.sort()
        print(f"{c:6}{str(ph):7}{len(rs):5} frames | between: median {st.median(run):5.1f} p95 {q(run,.95):5.1f} max {run[-1]:5.1f} late(>25ms) {sum(x>25 for x in run)/len(run):4.0%} | GPU med {q(g,.5):5.1f} p95 {q(g,.95):5.1f} | CPU med {q(cb,.5):5.1f} p95 {q(cb,.95):5.1f}")

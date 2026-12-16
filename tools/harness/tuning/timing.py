"""Decode and check process-local EE timing and GIF DMA receipts."""
import json

PROFILES = dict(stock=[100, 100], cpu=[800, 100], gpu=[100, 800], both=[800, 800],
                maxcpu=[8000, 100], maxgpu=[100, 8000], maxboth=[8000, 8000])
GROUPS = {name+str(ram):dict(profile=name.lower(), ram=ram)
          for name in ['Stock', 'Cpu', 'Gpu', 'Both', 'MaxCpu', 'MaxGpu', 'MaxBoth'] for ram in [32, 256]}


def require(ok, reason):
    """<summary>Reject inconsistent trial data even when Python assertions are disabled.</summary>"""
    if not ok:
        raise ValueError(reason)


def unique(items):
    """<summary>Reject ambiguous duplicate keys in evidence and native telemetry.</summary>"""
    result = dict(items)
    require(len(result)==len(items), 'duplicate key')
    return result


def decode(data):
    """<summary>Parse JSON using strict key uniqueness, including nested objects.</summary>"""
    return json.loads(data, object_pairs_hook=unique)


def records(path, prefix):
    """<summary>Extract structured lines from the mixed PCSX2 and bridge process log.</summary>"""
    with path.open('rb') as f:
        for line in f:
            if prefix in line:
                yield decode(line.split(prefix, 1)[1])


def check_budget(kind, pct, row):
    """<summary>Validate accumulated integer EE costs or the per-transfer GIF DMA ceiling.</summary>"""
    require(isinstance(row,list) and len(row)==3 and all(type(v) is int and v>=0 for v in row),
            'malformed '+kind+' cost')
    count, base, actual = row
    require((count>0 or base==actual==0) and actual<=base, 'impossible '+kind+' cost')
    if kind=='ee':
        require(actual==base*100//pct, 'EE cycle mismatch')
    else:
        require(base>=count and actual>=count and 0<=actual*pct-base*100<=count*(pct-1),
                'GIF DMA delay mismatch')


def samples(rows, cpu, gpu):
    """<summary>Prove that the requested multipliers reached active paths during the trial.</summary>"""
    rates=dict(ee=cpu,gs=gpu)
    previous=dict(ee=[0]*3,gs=[0]*3)
    powers=dict.fromkeys(rates,1)
    observed=[]
    for index,row in enumerate(rows):
        phase=row['phase']
        require(type(row['cpu']) is int and type(row['gpu']) is int and
                row['cpu']==cpu and row['gpu']==gpu, 'wrong clock configuration')
        if not index:
            require(phase=='config' and row['ee']==row['gs']==[0]*3,'no clean clock initialization')
        elif phase!='config':
            require(phase in rates and row[phase][0]==powers[phase],'missing clock sample')
            powers[phase]*=2
        for key,rate in rates.items():
            check_budget(key,rate,row[key])
            require(row[key][0]<powers[key],'skipped '+key+' sample')
            require(all(v>=old for v,old in zip(row[key],previous[key],strict=True)), 'regressing '+key)
            previous[key]=row[key]
        observed.append(row)
    for key,rate in rates.items():
        count,base,actual=previous[key]
        require(count>0 and base>0,'inactive '+key)
        if rate>100:
            require(actual<base,'no observed reduction in '+key)
    return observed

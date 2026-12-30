#!/usr/bin/env python3
"""Offline dataset replay, not a diagnostic tool. Python/scipy are development-only."""
import argparse
import csv
import io
import json
import math
import pathlib
import statistics
import subprocess
import wave

RATE = 44100

def pcm_bytes(path):
    with wave.open(str(path), 'rb') as f:
        if f.getnchannels() != 1 or f.getsampwidth() != 2 or f.getcomptype() != 'NONE':
            raise ValueError('expected mono uncompressed 16-bit WAV; convert explicitly first')
        rate = f.getframerate()
        raw = f.readframes(f.getnframes())
    if rate == RATE:
        return raw
    # Polyphase anti-aliasing filter; no peak normalization (preserve source scale).
    import numpy as np
    from scipy.signal import resample_poly
    g = math.gcd(rate, RATE)
    data = resample_poly(np.frombuffer(raw, dtype='<i2').astype(np.float64), RATE//g, rate//g)
    return np.clip(np.rint(data), -32768, 32767).astype('<i2').tobytes()

def cycles(path, kind):
    rows = []
    for line in pathlib.Path(path).read_text().splitlines():
        if not line.strip():
            continue
        parts = line.split()
        if len(parts) != (3 if kind == 'circor' else 4):
            raise ValueError('unexpected annotation columns')
        a,b = map(float, parts[:2]); labels = list(map(int, parts[2:]))
        if not (math.isfinite(a) and math.isfinite(b) and 0 <= a < b):
            raise ValueError('invalid annotation interval')
        if ((kind == 'circor' and labels[0] not in range(5)) or
                (kind == 'icbhi' and any(x not in (0,1) for x in labels))):
            raise ValueError('invalid annotation label')
        rows.append((a,b,labels))
    if any(rows[i][0] < rows[i-1][1]-1e-6 for i in range(1,len(rows))):
        raise ValueError('overlapping or unsorted annotations')
    if kind == 'icbhi':
        return [(a,b) for a,b,_ in rows]
    # Only a contiguous, annotated S1/systole/S2/diastole/next S1 sequence.
    out=[]
    for i in range(len(rows)-4):
        r=rows[i:i+5]
        if [x[2][0] for x in r] == [1,2,3,4,1] and all(abs(r[j][1]-r[j+1][0]) <= .005 for j in range(4)):
            out.append((r[0][0],r[4][0]))
    return out

def score(rows, reference, window):
    errors=[]; eligible=accepted=0
    for row in rows:
        t=int(row['seconds']); start=t-window
        if start<0: continue
        inside=[(a,b) for a,b in reference if a>=start and b<=t]
        if len(inside)<2: continue
        # Avoid scoring across gaps in annotation coverage or truncated windows.
        if inside[0][0]-start>window*.2 or t-inside[-1][1]>window*.2 or any(b[0]-a[1]>.05 for a,b in zip(inside,inside[1:])): continue
        eligible+=1
        if int(row['status'])!=3: continue
        accepted+=1
        truth=60*len(inside)/sum(b-a for a,b in inside)
        errors.append(float(row['rate'])-truth)
    return {'eligible_windows':eligible,'accepted_windows':accepted,
            'coverage':accepted/eligible if eligible else None,
            'mae':statistics.mean(map(abs,errors)) if errors else None,
            'bias':statistics.mean(errors) if errors else None}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('mode', choices=['cardiac','pulmonary','bowel','vascular'])
    p.add_argument('wav',type=pathlib.Path)
    p.add_argument('--runner',required=True,type=pathlib.Path)
    p.add_argument('--annotations',type=pathlib.Path)
    p.add_argument('--csv',type=pathlib.Path)
    a=p.parse_args()
    if a.annotations and a.mode not in ('cardiac','pulmonary'): p.error('annotations supported for cardiac and pulmonary only')
    raw=pcm_bytes(a.wav)
    data=subprocess.run([str(a.runner.resolve()),a.mode],input=raw,stdout=subprocess.PIPE,check=True).stdout.decode('ascii')
    rows=list(csv.DictReader(io.StringIO(data)))
    if a.csv: a.csv.write_text(data)
    result={'mode':a.mode,'seconds':len(raw)/2/RATE,'report_rows':len(rows),'last_result':rows[-1] if rows else None}
    if a.annotations:
        result['annotation_score']=score(rows,cycles(a.annotations,'circor' if a.mode=='cardiac' else 'icbhi'),12 if a.mode=='cardiac' else 30)
    print(json.dumps(result,indent=2))
if __name__=='__main__':main()

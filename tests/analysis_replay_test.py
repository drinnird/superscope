import json, math, pathlib, struct, subprocess, sys, tempfile, wave
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    d=pathlib.Path(d); wav=d/'synthetic.wav'; ann=d/'synthetic.tsv'
    with wave.open(str(wav),'wb') as f:
        f.setparams((1,2,44100,0,'NONE','not compressed'))
        samples=[]
        for i in range(44100*16):
            t=i/44100;p=t%.8
            amp=math.exp(-((p-.07)/.025)**2)+.65*math.exp(-((p-.29)/.025)**2)
            samples.append(int(2000*amp*math.sin(2*math.pi*95*t)+12*math.sin(2*math.pi*137*t)))
        f.writeframes(struct.pack('<'+'h'*len(samples),*samples))
    with ann.open('w') as f:
        for i in range(20):
            for a,b,label in [(0,.12,1),(.12,.24,2),(.24,.34,3),(.34,.8,4)]:
                f.write(f'{i*.8+a:.5f}\t{i*.8+b:.5f}\t{label}\n')
    r=json.loads(subprocess.check_output([sys.executable,str(root/'tools/analysis_benchmark.py'),'cardiac',str(wav),'--runner',sys.argv[1],'--annotations',str(ann)],text=True))
    assert int(r['last_result']['rate'])==75 and int(r['last_result']['phase_kind'])==1 and int(r['last_result']['phase_support'])>=75,r
    assert r['annotation_score']['eligible_windows']>0 and r['annotation_score']['coverage']==1 and r['annotation_score']['mae']<1,r
    print('WAV replay + synthetic annotation scoring:',r['annotation_score'])

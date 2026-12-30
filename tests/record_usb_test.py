import pathlib, tempfile, sys, wave, struct, json, base64, zlib
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
from record_usb import Decoder, frame_from_line
lines = pathlib.Path(sys.argv[1]).read_bytes().splitlines(keepends=True)
assert len(lines) == 11
with tempfile.TemporaryDirectory() as temp:
    d = Decoder()
    for line in lines: d.feed(line)
    r = d.write(pathlib.Path(temp) / 'test.wav')
    assert r['session'] == 42 and r['samples_in_wav'] == 2321 and r['received_samples'] == 2065
    assert r['missing_ranges'] == [{'first_sample': 2048, 'sample_count': 256}]
    assert not r['complete'] and not r['unknown_tail'] and r['end']['device_queue_dropped_samples'] == 256
    with wave.open(str(pathlib.Path(temp)/'test.wav'),'rb') as f:
        assert (f.getnchannels(), f.getsampwidth(), f.getframerate(), f.getnframes()) == (1,2,44100,2321)
        raw = f.readframes(2321); assert raw[4096:4608] == bytes(512)
        assert struct.unpack('<h', raw[4608:4610])[0] == -25000
    # A frame lost in transit is identified separately from device queue overflow.
    d=Decoder()
    for i,line in enumerate(lines):
        if i != 2: d.feed(line)
    assert d.report()['missing_frame_sequences']==1 and d.report()['missing_samples_zero_filled']==512
    # CRC failure, missing END, duplicate/out-of-order, and oversized lines.
    d=Decoder();d.feed(lines[0]);corrupt=bytearray(base64.b64decode(lines[1][6:]));corrupt[15]^=1
    d.feed(b'REC1: '+base64.b64encode(corrupt)+b'\n');assert d.bad_frames==1
    d.feed(lines[2]);d.feed(lines[2]);assert d.bad_frames==2 and d.report()['unknown_tail']
    d.feed(b'REC1: '+b'A'*900+b'\n');assert d.bad_frames==3
    # Known clean one-block recording, generated independently of C++ fixture.
    def wire(kind,seq,p):
        f=struct.pack('<2sBBIH',b'SS',1,kind,seq,len(p))+p
        return b'REC1: '+base64.b64encode(f+struct.pack('<I',zlib.crc32(f)))+b'\n'
    d=Decoder();d.feed(lines[0]);d.feed(wire(4,2,struct.pack('<IQhhh',42,0,1,-2,3)))
    d.feed(wire(5,3,struct.pack('<IQQIB3x',42,3,0,0,1)))
    assert d.report()['complete'] and d.pcm==struct.pack('<hhh',1,-2,3)
    assert frame_from_line(b'[MIC] logs\n') is None
print('PASS: C++ to Python wire/CRC interoperability, WAV byte accuracy, known gaps, missing frames, malformed data, missing END and complete recording')

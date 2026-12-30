import importlib.util, pathlib, tempfile, struct, zipfile, hashlib, json
p=pathlib.Path(__file__).resolve().parents[1]/'.github/scripts/package_firmware.py'
s=importlib.util.spec_from_file_location('pack',p);m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
with tempfile.TemporaryDirectory() as d:
    base=pathlib.Path(d); build=base/'build';build.mkdir()
    for name in ('bootloader.bin','firmware.bin'):(build/name).write_bytes(b'\xe9'+bytes(31))
    boot=base/'boot_app0.bin';boot.write_bytes(bytes(32))
    table=b''.join(struct.pack('<HBBII16sI',0x50aa,t,s,o,n,b'test',0) for t,s,o,n in ((1,2,0x9000,0x5000),(1,0,0xe000,0x2000),(0,0,0x10000,0x300000)))+bytes([255])*32
    (build/'partitions.bin').write_bytes(table)
    out=base/'dist';m.package(build,boot,out,'a'*40,'123-1')
    with zipfile.ZipFile(out/'Superscope-Firmware-ESP32.zip') as z:
        manifest=json.loads(z.read('manifest.json'));assert len(manifest['parts'])==4 and z.testzip() is None
        for part in manifest['parts']:assert hashlib.sha256(z.read(part['name'])).hexdigest()==part['sha256']
    (build/'partitions.bin').write_bytes(bytes(32))
    try:m.package(build,boot,out,'a'*40,'123-1')
    except ValueError:pass
    else:raise AssertionError('invalid layout accepted')
print('PASS: synthetic bench package manifest/hashes and invalid partition rejection (no actual firmware)')

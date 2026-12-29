"""Package the actual PlatformIO output, with fixed ESP32 flash map and hashes."""
import argparse, hashlib, json, os, pathlib, re, struct, zipfile

REGIONS = [('bootloader.bin', 0x1000, 0x7000), ('partitions.bin', 0x8000, 0x1000), ('boot_app0.bin', 0xe000, 0x2000), ('firmware.bin', 0x10000, 0x300000)]

def sha(b): return hashlib.sha256(b).hexdigest()
def check_table(b):
    records = []
    for pos in range(0, len(b)-31, 32):
        magic, typ, sub, offset, size = struct.unpack_from('<HBBII', b, pos)
        if magic in (0xffff, 0xebeb): break
        if magic != 0x50aa or size == 0 or offset+size > 0x400000: raise ValueError('Invalid partition table')
        records.append((typ, sub, offset, size))
    if [(r[2], r[3]) for r in records if r[0]==0] != [(0x10000, 0x300000)] or (1,0,0xe000,0x2000) not in records or (1,2,0x9000,0x5000) not in records: raise ValueError('Unexpected huge_app layout')

def package(build, boot_app, output, commit, run):
    if not re.fullmatch(r'[0-9a-f]{40}', commit) or not re.fullmatch(r'[0-9]{1,20}-[0-9]{1,10}', run): raise ValueError('Invalid build identity')
    output.mkdir(parents=True, exist_ok=True)
    parts, images = [], {}
    for name, offset, limit in REGIONS:
        data = (boot_app if name=='boot_app0.bin' else build/name).read_bytes()
        if not 0 < len(data) <= limit: raise ValueError(f'{name} outside flash region')
        if name in ('bootloader.bin','firmware.bin') and data[0] != 0xe9: raise ValueError('Invalid ESP32 image')
        if name=='partitions.bin': check_table(data)
        images[name] = data
        parts.append(dict(name=name, offset=offset, size=len(data), sha256=sha(data)))
    manifest = dict(format='superscope-firmware-v1',board='lilygo-tdisplay-esp32',flash_bytes=0x400000,flash_mode='dio',flash_freq='40m',commit=commit,run=run,tag='superscope-build-'+run,parts=parts)
    target = output/'Superscope-Firmware-ESP32.zip'
    with zipfile.ZipFile(target,'w',zipfile.ZIP_DEFLATED) as z:
        for name,data in images.items(): z.writestr(name,data)
        z.writestr('manifest.json', json.dumps(manifest,indent=2)+'\n')
    with zipfile.ZipFile(target) as z:
        if z.testzip() is not None: raise ValueError('ZIP check failed')
    (output/(target.name+'.sha256')).write_text(f'{sha(target.read_bytes())}  {target.name}\n')
    print(target)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--build',type=pathlib.Path,default=pathlib.Path('.pio/build/tdisplay'));p.add_argument('--boot-app',type=pathlib.Path,default=pathlib.Path.home()/'.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin');p.add_argument('--output',type=pathlib.Path,default=pathlib.Path('dist'));a=p.parse_args()
    package(a.build,a.boot_app,a.output,os.environ['GITHUB_SHA'],os.environ['GITHUB_RUN_ID']+'-'+os.environ['GITHUB_RUN_ATTEMPT'])

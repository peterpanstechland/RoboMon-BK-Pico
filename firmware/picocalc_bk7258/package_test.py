"""Verify the SDK package and extract a sector-aligned AP update for EVT R1."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import struct
import sys


def require(ok, why):
    if not ok:
        raise ValueError(why)


def package(sdk, build, dest):
    sys.path.insert(0, str(sdk/'tools/env_tools/bk_py_libs'))
    from bk_crc import bk_crc16
    crc = bk_crc16()
    layout = json.loads((build/'partitions/bk_package.json').read_text())
    require(layout['crc_enable'] and layout['count']==len(layout['section'])==3, 'layout')
    ram = (build/'partitions/ram_regions.h').read_text()
    for k,v in [('PSRAM_CAPACITY',0x1000000), ('AP_RAM_ADDR',0x28010000),
                ('AP_RAM_SIZE',0x54000), ('AP_PSRAM_HEAP_ADDR',0x60720000)]:
        require(re.search(r'CONFIG_'+k+r'\s+0x0*'+f'{v:x}'+r'\b',ram,re.I),k)
    full = (build/'package/all-app.bin').read_bytes()
    sections = [('package/tmp/bootloader.bin',0,68), ('bk7258/app.bin',0x11000,1360),
                ('bk7258_ap/app.bin',0x165000,1156)]
    for sec,(name,offset,kib) in zip(layout['section'],sections):
        require(int(sec['start_addr'],16)==offset and sec['size']==f'{kib}K',name+' partition')
        raw = (build/name).read_bytes()
        packed = crc.crc16_data(raw)
        require(0<len(packed)<=kib*1024 and full[offset:offset+len(packed)]==packed,name+' payload/CRC')
        print('PASS', name, hex(offset), len(raw), 'bytes, CRC checked')
    sp,pc = struct.unpack_from('<II', raw)
    require(sp==0x28064000 and pc&1 and 0x2150000<pc<0x2150000+len(raw),'AP vectors')
    require(b'BOARD 2.5 / EVT R1' in raw and b'BIN%u / OFF' in raw and b'AUDIO R2 /' in raw,'diagnostic build markers')
    symbols = set(re.findall(r'\b(?:pc|rm|bk)_\w+\b',(build/'bk7258_ap/app.nm').read_text(errors='replace')))
    needed = set('pc_run pc_lcd_init pc_keyboard_read pc_sd_read pc_ram_id pc_console_test rm_mic rm_tone rm_diagnostic rm_stream_push rm_ble_poll rm_speaker_init rm_radio_init bk_wifi_scan_start'.split())
    require(not needed-symbols, 'missing symbols '+str(needed-symbols))
    tail = full[offset+len(packed):]
    require(len(tail)>=34 and all(x==255 for x in tail),'unexpected data after AP')
    ap = full[offset:]
    ap = ap.ljust((len(ap)+4095)//4096*4096,b'\xff')
    require(offset+len(ap)<=0x286000,'OTA boundary')
    dest.mkdir(parents=True,exist_ok=True)
    sums = []
    for name,data in [('board25-ap-0x165000.bin',ap),('all-app.bin',full)]:
        f=dest/name
        f.write_bytes(data)
        require(f.read_bytes()==data,'file write '+name)
        sums.append(sha256(data).hexdigest()+'  '+name)
        print(name,len(data),hex(len(data)),sums[-1].split()[0])
    (dest/'SHA256SUMS').write_text('\n'.join(sums)+'\n',encoding='ascii')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sdk',type=Path)
    parser.add_argument('build',type=Path)
    parser.add_argument('--dest',type=Path,default=Path(__file__).resolve().parent/'out/release')
    args=parser.parse_args()
    package(args.sdk.resolve(),args.build.resolve(),args.dest.resolve())

"""Collect only Board 2.5 test counters, never PCM, boot logs or Wi-Fi data."""
import argparse
import json
import re
import time
from contextlib import contextmanager

COUNTERS = re.compile(r'(?:AUDIO R2 / |HEALTH / |STORAGE / |SYS |BOARD 2\.5 / EVT R1|VOL \d+ ADC|CH[12] / |BIN[12] / |RX / |TX / |PLAY / |ANA / |I2S / |LEVEL / |(?:RMS|IMBAL|CHECK|CLIP|1K|PLAY[12]) \d+ / |AUDIO BUSY|REQUEST ERROR|RANGE ERROR|CANCELLED|W:\w+ B:\w+ A:|A2DP / INIT|LED \d+ / )')
END = re.compile(r'(?:RMS|IMBAL|CHECK|CLIP|1K|PLAY[12]) \d+ / \d+(?: (?:RMS|IMBAL|CHECK|CLIP|LOW))?$')
ERROR = re.compile(r'AUDIO BUSY|REQUEST ERROR|RANGE ERROR|CANCELLED|FULL OR PAUSED|Fault|ASSERT|LCD transfer failed')


def collect(port, cmd):
    port.reset_input_buffer()
    port.write(('\r\nap_cmd robo '+cmd+'\r\n').encode('ascii'))
    until = time.monotonic() + (10 if cmd in ('mic1','mic2','record','raw1','raw2') else 6)
    lines = []
    print('>',cmd,flush=True)
    while time.monotonic()<until:
        line = port.readline().decode(errors='replace').strip()
        if ERROR.search(line):
            raise RuntimeError(cmd+' failed: '+ERROR.search(line).group())
        if 'PicoCalc:' not in line:
            continue
        data = line.split('):',1)[-1].strip()
        if not COUNTERS.match(data):
            continue
        print(data,flush=True)
        lines.append(data)
        if cmd=='status':
            if data.startswith('LED '): break
        elif cmd=='health':
            if data.startswith('SYS '): break
        elif ' ' in cmd:
            if data.startswith('VOL '): break
        elif cmd=='tone':
            if '1 KHZ SENT' in data: break
        elif END.fullmatch(data):
            break
    else:
        raise TimeoutError('Incomplete '+cmd)
    return '\n'.join(lines)


def fields(text,pattern):
    m=re.search(pattern,text)
    if not m:
        raise ValueError('Missing result: '+pattern)
    return [int(v) for v in m.groups()]


def probe_summary(row):
    """Require both bursts to stand out from both background windows."""
    report=[]
    for key in ('ch1','ch2'):
        ch=row[key]
        before,a,b,after=ch['bin']
        floor=max(before,after)
        if ch['clip'] or ch['flat']:
            state='invalid (clip/flat)'
        elif min(a,b)>=max(2*floor,floor+3):
            state='both bursts above background'
        else:
            state='unresolved against background'
        report.append(f'{key.upper()} 1 kHz  {before} -> {a}, {b} -> {after}  {state}')
    return '\n'.join(report)


def parse(cmd,text):
    row={'command':cmd}
    if cmd=='health':
        row['lcd'],row['kbd_rc'],row['battery_rc'],row['battery']=fields(text,r'LCD (\d) KBD_RC (-?\d+) BIOS \w+ BAT_RC (-?\d+) BAT (\d+)')
        row['psram'],row['sd_rc'],row['ram_rc']=fields(text,r'PSRAM64K (\d) SD_RC (-?\d+) RAM_RC (-?\d+)')
        row['bios']=re.search(r'BIOS (\w+)',text).group(1)
        row['id']=re.search(r'ID (\w+)',text).group(1)
        return row
    if cmd=='tone':
        row['frames'],row['ms'],row['peak'],en=fields(text,r'I2S / (\d+) FRAMES (\d+) MS PEAK (\d+) EN (\d+)')
        if not en or row['frames']!=10320:
            raise ValueError('tone frame count or AMP')
        return row
    row['vol'],row['adc'],row['pga'],row['sync']=fields(text,r'VOL (\d+) ADC (\d+) PGA (\d+) SYNC (\d+)')
    row['frames'],row['ms'],row['high']=fields(text,r'RX / FRAMES (\d+) MS (\d+) HIGH (\d+)')
    if row['frames']!=150 or not 3120<=row['ms']<=3300 or row['high']>=2560:
        raise ValueError('RX timing or high water')
    for ch in ('1','2'):
        a=fields(text,'CH'+ch+r' / RMS (\d+) PK (\d+) DC (-?\d+) CLIP (\d+) FLAT (\d+) QUIET (\d+) P20 (\d+) P95 (\d+)')
        row['ch'+ch]=dict(zip(('rms','peak','dc','clip','flat','quiet','p20','p95'),a))
        if cmd=='probe':
            b=fields(text,'BIN'+ch+r' / OFF (\d+) A (\d+) B (\d+) AFTER (\d+)')
            row['ch'+ch]['bin']=b
    if cmd in ('probe','zero'):
        row['peak'],empty=fields(text,r'TX / PEAK (\d+) EMPTY (\d+)')
        if empty or row['peak']!=(8192*row['vol']//40 if cmd=='probe' else 0):
            raise ValueError('TX starvation or unexpected peak')
    if cmd in ('record','mic1','mic2','raw1','raw2'):
        row['selected'],row['q8']=fields(text,r'PLAY / CH(\d) GAIN_Q8 (\d+)')
        frames,row['tx_ms'],row['peak'],empty=fields(text,r'PLAY / FRAMES (\d+) MS (\d+) PEAK (\d+) EMPTY (\d+)')
        if cmd[-1] in '12' and row['selected']!=int(cmd[-1]):
            raise ValueError('wrong forced input')
        if cmd.startswith('raw') and row['q8']!=256:
            raise ValueError('unexpected raw gain')
        if empty or frames!=48000 or not 2950<=row['tx_ms']<=3180:
            raise ValueError('replay timing or starvation')
    return row


@contextmanager
def open_board(device):
    import serial
    from serial.tools.list_ports import comports
    if device not in [d.device for d in comports() if (d.vid,d.pid)==(0x1a86,0x7522)]:
        raise ValueError('Select the board CH340K serial port (1A86:7522)')
    port=serial.Serial(None,115200,timeout=.25,write_timeout=1)
    port.rts=port.dtr=False
    port.port=device
    with port:
        status=collect(port,'status')
        if 'BOARD 2.5 / EVT R1' not in status or 'AUDIO R2 /' not in status or not re.search(r'A:(OFF|ERR)\b',status):
            raise RuntimeError('Expected Board 2.5 Audio R2 with A2DP disabled')
        yield port


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('port')
    p.add_argument('tests',nargs='+',choices=['health','levels','zero','probe','record','mic1','mic2','raw1','raw2','tone'])
    for name,limit in [('vol',25),('gain',63),('pga',15),('sync',1)]:
        p.add_argument('--'+name,type=int,choices=range(limit+1),metavar='N')
    p.add_argument('--repeat',type=int,choices=range(1,21),default=1,metavar='1..20')
    p.add_argument('--json',help='New JSON file to create')
    a=p.parse_args()
    results=[]
    with open_board(a.port) as port:
        for name in ('vol','gain','pga','sync'):
            v=getattr(a,name)
            if v is not None:
                state=collect(port,f'{name} {v}')
                key='ADC' if name=='gain' else name.upper()
                if fields(state,key+r' (\d+)')[0]!=v:
                    raise RuntimeError('setting not applied: '+key)
        for _ in range(a.repeat):
            for cmd in a.tests:
                row=parse(cmd,collect(port,cmd))
                results.append(row)
                if cmd=='probe':
                    print(probe_summary(row))
    if a.json:
        with open(a.json,'x',encoding='utf-8') as f:
            json.dump(results,f,indent=2)
    print('Transport checks passed. Assess acoustic response separately.')


if __name__=='__main__':
    main()

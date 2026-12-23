"""Compare the two logged E1M1 windows, using completed frames and board time."""
import re
import sys
from pathlib import Path

def check(root):
    def read(name):
        return (root/(name+'.log')).read_text(encoding='utf8')
    boot=read('boot33')
    assert all(k in boot for k in ['GAME BSS CLEARED / R3.3','KEYBOARD 0 BIOS 16 LCD 1','IWAD CRC OK 4196020'])
    play=read('play33')
    end=read('check33')
    assert not any(k in boot+play+end for k in ['DOOM STOP','SPI DMA TIMEOUT','J9 I2S ERROR','J9 MIX ERROR'])
    pattern=r'PicoCalc:I\((\d+)\):DOOM MODE 3 MAP 11 TIC \d+ X (-?\d+) / (\d+) FRAMES / [.\d]+ FPS / LCD 1'
    frames={int(n):(int(t),int(x)) for t,x,n in re.findall(pattern,play)}
    done=set(map(int,re.findall(r'PROFILE DMA 1 DONE (\d+)',play)))
    def fps(a,b):
        assert {a,b}<=done and frames[a][1]==frames[b][1]
        return (b-a)*1000/(frames[b][0]-frames[a][0])
    audio=r'PicoCalc:I\((\d+)\):J9 MODE (\d) VOL \d+ EN 1 PCM (\d+) SRC (\d+) NZ (\d+) FX (\d+) PEAK (\d+) Q \d+ GAP (\d+)'
    rows=[list(map(int,row)) for row in re.findall(audio,play+end)]
    silent=[r for r in rows if r[1]==0]
    assert len(silent)>=2 and silent[-1][6]==0 and silent[-1][4]==silent[0][4]
    assert rows[0][1]==2 and rows[-1][1]==2 and rows[-1][4]>silent[-1][4]
    assert rows[-1][5]>rows[0][5] and max(r[7] for r in rows)==0
    assert all(abs(r[2]*147//640-r[3])<=30 for r in rows)
    t=(rows[-1][0]-rows[0][0])/1000
    rate=(rows[-1][3]-rows[0][3])/t
    assert 10900<rate<11150
    return (f'PASS E1M1 LCD: music + effects {fps(33,195):.2f} FPS, muted {fps(234,395):.2f} FPS\n'
            f'PASS J9: {rate:.1f} source samples/s over {t:.3f} board seconds, GAP 0, sound restored\n')

if __name__=='__main__':
    print(check(Path(sys.argv[1])),end='')

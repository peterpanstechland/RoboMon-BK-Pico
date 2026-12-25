"""Build the native board simulator, test it and capture the LCD bus framebuffer."""
from pathlib import Path
import argparse
import csv
import re
import struct
import subprocess
import zlib

root=Path(__file__).resolve().parent
p=argparse.ArgumentParser()
p.add_argument('--cc',default='gcc')
p.add_argument('--pinout',type=Path,default=root.parents[1]/'hardware/Pinout.csv')
args=p.parse_args()

pins={0:'UART_TX',1:'UART_RX',6:'SDA',7:'SCL',10:'LCD_CLK',11:'LCD_MOSI',12:'LCD_MISO',13:'LCD_CS',
      14:'LCD_DC',15:'LCD_RST',16:'SD_MISO',17:'SD_CS',18:'SD_CLK',19:'SD_MOSI',
      22:'SD_DET',26:'AUDIO_L',27:'AUDIO_R',2:'RAM_MOSI',3:'RAM_MISO',4:'RAM_IO2',
      5:'RAM_IO3',20:'RAM_CS',21:'RAM_CLK'}
with args.pinout.open(encoding='utf-8-sig') as f:
    physical={r['Net']:r['BK7258'] for r in csv.DictReader(f)}
h=(root/'ap/picocalc.h').read_text()
gpio=(root/'ap/usr_gpio_cfg.h').read_text()
for gp,alias in pins.items():
    n=re.search(r'\bPC_'+alias+r'=(\d+)',h).group(1)
    assert physical['GP'+str(gp)]=='P'+n and 'PC_FREE('+n+')' in gpio,alias
assert '{GPIO_22,GPIO_DEV_PWM2}' in gpio and '{GPIO_23,GPIO_DEV_PWM3}' in gpio
print('PASS',len(pins),'Pico-to-BK mappings checked',flush=True)
sources=h+(root/'ap/board.h').read_text()+(root/'ap/bk_battery.h').read_text()
names={'FG_SCL':'BK_FG_SCL','FG_SDA':'BK_FG_SDA','FG_ALRT':'BK_FG_ALRT_N',
       'CHG_S1':'BK_STAT1','CHG_S2':'BK_STAT2','LED_GP25':'RM_LED',
       'AMP_EN':'RM_AMP','I2S_DOUT':'RM_DOUT','I2S_BCLK':'RM_BCLK','I2S_LRCK':'RM_LRCK'}
with (root/'Module.csv').open(encoding='utf-8-sig') as f:
    mod={r['Board net']:r['Module pin'] for r in csv.DictReader(f)}
for net,alias in names.items():
    n=re.search(r'\b'+alias+r'=(\d+)',sources).group(1)
    assert mod[net]=='P'+n and 'PC_FREE('+n+')' in gpio and mod[net] not in physical.values(),alias
assert len(set(mod[n] for n in names))==len(names)
audio=(root/'ap/audio.c').read_text()
assert 'bk_i2s_init_without_gpio(' in audio and 'bk_i2s_init(' not in audio
assert 'I2S_LRCOM_STORE_16R16L' in audio and 'bk_i2s_start()' in audio
assert 'bk_dma_set_src_sec_attr' in audio and 'bk_dma_set_dest_sec_attr' in audio
print('PASS board GPIOs and TX-only I2S mapping')
out=root/'out'
out.mkdir(exist_ok=True)
exe=out/'pc_test.exe'
# Audio regression tests run without the SDK, the board or recorded media.
for name in ('duty', 'voice', 'audio'):
    binary = out / (name + '_test.exe')
    subprocess.run([args.cc, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                    '-Iap', f'tests/test_{name}.c', '-o', str(binary)],
                   cwd=root, check=True)
    subprocess.run([str(binary)], cwd=out, check=True, timeout=10)

batt=out/'battery_test.exe'
subprocess.run([args.cc,'-std=c11','-O2','-Wall','-Wextra','-Werror','-Iap','tests/test_battery.c',
                '-o',str(batt)],cwd=root,check=True)
subprocess.run([str(batt)],cwd=out,check=True,timeout=10)
shim=out/'test-stubs'
for name in ('common/bk_include.h','components/log.h','os/os.h','os/mem.h','driver/aon_rtc.h','driver/gpio.h',
             'driver/spi.h','driver/pwm.h','driver/uart.h','gpio_driver.h','bk_private/bk_init.h'):
    f=shim/name
    f.parent.mkdir(parents=True,exist_ok=True)
    f.write_text('/* test declarations are in port_test.c */\n')
port=out/'test_port.exe'
subprocess.run([args.cc,'-std=c11','-O2','-Wall','-Wextra','-Werror','-Iap','-I'+str(shim),
                'tests/port_test.c','-o',str(port)],cwd=root,check=True)
subprocess.run([str(port)],cwd=out,check=True,timeout=10)
subprocess.run([args.cc,'-std=c11','-O2','-Wall','-Wextra','-Werror','-Iap',
                'ap/picocalc.c','ap/storage.c','ap/demo.c','ap/bench.c','tests/test.c','-o',str(exe)],
               cwd=root,check=True)
subprocess.run([str(exe)],cwd=out,check=True,timeout=15)
pixels=(out/'panel.rgb').read_bytes()
assert len(pixels)==320*320*3
def chunk(tag,data):
    return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
scan=b''.join(b'\x00'+pixels[i:i+960] for i in range(0,len(pixels),960))
png=(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',320,320,8,2,0,0,0))
     +chunk(b'IDAT',zlib.compress(scan))+chunk(b'IEND',b''))
(out/'simulated-panel.png').write_bytes(png)

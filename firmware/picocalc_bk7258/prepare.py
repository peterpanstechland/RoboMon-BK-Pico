"""Prepare an out-of-tree project from Beken's stock dual-core template."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parent
REV = "c3b560f3b972db7bf3883edaffa3b49060a865cd"
OPT = dict(BT=True, BLE=True, SBC=True, SPI=True, PWM=True, PWM_V1PX=True, PWM_USE_DEFAULT_GPIO_MAP=False,
           USR_GPIO_CFG_EN=True, GPIO_DEFAULT_SET_SUPPORT=True, SPI_MST_FLASH=False,
           SDCARD=False, SDCARD_POWER_GPIO_CTRL=False, FATFS_SDCARD=False,
           SDIO_HOST=False, USB=False, USB_HOST=False, USB_CAMERA=False, USB_CDC=False,
           USBH_UAC=False, USBH_UVC=False, USBH_SERIAL_CH340=False, USB_CDC_MODEM=False,
           USB_DMA_ENABLE=False, BK_MODEM=False, LCD_SPI=False, LCD_SPI_GC9D01=False)

def configure(text, options=OPT):
    for k, on in options.items():
        key = 'CONFIG_' + k
        line = key+'=y' if on else '# '+key+' is not set'
        text, n = re.subn(r'(?m)^(?:'+key+r'=.*|# '+key+r' is not set)$',line,text)
        if not n:
            text += '\n'+line+'\n'
    return text

APPS = ('board', 'speaker')


def output_dir(app):
    if app not in APPS:
        raise ValueError(f'Unknown PicoCalc application: {app}')
    return ROOT / 'out' if app == 'board' else ROOT / 'out' / app


def prepare(sdk, out, app='board'):
    if app not in APPS:
        raise ValueError(f'Unknown PicoCalc application: {app}')
    sdk = sdk.resolve()
    src = sdk/'projects/spi_lcd_example'
    if not (src/'ap/config/bk7258_ap/config').exists():
        raise SystemExit("SDK_DIR must contain projects/spi_lcd_example for BK7258")
    if (sdk/'.git').exists():
        rev = subprocess.check_output(['git','-C',str(sdk),'rev-parse','HEAD'],text=True).strip()
        if rev != REV:
            raise SystemExit('Use the SDK tag release/v3.1.1.9, found '+rev)
    if out.is_symlink() or (out.exists() and not (out/'.picocalc-generated').is_file()):
        raise SystemExit('Refusing to overwrite a non-generated project: '+str(out))
    out.mkdir(parents=True, exist_ok=True)
    (out/'.picocalc-generated').write_text(REV+'\n')
    for name in ('Makefile','pj_config.mk','.it.csv','cp/CMakeLists.txt',
                 'cp/cp_main.c','cp/config/bk7258/config','partitions/bk7258/ram_regions.csv',
                 'partitions/bk7258/auto_partitions.csv'):
        (out/name).parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src/name,out/name)
    # This EVT unit reports 16 MiB in the CP boot log. Keep the AP/CP SRAM
    # split and slab offsets, extend the AP heap, leave the final area reserved.
    regions = out/'partitions/bk7258/ram_regions.csv'
    ram = regions.read_text()
    if 'PSRAM_CAPCAITY_SIZE=8M' not in ram:
        raise ValueError('Unknown SDK PSRAM layout')
    regions.write_text(ram.replace('PSRAM_CAPCAITY_SIZE=8M','PSRAM_CAPCAITY_SIZE=16M')
                       .replace('0x0a0000','0x3a0000'))
    top = (src/'CMakeLists.txt').read_text()
    # The stock CI commands exercise an unrelated display CLI.
    (out/'.it.csv').write_bytes((src/'.it.csv').read_bytes().splitlines()[0]+b'\n')
    (out/'CMakeLists.txt').write_text(re.sub(r'project\(.*?\)','project(picocalc)',top))
    cp = Path('cp/config/bk7258/usr_gpio_cfg.h')
    cp_config=out/'cp/config/bk7258/config'
    cp_config.write_text(configure(cp_config.read_text(),dict(BT=True,BLE=True)))
    # The stock CP template initializes P5, which is SPI1 MISO here.
    lines = (src/cp).read_text(encoding='utf-8').splitlines()
    (out/cp).write_text('\n'.join(l for l in lines if not re.search(r'\{GPIO_5,',l))+'\n')
    ap = Path('ap/config/bk7258_ap')
    (out/ap).mkdir(parents=True,exist_ok=True)
    (out/ap/'config').write_text(configure((src/ap/'config').read_text(encoding='utf-8')),encoding='utf-8')
    shutil.copyfile(ROOT/'ap/usr_gpio_cfg.h',out/ap/'usr_gpio_cfg.h')
    for f in (ROOT/'ap').iterdir():
        if f.name!='usr_gpio_cfg.h' and f.suffix in ('.h','.c','.txt'):
            shutil.copyfile(f,out/'ap'/f.name)
    if app == 'speaker':
        # Explicit source list keeps the diagnostics and J9 application out.
        for name in ('CMakeLists.txt', 'speaker_demo.c'):
            shutil.copyfile(ROOT / 'examples' / 'speaker' / name, out / 'ap' / name)
    return out

if __name__ == '__main__':
    p=argparse.ArgumentParser()
    p.add_argument('sdk',type=Path)
    p.add_argument('--build',action='store_true')
    p.add_argument('--app', choices=APPS, default='board')
    args=p.parse_args()
    project = prepare(args.sdk, output_dir(args.app) / 'picocalc', args.app)
    print('Prepared',project,flush=True)
    if args.build:
        subprocess.run(['make','bk7258','SDK_DIR='+str(args.sdk.resolve())],cwd=project,check=True)

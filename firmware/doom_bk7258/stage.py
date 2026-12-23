"""Prepare a dedicated AP, using the same CP, boot, pin map and loader offsets as 2.4."""
from pathlib import Path
import os,re,sys,shutil,hashlib,subprocess
ROOT=Path(__file__).resolve().parent
BASE=ROOT.parent/'picocalc_bk7258'
sys.path.insert(0,str(BASE))
import prepare as base
from adapt import patch

def stage(sdk,tc,engine):
    project=ROOT/'out/picocalc'
    if 'pre' in sys.argv[5:] or not (project/'ap/config/bk7258_ap/config').exists():
        base.prepare(sdk,project)
    else:
        for name in ('bk_port.c','CMakeLists.txt'):
            shutil.copyfile(BASE/'ap'/name,project/'ap'/name)
    ap=project/'ap'
    ram=project/'partitions/bk7258/ram_regions.csv'
    s=ram.read_text().replace('0x3a0000','0x820000').replace('0x040000','0x0A0000')
    assert '0x820000' in s and '0x0A0000' in s
    ram.write_text(s)
    # 0x60720000..0x60f3ffff AP heap. 640 KiB PSRAM statics follow.
    for f in ['assets.c','port.h','play.c','pipeline.c','pipeline.h','sound.c','mix.c','mix.h']:
        shutil.copyfile(ROOT/f,ap/f)
    src=engine/'PureDOOM.h'
    assert hashlib.sha256(src.read_bytes()).hexdigest()=='0b5a79f28a5a3572ecd5320bea2a59eec1fcd7290b79e2d010a0f0951d1cb243'
    patch(src,ap/'ported.h')
    # Keep warm engine code in flash, large lookup tables and zeroed globals in PSRAM.
    flags='-std=gnu11 -Os -mcpu=cortex-m33+nodsp -mfpu=fpv5-sp-d16 -mfloat-abi=hard -mthumb -mcmse -fno-common -ffreestanding -fno-strict-aliasing -fwrapv -ffunction-sections -fdata-sections -fsigned-char -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -S'.split()
    flags.append('-fno-short-enums')
    intermediate=ROOT/'out/game.s'
    subprocess.run([str(tc/'arm-none-eabi-gcc'),*flags,'-I'+str(ap),str(ROOT/'game.c'),'-o',str(intermediate)],check=True)
    asm=intermediate.read_text()
    asm=asm.replace('.section\t.bss.', '.section\t.psram.bss.')
    assert '.psram.bss.visplanes' in asm
    (ap/'engine.S').write_text(asm)
    board=(ap/'bk_port.c').read_text().replace('worker,8192,NULL','worker,49152,NULL')
    board=board.replace('.role=SPI_ROLE_MASTER,','.role=SPI_ROLE_MASTER, .dma_mode=SPI_DMA_MODE_ENABLE, .spi_tx_dma_width=DMA_DATA_WIDTH_8BITS, .spi_rx_dma_width=DMA_DATA_WIDTH_8BITS,')
    (ap/'picocalc.c').write_text((BASE/'ap/picocalc.c').read_text()+
        '\nint pc_game_window(void){return window(0,60,320,200);}\n')
    board+='\nint panel_speed(unsigned hz) { return bk_spi_set_baud_rate(SPI_ID_1,hz); }\n'
    (ap/'bk_port.c').write_text(board)
    (ap/'j9.c').write_text((BASE/'ap/audio.c').read_text()+
        '\nunsigned j9_fill(void){return ring_buffer_get_fill_size(&ring)/4;}\n')
    home=(ap/'demo.c').read_text()
    font=home[home.index('static const uint8_t glyphs'):home.index('static void check_lcd')]
    (ap/'font.h').write_text(font)
    cmake=(ap/'CMakeLists.txt').read_text()
    cmake=re.sub('SRCS .*?INCLUDE_DIRS','SRCS "bk_port.c" "picocalc.c" "play.c" "assets.c" "engine.S" "pipeline.c" "sound.c" "mix.c" "j9.c"\n    INCLUDE_DIRS',cmake,flags=re.S)
    if 'pre' in sys.argv[5:] or (ap/'CMakeLists.txt').read_text()!=cmake:
        (ap/'CMakeLists.txt').write_text(cmake)
    return project

if __name__=='__main__':
    sdk,tc,engine,work=map(lambda p:Path(p).resolve(),sys.argv[1:5])
    project=stage(sdk,tc,engine)
    # Delegate to the existing Windows build with this pre-staged project.
    script=(BASE/'build_windows.py').read_text().replace('from prepare import ROOT,prepare',
        'ROOT=Path(__file__).resolve().parent.parent\ndef prepare(sdk,project): return project')
    driver=ROOT/'out/build_port.py'
    driver.write_text(script)
    subprocess.run([sys.executable,str(driver),str(sdk),'--toolchain',str(tc),'--work',str(work),
                    '--steps',*sys.argv[5:]],check=True)

"""Stage an independent BK Pico voice application using the EVT board port."""
from pathlib import Path
import subprocess, sys, shutil, re
root=Path(__file__).resolve().parent
base=root.parent/'picocalc_bk7258'
sys.path.insert(0,str(base))
import prepare
from fontgen import generate
sdk,tc,work=[Path(x).resolve() for x in sys.argv[1:4]]
steps=sys.argv[4:] or ['pre','apinit','ap','cpinit','cp','package']
project=root/'out/picocalc'
ap=project/'ap'
if 'pre' in steps or 'stage' in steps:
    prepare.prepare(sdk,project)
    config=ap/'config/bk7258_ap/config'
    config.write_text(prepare.configure(config.read_text(),dict(BT=False,BLE=False,SBC=False,BLUETOOTH_AP=False,BT_AT_ENABLE=False,BLE_AT_ENABLE=False,WEBSOCKET=True,WEBSOCKET_TLS=True,WEBSOCKET_FULL_SIZE=True,WEBCLIENT=True,WEBCLIENT_TLS=True,CJSON_USE=True)))
    cmake=(base/'ap/CMakeLists.txt').read_text()
    cmake=re.sub('SRCS .*?INCLUDE_DIRS','SRCS "voice.c" "radio.c" "capture.c" "portal.c"\n    INCLUDE_DIRS',cmake,flags=re.S)
    # Both SDK archives export aec_init. Resolve it from V3 before the SDK library group.
    v3=sdk/'ap/components/bk_libs/bk7258_ap/libs/libaec_v3.a'
    cmake+=f'\ntarget_link_options(${{COMPONENT_LIB}} INTERFACE "-Wl,-u,aec_init,{v3.as_posix()}")\n'
    (ap/'CMakeLists.txt').write_text(cmake.replace('bk_init bk_cli','bk_init bk_cli bk_websocket webclient json lwip_intf_v2_1 psa_mbedtls'))
for f in root.glob('*.c'):
    shutil.copyfile(f,ap/f.name)
for f in root.glob('*.h'):
    shutil.copyfile(f,ap/f.name)
# This minimal AP omits media_service, which normally registers the SDK
# allocation and logging callbacks consumed by VAD and the Opus codec.
media=sdk/'ap/components/media_service'
shutil.copyfile(media/'osi_wrapper/audio_osi_wrapper.c',ap/'audio_osi.inc')
shutil.copyfile(media/'bk_private/audio_osi_wrapper.h',ap/'audio_osi_wrapper.h')
audio=(base/'ap/audio.c').read_text()
dma=audio[audio.index('static union'):audio.index('static _Atomic')]+audio[audio.index('static dma_id_t'):audio.index('static bool playing')]+audio[audio.index('static void release_dma'):audio.index('int rm_mic(')]
dma=re.sub(r'\b(dma_buf|ring|channel|release_dma|start_dma)\b',r'rx_\1',dma)
(ap/'rx.inc').write_text(dma.replace('out[PLAY_FRAMES+2]', 'out[1]'))
port=(base/'ap/bk_port.c').read_text().split('unsigned rm_pin_read(')[0]
# Keep the tested board bus functions, but leave SD, external RAM and
# the baseboard PWM outputs untouched. J9 uses only the TX side of I2S.
port=port[:port.index('    CHECK(output(PC_SD_CS')] + port[port.index('    CHECK(output(PC_LCD_DC'):]
port=port.replace('.role=SPI_ROLE_MASTER,','.role=SPI_ROLE_MASTER, .dma_mode=SPI_DMA_MODE_ENABLE, .spi_tx_dma_width=DMA_DATA_WIDTH_8BITS, .spi_rx_dma_width=DMA_DATA_WIDTH_8BITS,')
port=port.replace('keyboard={PC_SDA,PC_SCL}, gauge={BK_FG_SDA,BK_FG_SCL}', 'keyboard={PC_SDA,PC_SCL}')
lcd=(base/'ap/picocalc.c').read_text().split('int pc_beep(')[0]
port+='\n'+lcd.replace('encode(', 'pixel666(')
(ap/'port.inc').write_text(port.replace('"PicoCalc"','"BK-XZ"'))
home=(base/'ap/demo.c').read_text()
(ap/'ascii.inc').write_text(home[home.index('static const uint8_t glyphs'):home.index('static void check_lcd')])
generate(ap/'panel_font.inc')
if steps==['stage']:
    sys.exit(0)
driver=root/'out/build_port.py'
driver.write_text((base/'build_windows.py').read_text().replace('from prepare import ROOT,prepare',
    'ROOT=Path(__file__).resolve().parent.parent\ndef prepare(sdk,project): return project'))
subprocess.run([sys.executable,str(driver),str(sdk),'--toolchain',str(tc),'--work',str(work),'--steps',*steps],check=True)

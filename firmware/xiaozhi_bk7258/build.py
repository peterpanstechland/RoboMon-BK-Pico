"""Stage an independent BK Pico voice application using the EVT board port."""
from pathlib import Path
import subprocess, sys, shutil, re
root=Path(__file__).resolve().parent
base=root.parent/'picocalc_bk7258'
sys.path.insert(0,str(base))
import prepare
from fontgen import generate
sdk,tc,work=[Path(x).resolve() for x in sys.argv[1:4]]
bt = '--bt' in sys.argv[4:]
steps = [s for s in sys.argv[4:] if s != '--bt'] or ['pre','apinit','ap','cpinit','cp','package']
project = root / ('out/bt/picocalc' if bt else 'out/picocalc')
ap=project/'ap'
if 'pre' in steps or 'stage' in steps:
    prepare.prepare(sdk,project)
    config=ap/'config/bk7258_ap/config'
    options = dict(BT=bt, BLE=bt, SBC=bt, BLUETOOTH_AP=bt, BT_AT_ENABLE=False,
                   BLE_AT_ENABLE=False, WEBSOCKET=True, WEBSOCKET_TLS=True,
                   WEBSOCKET_FULL_SIZE=True, WEBCLIENT=True, WEBCLIENT_TLS=True,
                   CJSON_USE=True)
    sources = ['voice.c','radio.c','capture.c','portal.c','pc_mic.c','pc_speaker.c']
    if bt:
        # Explicit USB-only target. Keep both images, user data and RF offsets
        # fixed. This target uses the first 544 KiB of the old OTA staging area.
        layout = project/'partitions/bk7258/auto_partitions.csv'
        original = layout.read_text()
        if 'primary_ap_app,,1156k,' not in original or 'ota,,1428K,' not in original:
            raise SystemExit('Unexpected flash layout')
        layout.write_text(original.replace('primary_ap_app,,1156k,','primary_ap_app,,1700k,')
                          .replace('ota,,1428K,','ota,,884K,'))
        options.update(BLUETOOTH_HOST_ONLY=True, BLUETOOTH_AUTO_ENABLE=True, AT=False,
                       OTA_HTTP=False, OTA_FUNCTION=False)
        sources.extend(['speaker.c', 'bt_output.c'])
    config.write_text(prepare.configure(config.read_text(encoding='utf-8'),options))
    cmake=(base/'ap/CMakeLists.txt').read_text(encoding='utf-8')
    files = ' '.join('"' + name + '"' for name in sources)
    cmake=re.sub('SRCS .*?INCLUDE_DIRS','SRCS '+files+'\n    INCLUDE_DIRS',cmake,flags=re.S)
    if bt:
        cmake+='\ntarget_compile_definitions(${COMPONENT_LIB} PRIVATE XZ_BT=1)\n'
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
port=(base/'ap/bk_port.c').read_text(encoding='utf-8').split('unsigned rm_pin_read(')[0]
# Keep the tested board bus functions, but leave SD, external RAM and
# other chip selects alone. Keep both baseboard PWM pins parked low.
port=port[:port.index('    CHECK(output(PC_SD_CS')] + port[port.index('    CHECK(output(PC_AUDIO_L'):]
# Replace only this application's blocking SPI writer. The board driver and
# installed SDK remain unmodified. The panel uses SPI1 without DMA.
first = port.index('int pc_lcd_tx(')
last = port.index('/* Open drain:', first)
port = port[:first] + '#include "panel_spi.h"\n' + port[last:]
port=port.replace('keyboard={PC_SDA,PC_SCL}, gauge={BK_FG_SDA,BK_FG_SCL}', 'keyboard={PC_SDA,PC_SCL}')
lcd=(base/'ap/picocalc.c').read_text(encoding='utf-8').split('int pc_beep(')[0]
port+='\n'+lcd.replace('encode(', 'pixel666(')
(ap/'port.inc').write_text(port.replace('"PicoCalc"','"BK-XZ"'), encoding='utf-8')
shutil.copyfile(base / 'ap/pc_font.h', ap / 'ascii.inc')
generate(ap/'panel_font.inc')
import json
(ap/'portal_page.inc').write_text(json.dumps((root/'portal.html').read_text(encoding='utf-8'),ensure_ascii=False), encoding='utf-8')
for name in ('board.h','speaker.c','sbc_packet.h','pc_mic.c','pc_mic.h','pc_speaker.c','pc_speaker.h','pc_pwm_duty.h'):
    shutil.copyfile(base/'ap'/name, ap/name)
if steps==['stage']:
    sys.exit(0)
subprocess.run([
    sys.executable, '-X', 'utf8', str(base / 'build_windows.py'), str(sdk),
    '--project', str(project), '--toolchain', str(tc), '--work', str(work),
    '--steps', *steps,
], check=True)

if bt and 'package' in steps:
    package = work/'package'
    payload = (package/'all-app.bin').read_bytes()
    if not 0x286000 < len(payload) <= 0x30e000:
        raise SystemExit('Unexpected BT package extent')
    app = payload[0x165000:]
    app += bytes([255]) * (-len(app) % 4096)
    (package/'pc21-usb-ap-0x165000.bin').write_bytes(app)
    if (package/'app_pack.rbl').is_file():
        (package/'app_pack.rbl').replace(package/'tmp'/'NOT_FOR_OTA.rbl')
    print('PC2.1 expanded layout, USB only. Verify backups and available space before writing.')

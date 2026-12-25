"""Build and run the voice state machine and LCD tests. No board or network required."""
import argparse
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parent
parser = argparse.ArgumentParser()
parser.add_argument('sdk', type=Path)
parser.add_argument('--cc', default='gcc')
args = parser.parse_args()
sdk = args.sdk.resolve()
work = root/'out/host'
work.mkdir(parents=True, exist_ok=True)
def run(*cmd):
    subprocess.run(cmd, check=True, cwd=work)

run(sys.executable, '-X', 'utf8', root/'build.py', sdk, work, work, 'stage')
for name in ['common/bk_include.h', 'common/bk_typedef.h', 'os/mem.h', 'spi_ll.h', 'sys_driver.h', 'sys_types.h']:
    stub = work/'stubs'/name
    stub.parent.mkdir(exist_ok=True, parents=True)
    stub.write_text('#include <stdint.h>\n')
j = sdk/'ap/components/json'
run(args.cc, '-DCONFIG_CJSON_USE=1', '-I'+str(work/'stubs'), '-I'+str(j),
    root/'test_host.c', j/'cJSON.c', '-o', work/'voice.exe')
run(work/'voice.exe')
run(args.cc, '-DXZ_BT=1', '-DCONFIG_CJSON_USE=1', '-I'+str(work/'stubs'), '-I'+str(j),
    root/'test_host.c', j/'cJSON.c', '-o', work/'voice_bt.exe')
run(work/'voice_bt.exe')
run(args.cc, '-Os', '-I'+str(root/'out/picocalc/ap'), root/'test_panel.c', '-o', work/'panel.exe')
run(work/'panel.exe')
run(args.cc, '-std=c11', '-Wall', '-Wextra', '-Werror', '-I'+str(work/'stubs'),
    root/'test_panel_spi.c', '-o', work/'panel_spi.exe')
run(work/'panel_spi.exe')

run(args.cc, '-std=c11', '-Wall', '-Wextra', '-Werror',
    '-I'+str(root/'out/picocalc/ap'), root/'test_controls.c', '-o', work/'controls.exe')
run(work/'controls.exe')
run(args.cc, '-DXZ_BT=1', '-std=c11', '-Wall', '-Wextra', '-Werror',
    '-I'+str(root/'out/picocalc/ap'), root/'test_controls.c', '-o', work/'controls_bt.exe')
run(work/'controls_bt.exe')
run(args.cc, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
    '-I'+str(root/'out/picocalc/ap'), root/'test_playback.c', root/'bt_output.c',
    '-lm', '-o', work/'playback.exe')
run(work/'playback.exe')
run(args.cc, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
    '-I'+str(root/'out/picocalc/ap'), root/'test_double_talk.c', '-o', work/'double_talk.exe')
run(work/'double_talk.exe')

run(args.cc, '-std=c11', '-Wall', '-Wextra', '-Werror', root/'test_network.c', '-o', work/'network.exe')
run(work/'network.exe')

run(args.cc, '-std=c11', '-Wall', '-Wextra', '-Werror',
    '-I'+str(root/'out/picocalc/ap'), root/'test_bt.c', '-o', work/'bt.exe')
run(work/'bt.exe')
run(args.cc, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', root/'test_wake.c',
    '-lm', '-o', work/'wake.exe')
run(work/'wake.exe')
run(args.cc, '-DXZ_BT=1', '-Os', '-I'+str(root/'out/picocalc/ap'), root/'test_panel.c',
    '-o', work/'panel_bt.exe')
run(work/'panel_bt.exe')

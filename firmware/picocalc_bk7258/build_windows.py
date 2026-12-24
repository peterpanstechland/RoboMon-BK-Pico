"""Use the SDK's Python entry points from Windows, without WSL or a global install."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
from prepare import APPS, output_dir, prepare

p=argparse.ArgumentParser()
p.add_argument('sdk',type=Path)
p.add_argument('--toolchain',type=Path,required=True,help='directory containing arm-none-eabi-gcc.exe 10.3')
mode = p.add_mutually_exclusive_group()
mode.add_argument('--app', choices=APPS, default='board')
mode.add_argument('--project', type=Path, help='Use an already staged PicoCalc application')
p.add_argument('--work', type=Path)
p.add_argument('--steps',nargs='+',default=['pre','apinit','ap','cpinit','cp','package'],
               choices=['pre','apinit','ap','cpinit','cp','package'])
args=p.parse_args()
sdk=args.sdk.resolve()
tools=sdk/'tools'
bt=tools/'build_tools'
tc=args.toolchain.resolve()
output = output_dir(args.app)
build = (args.work or output / 'native').resolve()
project = args.project.resolve() if args.project else output / 'picocalc'
if args.project and (not args.work or not (project / '.picocalc-generated').is_file()):
    raise SystemExit('A staged project needs a generated project directory and its own --work')
part=build/'partitions'
shim=build/'host'
if os.name!='nt': raise SystemExit('Use prepare.py --build on Linux')
if any(' ' in str(d) for d in [project,tc,sdk,build]):
    raise SystemExit('SDK scripts require short directories without spaces')
if not (tc/'arm-none-eabi-gcc.exe').exists(): raise SystemExit('ARM compiler not found')
if 'pre' in args.steps and not args.project:
    prepare(sdk, project, args.app)
part.mkdir(parents=True,exist_ok=True)
shim.mkdir(exist_ok=True)
(shim/'python3.cmd').write_text('@echo off\n"'+sys.executable+'" %*\n')
env=os.environ.copy()
paths=[str(shim),str(Path(sys.executable).parent),str(Path(sys.executable).parent/'Scripts')]
try:
    import cmake
    paths.insert(0,cmake.CMAKE_BIN_DIR)
except ImportError:
    pass
paths.extend([str(tc),'C:/msys64/mingw64/bin','C:/msys64/usr/bin',env['PATH']])
env['PATH']=os.pathsep.join(paths)
env['PYTHONPATH']=os.pathsep.join(map(str,[tools/'env_tools/bk_py_libs',bt/'build_process']))
env.update(PYTHONUTF8='1',PYTHONIOENCODING='utf-8',CMAKE_POLICY_VERSION_MINIMUM='3.5',
           CMAKE_BUILD_PARALLEL_LEVEL='6',APP_VERSION='unknown',APP_NAME='picocalc',
           ARMINO_SOC_NAME='bk7258',PROJECT_NAME='picocalc',PROJECT='picocalc',
           ARMINO_AVDK_DIR=sdk.as_posix(),ARMINO_AP_DIR=(sdk/'ap').as_posix(),
           ARMINO_CP_DIR=(sdk/'cp').as_posix(),PROJECT_DIR=project.as_posix(),
           PROJECT_BUILD_DIR=build.as_posix(),PARTITIONS_DIR=part.as_posix(),
           ARMINO_TOOLS_PATH=tools.as_posix(),ARMINO_TOOL=(bt/'armino').as_posix(),
           SOC_SUPPORTED_TARGETS_AP='bk7257_ap bk7258_ap',SOC_SUPPORTED_TARGETS_CP='bk7257 bk7258',
           COMPILER_TOOLCHAIN_PATH=tc.as_posix(),CMD_TARGET='bk7258')

def run(*cmd,cwd=sdk):
    print('running',*cmd,flush=True)
    r=subprocess.run(cmd,env=env,cwd=cwd)
    if r.returncode: sys.exit(r.returncode)

for stage in args.steps:
    env['ARMINO_SOC']='bk7258'
    if stage=='pre':
        for name in ('auto_partition','ram_regions'):
            run(sys.executable,bt/'build_process'/('bk_build_'+name+'.py'))
    elif stage=='package':
        (build/'package').mkdir(exist_ok=True)
        run(sys.executable,bt/'build_process/bk_build_package.py',build,
            part/'bk_package.json',build/'package/build_summary.txt')
    else:
        cpu=stage[:2]
        soc='bk7258_ap' if cpu=='ap' else 'bk7258'
        base=sdk/cpu
        h=subprocess.check_output([sys.executable,bt/'compute_files_hash.py',
                                   base/'components/bk_libs'/soc/'libs'],env=env,cwd=base,text=True)
        env.update(ARMINO_DIR=base.as_posix(),ARMINO_PATH=base.as_posix(),ARMINO_SOC=soc,
                   SOC_SUPPORTED_TARGETS=env['SOC_SUPPORTED_TARGETS_'+cpu.upper()],LIB_HASH=h.strip())
        common=[sys.executable,bt/'armino','-B',(build/soc).as_posix(),'-P',project.as_posix()]
        if stage.endswith('init'): run(*common,'set-target',soc,cwd=base)
        else: run(*common,'build',cwd=base)

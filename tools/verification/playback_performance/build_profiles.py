"""Build dedicated PD5 measurement/observer trees; historical builds are never reused."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import subprocess
import sys
import time

if __package__ in (None, ''):
    sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from tools.verification.playback_performance import prepare_profiles as prepare


def _resolve_vcvars():
    """Resolve vcvars64.bat for the default VS2026 18.x toolset.

    CUEXIS_VCVARS wins when set; otherwise vswhere selects the installation matching
    CUEXIS_MSVC_VSWHERE_VERSION (default ``[18.0,19.0)``; use ``[17.0,18.0)`` for VS2022). No machine-specific VS path is
    hardcoded.
    """
    override = os.environ.get('CUEXIS_VCVARS')
    if override:
        path = Path(override)
        if not path.is_file():
            raise SystemExit(f'CUEXIS_VCVARS does not name a file: {path}')
        return path
    vswhere = (Path(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)'))
               / 'Microsoft Visual Studio/Installer/vswhere.exe')
    if not vswhere.is_file():
        raise SystemExit('vswhere.exe was not found; install Visual Studio 2026 18.x '
                         'or set CUEXIS_VCVARS')
    version_range = os.environ.get('CUEXIS_MSVC_VSWHERE_VERSION') or '[18.0,19.0)'
    completed = subprocess.run(
        [str(vswhere), '-latest', '-version', version_range, '-products', '*',
         '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
         '-property', 'installationPath'],
        capture_output=True, text=True)
    installation = completed.stdout.strip().splitlines()[0].strip() \
        if completed.returncode == 0 and completed.stdout.strip() else ''
    if not installation:
        raise SystemExit(
            f"No Visual Studio installation matching CUEXIS_MSVC_VSWHERE_VERSION="
            f"'{version_range}' with the x64 C++ toolchain was found; install Visual Studio "
            f"2026 18.x (default) or set CUEXIS_MSVC_VSWHERE_VERSION/CUEXIS_VCVARS")
    vcvars = Path(installation) / 'VC/Auxiliary/Build/vcvars64.bat'
    if not vcvars.is_file():
        raise SystemExit(f'vcvars64.bat was not found under {installation}')
    return vcvars


def _resolve_vcpkg():
    root = os.environ.get('VCPKG_ROOT') or os.environ.get('CUEXIS_VCPKG_ROOT')
    if not root:
        raise SystemExit('VCPKG_ROOT is not set; set it to the vcpkg checkout or pass --vcpkg')
    path = Path(root)
    if not (path / 'scripts/buildsystems/vcpkg.cmake').is_file():
        raise SystemExit(f'VCPKG_ROOT does not look like a vcpkg checkout: {path}')
    return path


def build(args):
    args.vcvars = args.vcvars if args.vcvars is not None else _resolve_vcvars()
    args.vcpkg = args.vcpkg if args.vcpkg is not None else _resolve_vcpkg()
    root = prepare.ROOT
    directory = build_directory(root, args.mode, args.build_dir)
    if args.build_dir is not None and directory.exists() and not args.incremental:
        raise ValueError('Explicit build directory already exists; use a fresh directory')
    args.output.mkdir(parents=True, exist_ok=True)
    setup = args.output / ('environment-' + str(time.time_ns()) + '.cmd')
    setup.write_text('@echo off\ncall "' + str(args.vcvars) + '" >nul\n'
                     'if errorlevel 1 exit /b %errorlevel%\nset\n', encoding='utf-8')
    for line in subprocess.check_output(['cmd.exe', '/d', '/c', str(setup)]).decode('utf-8', errors='replace').splitlines():
        if '=' in line:
            key, value = line.split('=', 1)
            if key:
                os.environ[key] = value
    os.environ.update(VCPKG_ROOT=str(args.vcpkg), VSLANG='2052')
    #  Match the repository wrapper: keep vcpkg on the same Visual Studio installation that vcvars
    #  came from, otherwise vcpkg probes the newest Visual Studio (for example VS2026) and its
    #  static libraries carry an STL ABI that does not link with the selected compiler. An explicit
    #  caller value wins.
    if not os.environ.get('VCPKG_VISUAL_STUDIO_PATH'):
        os.environ['VCPKG_VISUAL_STUDIO_PATH'] = str(args.vcvars.parents[3])
    metrics = args.mode == 'observer'
    config = 'Debug' if args.mode == 'debug' else 'Release'
    name = 'pd5-ready-' + args.mode
    preset = 'headless-debug' if config == 'Debug' else 'release'
    targets = ['cuexis_pd_baseline_probe', 'cuexis_pd_host_probe']
    if config == 'Release':
        targets += ['cuexis_execution_device_probe', 'cuexis_chart_capacity_probe', 'cuexis_player']
    commands = [('configure', ['cmake', '--preset', preset, '-B', str(directory), '--fresh',
        '-DCUEXIS_ENABLE_CHART_V5_CANDIDATE=ON', '-DCUEXIS_LIBRARY_TYPE=STATIC',
        '-DCUEXIS_PD_METRICS_TEST_ONLY=' + ('ON' if metrics else 'OFF'),
        '-DCUEXIS_ALLOCATION_LIFETIME_OBSERVER=' + ('ON' if args.mode == 'memory' else 'OFF'),
        '-DCUEXIS_PLAYBACK_TRACE_HARNESS=' + ('ON' if args.mode == 'release' else 'OFF'),
        '-DCUEXIS_WARNINGS_AS_ERRORS=ON']),
        ('build', ['cmake', '--build', str(directory), '--clean-first', '--target', *targets, '--parallel', '4'])]
    kernel = ctypes.windll.kernel32
    old = kernel.GetConsoleCP(), kernel.GetConsoleOutputCP()
    results = []
    try:
        for phase, command in commands:
            if args.incremental:
                if phase == 'configure':
                    continue
                command.remove('--clean-first')
            kernel.SetConsoleCP(65001)
            kernel.SetConsoleOutputCP(65001)
            path = args.output / (args.mode + '-' + phase + '-' + str(time.time_ns()) + '.log')
            print(name, phase, flush=True)
            with path.open('xb') as stream:
                result = subprocess.run(command, cwd=root, stdout=stream, stderr=subprocess.STDOUT,
                                        creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
            results.append({'command': command, 'phase': phase, 'exit_code': result.returncode,
                            'log': str(path), 'sha256': prepare.sha(path)})
            prepare.save_new(args.output / (args.mode + '-' + phase + '-' + str(time.time_ns()) + '.json'), results)
            print('exit=' + str(result.returncode) + ' log=' + str(path), flush=True)
            result.check_returncode()
    finally:
        kernel.SetConsoleCP(old[0])
        kernel.SetConsoleOutputCP(old[1])


def build_directory(root, mode, explicit=None):
    return (explicit if explicit is not None else root / 'out/build' / ('pd5-ready-' + mode)).resolve()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('mode', choices=['release', 'debug', 'observer', 'memory'])
    p.add_argument('--vcvars', type=Path,
                   help='vcvars64.bat; default resolves VS2026 18.x through vswhere, VS2022 17.x via CUEXIS_MSVC_VSWHERE_VERSION '
                        '(CUEXIS_MSVC_VSWHERE_VERSION/CUEXIS_VCVARS override)')
    p.add_argument('--vcpkg', type=Path,
                   help='vcpkg checkout; default from VCPKG_ROOT')
    p.add_argument('--output', type=Path, default=prepare.ROOT / 'out/pd5-complete-preparation-20261019/build')
    p.add_argument('--incremental', action='store_true')
    p.add_argument('--build-dir', type=Path, help='Explicit fresh build directory; --output is only for logs')
    build(p.parse_args())


if __name__ == '__main__':
    main()

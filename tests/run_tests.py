"""Chay toan bo test tren PC (can Zig: winget install zig.zig).
  python tests/run_tests.py   -> bien dich + chay property test (ban moi va ban goc) va bo chung minh.
Ban goc (original/) DUOC KY VONG sai P1b: do la phan vi du tran pdMS_TO_TICKS."""
import glob, os, shutil, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
zig = shutil.which('zig') or next(iter(glob.glob(os.path.expandvars(
    r'%LOCALAPPDATA%\Microsoft\WinGet\Packages\zig.zig*\zig-*\zig.exe'))), None)
if not zig:
    sys.exit('Khong tim thay zig (winget install zig.zig)')
B = ROOT / 'build'; B.mkdir(exist_ok=True)
T = ROOT / 'tests'
CC = [zig, 'cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(T / 'mock'), '-I', str(T)]

def build_run(name, inc, srcs, defs=(), expect_ok=True):
    exe = B / f'{name}.exe'
    subprocess.run([*CC, *defs, '-I', str(inc), *map(str, srcs), '-o', str(exe)], check=True)
    rc = subprocess.run([str(exe)]).returncode
    ok = (rc == 0) == expect_ok
    print(f'>>> {name}: {"DUNG KY VONG" if ok else "SAI KY VONG"} (exit {rc})\n')
    return ok

if __name__ == '__main__':
    results = [
        build_run('test_new', ROOT / 'Core/Inc', [T / 'sim.c', T / 'test_properties.c', ROOT / 'Core/Src/myI2C_demo.c']),
        build_run('test_original', ROOT / 'original/Core/Inc',
                  [T / 'sim.c', T / 'test_properties.c', ROOT / 'original/Core/Src/myI2C_demo.c'],
                  ['-DBUILD_ORIGINAL'], expect_ok=False),
        build_run('test_testcases', ROOT / 'Core/Inc', [T / 'sim.c', T / 'test_testcases.c', ROOT / 'Core/Src/myI2C_demo.c']),
        build_run('prove_invariants', ROOT / 'Core/Inc', [T / 'prove_invariants.c']),
        subprocess.run([sys.executable, str(T / 'mutation_test.py')]).returncode == 0,
    ]
    print('KET QUA: TAT CA DUNG KY VONG' if all(results) else 'KET QUA: CO MUC SAI KY VONG')
    sys.exit(0 if all(results) else 1)

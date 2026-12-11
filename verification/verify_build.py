"""Bien dich cheo (arm-none-eabi-gcc -Werror) code nhom voi stub thu vien myI2C.
Cach chay: python verification/verify_build.py      -> 'KET QUA: TAT CA PASS'
Chi chung minh code bien dich sach; hanh vi that phai kiem tren NUCLEO."""
import re, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
V = ROOT / 'verification'
GCC = shutil.which('arm-none-eabi-gcc') or r'C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.2 rel1\bin\arm-none-eabi-gcc.exe'
FLAGS = ['-mcpu=cortex-m0plus', '-mthumb', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
         '-Wconversion', '-Wshadow', '-DSTM32G0B1xx']
INC = ['-I', str(ROOT / 'Core/Inc'), '-I', str(V / 'stub'), '-I', str(V / 'cmsis'), '-I', str(V / 'freertos')]
DEMO, RTOS = ROOT / 'Core/Src/myI2C_demo.c', ROOT / 'Core/Src/myI2C_rtos_demo.c'

def main_snippet(tmp):
    txt = (ROOT / 'Core/Src/main_user_code.c.txt').read_text(encoding='utf8')
    tpl = (V / 'main_snippet_template.c').read_text(encoding='utf8')
    for name, body in re.findall(r'/\* USER CODE BEGIN (\w+)[^\n]*\n(.*?)/\* USER CODE END \1 \*/', txt, re.S):
        tpl = tpl.replace(f'/*@{name}@*/', body)
    assert '/*@' not in tpl, 'thieu khoi USER CODE trong main_user_code.c.txt'
    out = Path(tmp) / 'main_snippet.c'
    out.write_text('#include "cmsis_os_stub.h"\n' + tpl, encoding='utf8')
    return out

def it_snippet(tmp):
    txt = (ROOT / 'Core/Src/stm32g0xx_it_user_code.c.txt').read_text(encoding='utf8')
    out = Path(tmp) / 'it_snippet.c'
    out.write_text(txt, encoding='utf8')
    return out

def build(name, srcs, defs=(), expect_fail=False):
    with tempfile.TemporaryDirectory() as tmp:
        srcs = [main_snippet(tmp) if s == 'MAIN' else (it_snippet(tmp) if s == 'IT' else s) for s in srcs]
        errs = []
        for s in srcs:
            r = subprocess.run([GCC, *FLAGS, *defs, *INC, '-c', str(s), '-o', str(Path(tmp) / 'x.o')],
                               capture_output=True, text=True)
            if r.returncode:
                errs.append(r.stderr)
    ok = (not errs) if not expect_fail else (errs and all('must be 1, 2, 3, or 4' in e for e in errs))
    print(('PASS ' if ok else 'FAIL ') + name)
    if not ok:
        print(''.join(errs))
    return ok

cases = [(f'SCENARIO_{n}_{k}kHz', [DEMO, RTOS, 'MAIN', 'IT'],
          [f'-DMYI2C_ACTIVE_SCENARIO_OVERRIDE={n}'] + ([] if k == 100 else ['-DDEMO_SPEED_400']), False)
         for n in (1, 2, 3, 4) for k in (100, 400)]
cases += [('SCENARIO_DEFAULT', [DEMO, RTOS, 'MAIN', 'IT'], [], False),
          ('SCENARIO_0_PHAI_BAO_LOI', [RTOS], ['-DMYI2C_ACTIVE_SCENARIO_OVERRIDE=0'], True),
          ('SCENARIO_5_PHAI_BAO_LOI', [RTOS], ['-DMYI2C_ACTIVE_SCENARIO_OVERRIDE=5'], True)]
failed = sum(not build(*c) for c in cases)
print('KET QUA: TAT CA PASS' if not failed else f'KET QUA: {failed} bien the FAIL')
sys.exit(1 if failed else 0)

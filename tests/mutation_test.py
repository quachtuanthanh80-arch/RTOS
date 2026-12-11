"""Mutation test: moi dot bien phai bi test_properties bat (exit != 0).
  python tests/mutation_test.py   -> in 'BAT x/N', exit 0 chi khi bat du."""
import shutil, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from run_tests import ROOT, B, T, CC

SRC = 'Core/Src/myI2C_demo.c'
HDR = 'Core/Inc/myI2C_demo.h'
MUTANTS = [
    ('chunk_khong_chia_page', HDR,
     '    return (len < room) ? len : room;', '    (void)room;\n    return len;'),
    ('mstoticks_tran_so', HDR,
     'return (ms >= (uint32_t)portMAX_DELAY) ? (TickType_t)(portMAX_DELAY - 1U) : (TickType_t)ms;',
     'return pdMS_TO_TICKS(ms);'),
    ('bo_don_notification', SRC,
     '        /* Don notification du neu ISR hoan tat truoc khi vao ulTaskNotifyTake. */\n'
     '        (void)ulTaskNotifyTake(pdTRUE, 0U);\n', ''),
    ('bo_it_done_trong_finish', SRC,
     'if (hi2c->Instance != I2C1 || it_done != 0U) {', 'if (hi2c->Instance != I2C1) {'),
    ('bo_deinit_khi_timeout', SRC, '        (void)myI2C_DeInit(&hi2c1);\n', ''),
    ('bo_bus_fault_wait_write', SRC,
     ' || (myI2C_GetError(&hi2c1) & DEMO_I2C_BUS_FAULT) != 0U', ''),
    ('bo_kiem_tra_bien_write', SRC,
     ' || (uint32_t)word_addr + len > DEMO_EEPROM_SIZE', ''),
    ('bo_kiem_tra_bien_read_it', SRC,
     'timeout_ms == 0U ||\n        (uint32_t)mem_addr + len > DEMO_EEPROM_SIZE', 'timeout_ms == 0U'),
    ('bo_bus_recover_khi_timeout', SRC, '        (void)Demo_BusRecover();\n', ''),
    ('bus_recover_bo_stop', SRC,
     '        bus_write(DEMO_BUS_SDA_PIN, GPIO_PIN_RESET);\n        bus_half_period();\n'
     '        bus_write(DEMO_BUS_SCL_PIN, GPIO_PIN_SET);\n        bus_half_period();\n'
     '        bus_write(DEMO_BUS_SDA_PIN, GPIO_PIN_SET);\n        bus_half_period();\n', ''),
    ('bus_recover_1_vong', HDR,
     '#define DEMO_BUS_RECOVER_ROUNDS 5U', '#define DEMO_BUS_RECOVER_ROUNDS 1U'),
]

def read(p):
    return (ROOT / p).read_text(encoding='utf-8').replace('\r\n', '\n')

def main():
    caught, bad = 0, 0
    for name, rel, old, new in MUTANTS:
        d = B / 'mut' / name
        shutil.rmtree(d, ignore_errors=True)
        (d / 'Inc').mkdir(parents=True)
        for f in (ROOT / 'Core/Inc').iterdir():
            shutil.copy(f, d / 'Inc' / f.name)
        (d / 'myI2C_demo.c').write_text(read(SRC), encoding='utf-8', newline='\n')
        target = d / 'myI2C_demo.c' if rel == SRC else d / 'Inc' / 'myI2C_demo.h'
        text = read(rel)
        assert text.count(old) == 1, f'{name}: chuoi cu xuat hien {text.count(old)} lan'
        target.write_text(text.replace(old, new), encoding='utf-8', newline='\n')
        exe = d / 'test.exe'
        cp = subprocess.run([*CC, '-I', str(d / 'Inc'), str(T / 'sim.c'), str(T / 'test_properties.c'),
                             str(d / 'myI2C_demo.c'), '-o', str(exe)], capture_output=True, text=True)
        if cp.returncode != 0:
            bad += 1
            print(f'LOI DOT BIEN {name}:\n{cp.stderr}')
            continue
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        out = (r.stdout + r.stderr).strip().splitlines()
        if r.returncode != 0:
            caught += 1
            print(f'  BI BAT   {name} (exit {r.returncode}) | {out[-1] if out else ""}')
        else:
            print(f'  SONG SOT {name}')
    print(f'BAT {caught}/{len(MUTANTS)}')
    return caught == len(MUTANTS) and bad == 0

if __name__ == '__main__':
    sys.exit(0 if main() else 1)

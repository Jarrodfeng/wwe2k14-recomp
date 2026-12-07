# S115 ENTRSYNC: builds tools/tests/entrance_sync_unit.cpp (the shipped src/entrance_sync_core.h: the drift check, simulated 45-54 fps entrances) and runs it.
# Output: out/tools/entrance_sync_unit.exe (gitignored).
import subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[2]
exe = root / 'out' / 'tools' / 'entrance_sync_unit.exe'
exe.parent.mkdir(parents=True, exist_ok=True)
clang = r'C:\Program Files\LLVM\bin\clang++.exe'
b = subprocess.run([clang, '-std=c++20', '-O1', '-Wall', '-Wextra', '-D_CRT_SECURE_NO_WARNINGS', '-o', str(exe), str(root / 'tools' / 'tests' / 'entrance_sync_unit.cpp')], capture_output=True, text=True, timeout=300)
if b.returncode:
    print(b.stdout + b.stderr)
    print('FAIL: build')
    sys.exit(1)
r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
print(r.stdout.strip())
sys.exit(r.returncode)

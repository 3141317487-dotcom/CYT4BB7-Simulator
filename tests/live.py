"""Check the Windows in-app compiler using only a disposable standalone copy."""
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
(root / "build").mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=root / "build", prefix="live-test-") as folder:
    work = Path(folder)
    for name in ("src", "maps", "algorithms"):
        shutil.copytree(root / name, work / name)
    shutil.copy(root / "build.py", work)
    (work / "disposable-test").touch()
    (work / "board_settings.h").write_text(
        '#pragma once\n#define WITH_PROJECT 0\n#define RING_TRIAL 0\n#define BUILD_ID "test"\n'
        '#define MT9V03X_W 188\n#define MT9V03X_H 120\n#define MT9V03X_FPS_DEF 50\n')
    flags = ["-I.", "-Isrc", "-Ialgorithms"]
    subprocess.run(["gcc", *flags, "-c", "src/controller.c", "algorithms/pvc.c"], cwd=work, check=True)
    exe = work / "simulator-solo.exe"
    subprocess.run(["g++", "-O2", "-std=c++17", *flags, "src/sim.cpp", "src/track.cpp",
                    "src/ui.cpp", root / "tests/live.cpp", "controller.o", "pvc.o", "-static",
                    "-lgdi32", "-lgdiplus", "-luser32", "-o", exe], cwd=work, check=True)
    subprocess.run([exe], cwd=work, check=True)

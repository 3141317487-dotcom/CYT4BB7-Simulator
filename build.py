"""Build only PC files. Nothing is written to the IAR project."""
from pathlib import Path
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
import re
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent / "CYT4BB7_Library/Seekfree_CYT4BB_Opensource_Library/project"
CODE = PROJECT / "code"
LIB = PROJECT.parent / "libraries"
BUILD = HERE / "build"
EXE = HERE / "simulator.exe"
MAIN = PROJECT / "user/main_cm7_0.c"
CROSS = CODE / "cross.c"


def text(path):
    data = path.read_bytes().replace(b"\r\n", b"\n")
    try:
        return data.decode("utf-8-sig")
    except UnicodeDecodeError:
        return data.decode("gb18030")


def board_settings():
    settings = ["#pragma once"]
    for path, names in [
        ("zf_device/zf_device_mt9v03x.h", ["MT9V03X_W", "MT9V03X_H", "MT9V03X_FPS_DEF"]),
        ("zf_driver/zf_driver_pwm.h", ["PWM_DUTY_MAX"]),
    ]:
        header = text(LIB / path)
        for key in names:
            m = re.search(rf"(?m)^\s*#define\s+{key}\s+\(?\s*(\d+)\b", header)
            if not m:
                raise ValueError(f"Check {key} in {path}")
            settings.append(f"#define {key} {m[1]}")
    return "\n".join(settings) + "\n"


def adapt_main(source):
    # Keep process_image, state, side selection and steering in their original
    # order. Fail visibly on a changed main loop instead of running stale code.
    def one(pattern):
        found = list(re.finditer(pattern, source, re.M))
        if len(found) != 1:
            raise ValueError(f"Check main_cm7_0.c adapter, expected one match for {pattern}")
        return found[0]

    main = one(r"^int\s+main\s*\(\s*void\s*\)")
    start = one(r"^\s*if\s*\(\s*mt9v03x_finish_flag\s*!=\s*0\s*\)\s*\{")
    sample = one(r"^[ \t]*track_valid\s*=\s*1\s*;")
    end = one(r"^[ \t]*mt9v03x_finish_flag\s*=\s*0\s*;\s*\}")
    image = one(r"^void\s+process_image\s*\(\s*(?:void)?\s*\)\s*\{")
    # Snapshot the in-scope parameters even when neither seed is found. These
    # observations only exist in the generated PC file in build/project.
    scan = one(r"^[ \t]*ipts0_num\s*=\s*sizeof\s*\(\s*ipts0\s*\)")
    if not main.start() < start.start() < sample.start() < end.start() < image.start() < scan.start():
        raise ValueError("Unexpected frame loop order. Check main_cm7_0.c")
    def line(i):
        return f'\n#line {source.count(chr(10), 0, i)+1} "{MAIN.as_posix()}"\n'
    return (
        line(0) + source[:main.start()] + "static void firmware_frame(void) {"
        + line(start.start()) + source[start.start():sample.end()]
        + " observed_aim = aim_idx; observed_pure = pure_angle;"
        + (" (void)aim_idx_near;" if re.search(r"\bint\s+aim_idx_near\s*=", source) else "")
        + source[sample.end():end.end()] + "\n}\n"
        + line(image.start()) + source[image.start():scan.start()]
        + "    observed_thresholds = (Thresholds){threshold, block_size, clip_value};"
        + line(scan.start()) + source[scan.start():]
    )


def adapt_cross():
    # Keep the cross module in the same PC translation unit as the camera
    # tables. Move only its persistent counter to file scope so that reset and
    # re-evaluating a paused frame can restore it together with cross_type.
    source, count = re.subn(r"(?m)^[ \t]*static\s+int\s+not_have_line\s*=\s*0\s*;",
                            "", text(CROSS))
    if count != 1:
        raise ValueError("Check cross.c state adapter for not_have_line")
    return f'static int not_have_line;\n#line 1 "{CROSS.as_posix()}"\n' + source + "\n"


def sweep_source(frame, output):
    """Historical threshold comparison, separate from the runtime GUI knobs.

    Selector 0 uses the current firmware. Other rows reproduce the original
    fixed-seed, unbounded local-threshold comparison on identical images.
    """
    declarations = []
    for name in ("threshold", "block_size", "clip_value"):
        # The window and subtraction now have file scope. Apply the test
        # overrides to their generated PC copies at the start of each frame.
        if name != "threshold":
            pattern = rf"(?m)^(static\s+)const\s+int\s+{name}\s*=\s*(\d+)\s*;"
            frame, count = re.subn(pattern, rf"\g<1>int {name} = \2;", frame)
            if count != 1:
                raise ValueError(f"Check the sweep adapter for {name}")
            default = re.search(rf"static int {name} = (\d+);", frame)[1]
            frame = frame.replace("static void firmware_frame(void) {",
                                  "static void firmware_frame(void) {\n"
                                  f"    {name} = pc_sweep_threshold ? pc_sweep_{name} : {default};")
            declarations.append(f"extern int pc_sweep_{name};")
            continue
        pattern = rf"(?m)^([ \t]*{name}\s*=\s*)([^;\n]+);"
        frame, count = re.subn(pattern, rf"\g<1>pc_sweep_threshold ? pc_sweep_{name} : (\2);", frame)
        if count != 1:
            raise ValueError(f"Check the sweep adapter for {name}")
        declarations.append(f"extern int pc_sweep_{name};")
    image = text(CODE / "imgproc.c")
    marker = "return func_limit_ab(local, 64, 160);"
    if image.count(marker) != 1:
        raise ValueError("Check the historical threshold comparison in sweep_source()")
    image = image.replace(marker, "extern int pc_sweep_threshold;\n"
                                  "    if (pc_sweep_threshold) return local;\n    " + marker)
    (output / "imgproc.c").write_text(image, encoding="utf-8")
    return "\n".join(declarations) + "\n" + frame


def ring_trial(frame, output):
    """Only the dedicated PC trial changes the ring parameters."""
    def replace_once(source, old, new):
        if source.count(old) != 1:
            raise ValueError(f"Ring trial adapter out of sync: {old}")
        return source.replace(old, new)

    circle = text(CODE / "circle.h")
    circle = replace_once(circle, "> 1.0 / sample_dist && circle->missing_frames > 2",
                          "> 0.8 / sample_dist && circle->missing_frames > 2")
    circle = replace_once(circle, "< 0.1 / sample_dist", "< 0.33 / sample_dist")
    (output / "ring_trial.h").write_text(circle, encoding="utf-8")
    frame = replace_once(frame, '#include "circle.h"', '#include "ring_trial.h"')
    return frame


def tune_frame(frame, ring):
    """Expose the project's numeric defaults and change only its host copy."""
    defaults = {}
    def field(name, pattern, replacement, count=1):
        nonlocal frame
        matches = list(re.finditer(pattern, frame, re.M))
        if len(matches) != count:
            raise ValueError(f"Check PC parameter {name} in main_cm7_0.c")
        defaults[name] = matches[0][1]
        frame = re.sub(pattern, replacement, frame, flags=re.M)

    for name in ("begin_y", "block_size", "clip_value"):
        field(name, rf"^static\s+const\s+int\s+{name}\s*=\s*(\d+)\s*;",
              f"static int {name};")
    field("offset", r"const int begin_x\s*=\s*(\d+)\s*;",
          "const int begin_x = (int)pc.v[T_OFFSET];")
    aims = list(re.finditer(r"^[ \t]+aim_distance\s*=\s*([0-9.]+f?)\s*;",frame,re.M))
    if len(aims) != 2:
        raise ValueError("Check normal and cross aim_distance assignments in main_cm7_0.c")
    for key, match in reversed(list(zip(("aim", "cross"), aims))):
        defaults[key] = match[1]
        frame = frame[:match.start(1)] + "pc.v[T_" + key.upper() + "]" + frame[match.end(1):]
    field("limit", r"angle\s*=\s*func_limit_ab\(angle,\s*-([0-9.]+f?),\s*\1\);",
          "angle = func_limit_ab(angle, -pc.v[T_LIMIT], pc.v[T_LIMIT]);")
    if frame.count("process_image();") != 1:
        raise ValueError("Check process_image call in main_cm7_0.c")
    defaults["ring_row"] = "79" if ring else defaults["begin_y"]
    frame = frame.replace("process_image();", """begin_y = (int)pc.v[
                circle.phase >= CIRCLE_IN && circle.phase <= CIRCLE_END ? T_RING_ROW : T_ROW];
            block_size = (int)pc.v[T_WINDOW];
            clip_value = (int)pc.v[T_CLIP];
            process_image();""")
    return "".join(f"#define PC_{k.upper()} {v}\n" for k,v in defaults.items()) + frame


def incremental_objects(output, sources, flags, live):
    """Cache the preprocessed translation units, including host headers and generated .inc."""
    cache = output / "cache"
    cache.mkdir(exist_ok=True)
    def compile_one(src):
        c = src.suffix == ".c"
        cc = "gcc" if c else "g++"
        cmd = [cc, "-std=c11" if c else "-std=c++17", *flags]
        obj = cache / (src.name+".o")
        stamp = cache / (src.name+".sha256")
        compiler = Path(shutil.which(cc))
        key = hashlib.sha256(str((cmd, str(compiler), compiler.stat().st_mtime_ns)).encode())
        pre = subprocess.run([*cmd, "-E", src], stdout=subprocess.PIPE, check=True).stdout
        key.update(pre)
        signature = key.hexdigest()
        if obj.exists() and stamp.exists() and stamp.read_text() == signature:
            if live:
                print("  Cached", src.name, flush=True)
            return obj
        print("  Compile", src.name, flush=True)
        tmp = obj.with_suffix(".pending")
        lang = "cpp-output" if c else "c++-cpp-output"
        subprocess.run([*cmd, "-x", lang, "-c", "-", "-o", tmp], input=pre, check=True)
        stamp.unlink(missing_ok=True)
        tmp.replace(obj)
        stamp.write_text(signature)
        return obj
    with ThreadPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as pool:
        return list(pool.map(compile_one, sources))


def build(test=False, probe=False, solo=False, quick=False, ui_test=False, sweep=False, ring=False, live=False):
    os.chdir(HERE)
    standalone = test or solo
    output = BUILD / ("solo" if standalone else "sweep" if sweep else "ring" if ring else "project")
    if live:
        print("Reading simulator and controller sources...", flush=True)
    output.mkdir(exist_ok=True, parents=True)
    sources = [Path("src/controller.c"), Path("algorithms/pvc.c")]
    if standalone:
        settings = ("#pragma once\n#define WITH_PROJECT 0\n#define MT9V03X_W 188\n"
                    "#define MT9V03X_H 120\n#define MT9V03X_FPS_DEF 50\n")
    else:
        # Compile imgproc.c once, inside a PC wrapper so its file-local threshold
        # function is also available to the read-only binary image preview.
        sources.append(Path("src/host/project_vision.c"))
        sources.extend(CODE / f"{n}.c" for n in ("camera_param", "pid", "smotor"))
        settings = board_settings() + "#define WITH_PROJECT 1\n"
        frame = adapt_main(text(MAIN))
        ppm = re.search(r"(?m)^\s*static\s+(?:const\s+)?float\s+pixel_per_meter\s*=\s*([0-9.]+)[fF]?\s*;", frame)
        if not ppm or not float(ppm[1]) > 0:
            raise ValueError("Check inverse perspective scale pixel_per_meter in main_cm7_0.c")
        settings += f"#define PC_PIXELS_PER_METER {float(ppm[1])}f\n"
        if ring:
            frame = ring_trial(frame, output)
        (output / "firmware_frame.inc").write_text(sweep_source(frame, output) if sweep else tune_frame(frame, ring), encoding="utf-8")
        (output / "firmware_cross.inc").write_text(adapt_cross(), encoding="utf-8")
    settings += f"#define RING_TRIAL {int(ring)}\n"
    settings += f"#define PC_SWEEP {int(sweep)}\n"
    revision = "test"
    dest = HERE / "simulator-solo.exe" if solo else HERE / "simulator-ring.exe" if ring else EXE
    if not any((test, probe, ui_test, sweep)):
        stamp = output / "inputs.sha256"
        watched = [Path(__file__), *Path("src").rglob("*"), *Path("algorithms").glob("*")]
        if not standalone:
            watched.extend([MAIN, CROSS, CODE / "imgproc.c", *sources, *CODE.glob("*.h"), LIB / "zf_device/zf_device_mt9v03x.h",
                            LIB / "zf_driver/zf_driver_pwm.h"])
        digest = hashlib.sha256()
        for path in sorted(set(watched)):
            if path.is_file():
                digest.update(str(path).encode())
                digest.update(hashlib.sha256(path.read_bytes()).digest())
        revision = digest.hexdigest()
        if (quick or live) and dest.is_file() and stamp.exists() and stamp.read_text() == revision:
            if live:
                subprocess.run([dest, "--smoke"], check=True, timeout=20)
            print("Up to date:", dest.name, revision[:8], flush=True)
            return
        print("Building", dest.name, revision[:8], flush=True)
    if revision == "test":
        settings += '#define BUILD_ID "test"\n'
    else:
        settings += '#ifdef __cplusplus\nextern const char pc_build_id[];\n#define BUILD_ID pc_build_id\n#endif\n'
        (output / "version.cpp").write_text(f'extern const char pc_build_id[] = "{revision[:8]}";\n')
    (output / "board_settings.h").write_text(settings, encoding="utf-8")
    for tool in ("gcc", "g++"):
        if not shutil.which(tool):
            raise RuntimeError(f"{tool} missing. Add MinGW-w64 bin to PATH.")
    flags = ["-O2", "-Wall", "-Wextra", "-I" + str(output), "-Isrc/host", "-Isrc", "-Ialgorithms"]
    if not standalone:
        flags.append("-I" + str(CODE))
    objs = []
    if revision != "test":
        entries = [*sources, *sorted(Path("src").glob("*.cpp")), output / "version.cpp"]
        objs = incremental_objects(output, entries, flags, live)
    for src in sources if revision == "test" else []:
        if live:
            print("  CC", src.name, flush=True)
        obj = output / (src.stem + ".o")
        subprocess.run(["gcc", "-std=c11", *flags, "-c", src, "-o", obj], check=True)
        objs.append(obj)
    if ui_test:
        check = output / "ui-test.exe"
        subprocess.run(["g++", "-std=c++17", *flags, "src/track.cpp", "src/sim.cpp", "src/ui.cpp",
                        "tests/ui.cpp", *objs, "-static", "-lgdiplus", "-lgdi32", "-luser32", "-lcomdlg32",
                        "-o", check], check=True)
        subprocess.run([check], check=True)
        return
    if test or probe or sweep:
        check = output / "check.exe"
        checks = ["tests/thresholds.cpp"] if sweep else ["tests/check.cpp", "tests/noise.cpp"]
        subprocess.run(["g++", "-std=c++17", *flags, "src/track.cpp", "src/sim.cpp",
                        *checks, *objs, "-static", "-o", check], check=True)
        subprocess.run([check], check=True)
        return
    if live:
        print("  CXX simulator + UI, linking...", flush=True)
    resource = output / "app.res.o"
    subprocess.run(["windres", "-I", "src", "-i", "src/app.rc", "-O", "coff", "-o", resource], check=True)
    objs.append(resource)
    tmp = output / dest.name
    subprocess.run(["g++", "-std=c++17", *flags, *objs,
                    "-static", "-s", "-mwindows", "-lgdiplus", "-lgdi32", "-luser32", "-lcomdlg32",
                    "-o", tmp], check=True)
    if live:
        print("Checking startup and first frame...", flush=True)
        subprocess.run([tmp, "--smoke"], check=True, timeout=20)
        # Windows permits renaming an executing image, but blocks overwriting it.
        backup = output / "previous.exe"
        if dest.exists():
            try:
                dest.replace(backup)
            except PermissionError:
                # A second window can still be running the previous image.
                backup = output / f"previous-{os.getpid()}.exe"
                dest.replace(backup)
        try:
            tmp.replace(dest)
        except OSError:
            if not dest.exists() and backup.exists():
                backup.replace(dest)
            raise
    else:
        try:
            tmp.replace(dest)
        except PermissionError as err:
            raise RuntimeError(f"Cannot replace {dest.name}. Close the running simulator and retry.") from err
    stamp.write_text(revision)
    print("Built", dest, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--test", action="store_true", help="test without reading the firmware")
    group.add_argument("--probe", action="store_true", help="compare against the firmware")
    group.add_argument("--sweep", action="store_true", help="replay matched frames in an isolated threshold experiment")
    group.add_argument("--ui-test", action="store_true", help="exercise desktop rendering and controls")
    group.add_argument("--solo", action="store_true", help="build without the IAR project")
    group.add_argument("--ring", action="store_true", help="build separate PC ring parameter trial")
    parser.add_argument("--live", action="store_true", help="build and verify before replacing the running PC version")
    parser.add_argument("--quick", action="store_true", help="skip building if inputs are unchanged")
    try:
        build(**vars(parser.parse_args()))
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as err:
        if isinstance(err, subprocess.CalledProcessError):
            sys.exit(f"Build failed: {err.cmd[0]} exited with {err.returncode}. See diagnostics above.")
        sys.exit(f"Build failed: {err}")

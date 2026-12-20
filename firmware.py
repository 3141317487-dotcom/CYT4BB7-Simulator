"""Build an isolated CYT4BB7 M7_0 image. Only the explicit flash action opens a probe."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from datetime import datetime

from build import HERE, PROJECT

ROOT = PROJECT.parent
CONFIG = Path("project/iar/project_config")
TARGET = "cyt4bb7_cm_7_0"
OUTPUT = HERE / "build/firmware"
MANIFEST = OUTPUT / "image.json"
IAR = Path(os.environ.get("CYT4_IAR", r"F:\IAR\EWARM-9.40.1"))
BIN = IAR / "common/bin"
TEMPLATES = ROOT / CONFIG / "settings"
IMAGES = [TARGET + ext for ext in (".hex", ".out")]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def sources(copy_to=None):
    # Copy only build inputs. Do not pick up IDE caches or existing target binaries.
    h = hashlib.sha256()
    for part in ["libraries", "project/code", "project/user", "project/iar/icf", CONFIG / (TARGET+".ewp")]:
        base = ROOT / part
        require(base.exists(), f"缺少工程文件 {base}")
        for path in sorted(base.rglob("*")) if base.is_dir() else [base]:
            if not path.is_file():
                continue
            rel = path.relative_to(ROOT)
            data = path.read_bytes()
            h.update(rel.as_posix().encode() + b"\0" + hashlib.sha256(data).digest())
            if copy_to:
                dest = copy_to / rel
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(data)
    return h.hexdigest()


def check_hex(path):
    base = 0
    count = 0
    end = vector = False
    for line in path.read_text("ascii").splitlines():
        require(line.startswith(":") and not end, "HEX 记录格式错误")
        rec = bytes.fromhex(line[1:])
        require(len(rec) >= 5 and len(rec) == rec[0]+5 and sum(rec) % 256 == 0, "HEX 长度或校验和错误")
        size, kind = rec[0], rec[3]
        offset = int.from_bytes(rec[1:3], "big")
        value = rec[4:-1]
        if kind == 0:
            address = base + offset
            require(0x10080000 <= address and address+size <= 0x10280000, "数据超出 M7_0 允许的代码区")
            vector |= address == 0x10080000 and size >= 8
            count += size
        elif kind == 4 and size == 2 and not offset:
            base = int.from_bytes(value, "big") << 16
        elif kind == 1 and not size and not offset:
            end = True
        else:
            require(kind == 5 and size == 4 and not offset, "不支持的 HEX 记录")
    require(end and vector and count, "HEX 缺少入口向量或结束记录")
    return count


def run(command, cwd):
    require(command[0].is_file(), f"找不到 {command[0]}，请检查 CYT4_IAR")
    with subprocess.Popen(command, cwd=cwd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as proc:
        for raw in proc.stdout:
            try:
                line = raw.decode("utf8")
            except UnicodeDecodeError:
                line = raw.decode("mbcs", "replace")
            print(line.rstrip())
        require(proc.wait() == 0, f"{command[0].name} 执行失败，退出码 {proc.returncode}")


def build():
    MANIFEST.unlink(missing_ok=True)
    print("IAR  ·  Debug  /  CYT4BB7 M7_0    正在复制已保存的工程源码")
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent, prefix="m7-") as folder:
        root = Path(folder)
        stamp = sources(root)
        config = root / CONFIG
        run([BIN/"iarbuild.exe", config/(TARGET+".ewp"), "-build", "Debug",
             "-parallel", "4", "-log", "warnings"], config)
        exe = config / "Debug_m7_0/Exe"
        size = check_hex(exe / IMAGES[0])
        require((exe/IMAGES[1]).stat().st_size > 0, "本次未生成 OUT")
        require(sources() == stamp, "编译过程中源码已变化，请重新生成")
        for file in IMAGES:
            (exe/file).replace(OUTPUT/file)
    info = dict(target=TARGET, source=stamp, created=datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
                size=size, files={f:digest(OUTPUT/f) for f in IMAGES})
    # Manifest is the commit point. A failed build cannot arm an older image.
    tmp = MANIFEST.with_suffix(".tmp")
    tmp.write_text(json.dumps(info, indent=2), encoding="utf8")
    tmp.replace(MANIFEST)
    print(f"HEX 校验通过    {size:,} 字节    SHA-256  {info['files'][IMAGES[0]][:16]}")
    print(OUTPUT/IMAGES[0])


def prepare():
    require(MANIFEST.exists(), "请先成功生成 HEX")
    info = json.loads(MANIFEST.read_text(encoding="utf8"))
    require(info["target"] == TARGET and sources() == info["source"], "工程已变化，请重新生成 HEX")
    for name in IMAGES:
        require(digest(OUTPUT/name) == info["files"][name], f"{name} 已改变，请重新生成")
    check_hex(OUTPUT/IMAGES[0])
    # C-SPY consumes the ELF. Ensure it contains exactly the verified HEX image.
    with tempfile.TemporaryDirectory(dir=OUTPUT) as temp:
        verify = Path(temp)/"verify.hex"
        tool = IAR/"arm/bin/ielftool.exe"
        require(tool.is_file(), "未找到 IAR ielftool.exe")
        subprocess.run([tool, "--ihex", OUTPUT/IMAGES[1], verify], check=True,
                       stdout=subprocess.DEVNULL, timeout=30)
        require(digest(verify) == info["files"][IMAGES[0]], "OUT 转换结果与 HEX 不一致")
        print("OUT 与 HEX 逐字节比对通过")
    files = []
    for kind in ("general", "driver"):
        template = TEMPLATES / f"{TARGET}.Debug.{kind}.xcl"
        require(template.is_file(), "缺少 C-SPY 配置，请先在 IAR 配置 M7_0 的 CMSIS-DAP 调试会话")
        config = template.read_text(encoding="utf-8-sig")
        if kind == "general":
            # Use the same ELF as the HEX, never the last output in the IDE directory.
            config, n = re.subn(r'(?im)^"[^"\r\n]*[\\/]cyt4bb7_cm_7_0\.out"\s*$',
                                lambda m: '"'+str(OUTPUT/IMAGES[1])+'"\n', config)
            require(n == 1 and config.lower().count(".out") == 1 and
                    "FlashCYT4_CF4M_WF256K.board" in config, "C-SPY 固件或 Flash Loader 配置不符")
        else:
            for key in ("--jet_probe=cmsisdap", "--drv_interface=SWD", "--jet_board_did=M7_0",
                        "--device=CYT4BB_M7"):
                require('"'+key+'"' in config, f"调试器配置不符，缺少 {key}")
        for name in re.findall(r'[A-Za-z]:[\\/][^"\r\n]+', config):
            require(Path(name).is_file(), f"C-SPY 配置路径失效 {name}")
        dest = OUTPUT / (kind+".xcl")
        dest.write_text(config, encoding="utf8")
        files.append(dest)
    tool = BIN/"CSpyBat.exe"
    require(tool.is_file(), "未找到 CSpyBat.exe")
    print(f"预检通过    {info['created']}    CMSIS-DAP / SWD / M7_0")
    print(f"OUT SHA-256   {info['files'][IMAGES[1]][:16]}")
    print("CONFIRM " + digest(MANIFEST))
    return [tool, "-f", files[0], "--download_only", "--timeout", "120000", "--backend", "-f", files[1]]


def main():
    import msvcrt
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["build", "check", "flash"])
    parser.add_argument("--confirm", help="SHA-256 of the confirmed manifest")
    args = parser.parse_args()
    OUTPUT.mkdir(exist_ok=True, parents=True)
    with (OUTPUT/"job.lock").open("a+b") as lock:
        lock.seek(0)
        try:
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            raise ValueError("另一个窗口正在使用固件工具")
        if args.action == "build":
            build()
        else:
            if args.action == "flash":
                require(args.confirm and args.confirm == digest(MANIFEST), "请重新确认本次生成的固件")
            command = prepare()
            if args.action == "flash":
                print("正在下载，请勿断开调试器或电源")
                run(command, OUTPUT)
                print("C-SPY 下载命令执行完成")
            else:
                print("离线检查结束，未连接或操作硬件。")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print(f"ERROR    {exc}")
        sys.exit(1)

"""Exercise real build artefacts offline. No debugger process is launched."""
from pathlib import Path
import json
import shutil
import sys
import tempfile
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import firmware as fw


def reject(action):
    try:
        action()
    except ValueError as exc:
        print("PASS blocked:", exc)
        return
    raise AssertionError("Expected rejection")


def tests():
    with tempfile.TemporaryDirectory() as tmp, patch.object(fw, "run") as invoke:
        output = Path(tmp)
        files = [*fw.IMAGES, "image.json"]
        for name in files:
            shutil.copyfile(fw.OUTPUT/name, output/name)
        with patch.object(fw, "OUTPUT", output), patch.object(fw, "MANIFEST", output/"image.json"):
            info = json.loads(fw.MANIFEST.read_text())
            assert fw.check_hex(output/files[0]) == info["size"]
            digest = fw.digest(fw.MANIFEST)
            with patch.object(sys, "argv", ["firmware.py","flash","--confirm","invalid"]):
                reject(fw.main)
            with patch.object(fw, "sources", return_value="old-code"):
                reject(fw.prepare)
            with patch.object(fw, "sources", return_value=info["source"]):
                for name in fw.IMAGES:
                    path = output/name
                    original = path.read_bytes()
                    path.write_bytes(original+b"corrupt")
                    reject(fw.prepare)
                    if name.endswith(".hex"):
                        reject(lambda: fw.check_hex(path))
                    path.write_bytes(original)
                invoke.assert_not_called()
                with patch.object(sys, "argv", ["firmware.py","flash","--confirm",digest]):
                    fw.main()
                invoke.assert_called_once()
                command, working = invoke.call_args.args
                assert "--download_only" in command and working == output
                assert str(output/files[1]) in (output/"general.xcl").read_text()
                print("PASS simulated C-SPY handoff; no hardware touched")


if __name__ == "__main__":
    tests()

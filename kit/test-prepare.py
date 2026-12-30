"""Test standalone preparation with synthetic NCCH headers and one ARM return."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def fixture(path, title, decrypted):
    rom = bytearray(0x804)
    rom[0x100:0x104] = b"NCCH"
    struct.pack_into("<Q", rom, 0x118, title)
    rom[0x18B] = 1
    rom[0x18F] = 4 if decrypted else 0
    struct.pack_into("<I", rom, 0x1A0, 3)
    struct.pack_into("<III", rom, 0x210, 0x100000, 1, 4)
    rom[0x600:0x608] = b".code\0\0\0"
    struct.pack_into("<I", rom, 0x60C, 4)
    struct.pack_into("<I", rom, 0x800, 0xE12FFF1E)
    path.write_bytes(rom)
    return rom


program = Path(sys.argv[1]).resolve(strict=True)
manifest = json.loads((Path(__file__).resolve().parents[1] / 'recomplauncher.json').read_bytes())
assert json.loads((program.parent / 'recomplauncher.json').read_bytes()) == manifest
assert program.name in manifest['prepare']['program']
assert program.name in manifest['start']['program']
help_output = subprocess.run([program, "--help"], capture_output=True, text=True, check=True, timeout=15)
assert "zakuro-standalone --prepare" in help_output.stdout
with tempfile.TemporaryDirectory(prefix="standalone fixtures ") as temporary:
    root = Path(temporary)
    data = root / "standalone data"
    env = dict(os.environ, RECOMPLAUNCHER="1", RECOMPLAUNCHER_DATA=str(data))
    missing = subprocess.run([program], cwd=root, env=env, capture_output=True, text=True, timeout=15)
    assert missing.returncode == 2 and "No game in" in missing.stderr, missing
    suffix = "dll" if os.name == "nt" else "so"

    def prepare(*args, ok=True):
        result = subprocess.run([program, "--prepare", *args],
                                cwd=root, env=env, capture_output=True, text=True, timeout=900 if ok else 30)
        print(result.stdout, end="")
        print(result.stderr, end="")
        assert (result.returncode == 0) == ok, result
        if not ok:
            assert "wrong-input game" in result.stderr, result
        return result

    wrong = root / "wrong title.cxi"
    encrypted = root / "encrypted.cxi"
    fixture_a = root / "Fixture A.cxi"
    fixture_b = root / "Fixture B.cxi"
    labelled = root / "already decrypted.cxi"
    fixture(wrong, 0x0004000000FFF300, True)
    fixture(encrypted, 0x00040000000D9000, False)
    fixture(fixture_a, 0x00040000000D9000, True)
    fixture(fixture_b, 0x00040000000D9000, True)
    clear = fixture(labelled, 0x00040000000D9000, False)
    clear[0x7E0:0x800] = hashlib.sha256(clear[0x800:0x804]).digest()
    labelled.write_bytes(clear)
    prepare(f"--game={wrong}", ok=False)
    prepare("--game", encrypted, ok=False)
    assert not (data / "prepared-version").exists()
    first = prepare(f"--game={fixture_b}")
    assert (data / f"recompiled/00040000000D9000.{suffix}").is_file()

    # A clean machine downloads and unpacks Zig for each build. Verify that path once.
    # The normal compiler run below covers the full rebuild and recovery matrix.
    if "Downloading the C compiler" in first.stdout:
        assert "Ready to play" in first.stdout
        kept = data / "game/game.3ds"
        assert kept.read_bytes() == fixture_b.read_bytes()
        fixture_b.unlink()
        assert "Already built" in prepare().stdout
        print("Downloaded compiler and verified retained-copy reuse.")
        sys.exit(0)

    prepare("--game", labelled)
    kept = data / "game/game.3ds"
    assert kept.read_bytes()[0x18F] == 4 and labelled.read_bytes() == clear
    stale = data / "cache/prepare/interrupted"
    stale.parent.mkdir(parents=True)
    stale.write_text("abandoned work")
    prepare("--game", fixture_a)
    assert not stale.exists() and kept.read_bytes() == fixture_a.read_bytes()
    library = data / f"recompiled/00040000000D9000.{suffix}"
    assert library.is_file()
    cheat = data / "cheats/00040000000D9000.txt"
    assert not cheat.exists()
    cheat.parent.mkdir(exist_ok=True)
    cheat.write_text("custom cheat")
    fixture_a.unlink()
    assert "Already built" in prepare().stdout
    (data / "prepared-version").write_text("obsolete")
    assert "Ready to play" in prepare().stdout
    assert library.is_file() and cheat.read_text() == "custom cheat"
print("Standalone preparation passed for Dream Team EUR fixtures.")

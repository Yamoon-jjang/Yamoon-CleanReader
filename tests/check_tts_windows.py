"""실제 Windows에서: 한글 폴더에 음성 파일을 앱의 내려받기 코드로 설치하고, 음성 프로세스로 문장을 합성해 봄."""
from pathlib import Path
import os
import shutil
import struct
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
src = root / "src"
gxx = shutil.which("g++") or r"C:\mingw64\bin\g++.exe"
windres = shutil.which("windres") or r"C:\mingw64\bin\windres.exe"
td = Path(tempfile.mkdtemp()) / "한글 폴더"
td.mkdir()
exe = td / "YamoonCleanReader.exe"
subprocess.run([windres, "app.rc", "-O", "coff", "-o", "app_test.res"], cwd=src, check=True)
subprocess.run([gxx, "-O1", "-std=c++17", "-municode", "-mwindows", "-static", "-s", "-DTTS_TEST", "-Wl,--stack,8388608", "main.cpp", "engine.cpp", "epub.cpp", "app_test.res",
                "-o", str(root / "tts_test.exe"), "-lcomctl32", "-lcomdlg32", "-lshell32", "-lgdi32", "-lgdiplus", "-lole32", "-ldwmapi", "-lshlwapi"], cwd=src, check=True)
shutil.copy(root / "tts_test.exe", exe)
t = time.time()
rc = subprocess.run([str(exe), "--tts-setup"], timeout=900).returncode
print("setup rc", rc, "sec", round(time.time() - t), flush=True)
pack = next((td / "tts").glob("supertonic*"), None)
assert rc == 0 and pack and not (td / "tts" / "_tmp").exists() and not (td / "tts" / "_new").exists()
p = subprocess.Popen([str(exe), "--tts-worker"], cwd=pack, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
def ans():
    h = p.stdout.read(16)
    assert len(h) == 16, ("worker ended", p.poll())
    magic, i, rate, n = struct.unpack("<IIii", h)
    assert magic == 0x31535459
    return i, rate, n, p.stdout.read(n * 2) if n > 0 else b""
t = time.time()
i, rate, n, _ = ans()
print("ready", i, rate, n, "sec", round(time.time() - t, 1), flush=True)
assert i == 0 and n == 0 and rate == 44100
for k, (sid, speed, text) in enumerate([(0, 1.0, "그는 낡은 문을 열고 천천히 안으로 걸어 들어갔다."), (8, 1.0, "그는 낡은 문을 열고 천천히 안으로 걸어 들어갔다."), (0, 2.0, "그는 낡은 문을 열고 천천히 안으로 걸어 들어갔다.")], 1):
    b = text.encode()
    t = time.time()
    p.stdin.write(struct.pack("<IIfiI4s", 0x31535459, k, speed, sid, len(b), b"ko\0\0") + b); p.stdin.flush()
    i, rate, n, pcm = ans()
    peak = max(abs(v) for v in struct.unpack(f"<{n}h", pcm))
    print("voice", sid, "speed", speed, "audio", round(n / rate, 2), "s  made in", round(time.time() - t, 2), "s  peak", peak, flush=True)
    assert i == k and 1.0 < n / rate < 12 and peak > 2000
p.stdin.close()
assert p.wait(20) == 0  # 부모가 끝나면 함께 끝남
# 음성 파일로 저장: 회차마다 나누기와 파일 하나. mp3 틀(프레임)을 끝까지 따라가며 길이를 잼
for jobs in ("1", ""):  # 한 문장씩, 그리고 이 PC에 맞춰 동시에
    t = time.time()
    rc = subprocess.run([str(exe), "--tts-savetest"], timeout=600, env={**os.environ, **({"YCR_JOBS": jobs} if jobs else {})}).returncode
    print("save jobs", jobs or "auto", "rc", rc, "sec", round(time.time() - t, 1), flush=True)
    assert rc == 0, "mp3 encoder unavailable" if rc == 50 else rc
print("save rc", rc, [(ascii(f.name), f.stat().st_size) for f in td.iterdir() if f.is_file()], flush=True)
assert rc == 0, "mp3 encoder unavailable" if rc == 50 else rc
def mp3_seconds(d):
    i = 0
    if d[:3] == b"ID3":
        i = 10 + (d[6] << 21 | d[7] << 14 | d[8] << 7 | d[9])
    n = 0
    while i + 4 <= len(d):
        assert d[i] == 0xFF and d[i + 1] & 0xFE == 0xFA, ("not MPEG-1 layer 3", i, d[i:i + 4])
        kbps = (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320)[d[i + 2] >> 4]
        assert (d[i + 2] >> 2) & 3 == 0 and d[i + 3] >> 6 == 3, "44.1kHz mono"
        i += 144000 * kbps // 44100 + (d[i + 2] >> 1 & 1)
        n += 1
    return n * 1152 / 44100
sec = [mp3_seconds((td / n).read_bytes()) for n in ("회차_1.mp3", "회차_2.mp3", "전체.mp3")]
print("mp3 seconds", [round(x, 2) for x in sec], flush=True)
assert all(20 < x < 90 for x in sec[:2]) and abs(sec[0] + sec[1] - sec[2]) < 20 and not list(td.glob("*저장중*"))
print("Windows reading aloud: setup, Korean folder, two voices, speed, exit: PASS")

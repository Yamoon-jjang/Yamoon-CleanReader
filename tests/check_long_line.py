#!/usr/bin/env python3
"""줄바꿈 없는 큰 글의 정리 시간이 글 길이에 비례하는지 (v2.9.3).

따옴표를 만날 때마다 줄 전체를 다시 훑으면 한 줄로 이어진 글에서 시간이 길이의 제곱으로 늘어남.
빌드 서버 속도와 상관없게, 길이가 6배일 때 걸린 시간의 비로 확인함 (비례면 약 6배, 제곱이면 약 36배).
"""
import pathlib, subprocess, sys, tempfile, time
root = pathlib.Path(__file__).resolve().parents[1]
exe = str(pathlib.Path(tempfile.mkdtemp()) / "tidy")
subprocess.run(["g++", "-O2", "-std=c++17", "-w", str(root / "tests/tidy_cli.cpp"), str(root / "src/engine.cpp"), "-o", exe], check=True)
SHAPES = {
    "여닫는 대사": '그는 문을 열었다. "누구세요?" 그녀가 물었다. ',
    "닫지 않은 따옴표": '"그는 문을 열었다. ',
    "둥근 따옴표에 붙은 서술": "“가면 안 된다고……”그가 말했다. ",
    "낫표에 붙은 서술": "「가면 안 된다고……」그가 말했다. ",
}
bad = 0
for name, s in SHAPES.items():
    t = []
    for n in (100000, 600000):
        data = (s * (n // len(s))).encode()
        best = 1e9
        for _ in range(2):
            a = time.perf_counter(); subprocess.run([exe], input=data, stdout=subprocess.DEVNULL, check=True); best = min(best, time.perf_counter() - a)
        t.append(best)
    ok = t[1] < t[0] * 16 or t[1] < 0.5
    bad += not ok
    print(f"{'OK  ' if ok else 'SLOW'} {name}: 10만 자 {t[0]:.2f}초, 60만 자 {t[1]:.2f}초")
print("한 줄로 이어진 큰 글 속도 시험:", "통과" if not bad else "실패")
sys.exit(bool(bad))

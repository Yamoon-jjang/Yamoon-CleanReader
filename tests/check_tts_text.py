#!/usr/bin/env python3
"""소리 내어 읽기: 읽을 말로 바꾸는 규칙(src/tts_text.h)과 내려받은 파일 풀기(src/tts_pack.h) 시험."""
from pathlib import Path
import hashlib
import io
import os
import subprocess
import tarfile
import tempfile

root = Path(__file__).resolve().parents[1]
CASES = [  # (원문 한 줄, 읽을 말들)
    ("그게…… 사실은…….", ["그게, 사실은."]), ("\"설마――\"", ["설마."]), ("……", []), ("* * *", []), ("★★★", []), ("\"ㅠㅠ\"", []),
    ("흑탑(黑塔)의 주인", ["흑탑의 주인."]), ("그는 부상(경미함)을 입었다.", ["그는 부상 경미함을 입었다."]),
    ("오후 12:30에 만나자.", ["오후 열두 시 삼십 분에 만나자."]), ("20살의 1번째 생일", ["스무 살의 첫 번째 생일."]),
    ("3~4명이 10~20분 기다렸다.", ["서너 명이 십에서 이십분 기다렸다."]), ("금화 1,200개", ["금화 천이백개."]),
    ("2024년 6월 10일", ["이천이십사년 유월 십일."]), ("키 180cm, 몸무게 75.5kg", ["키 백팔십 센티미터, 몸무게 칠십오 점 오 킬로그램."]),
    ("[레벨: LV.75, HP 1,200/3,000]", ["레벨 칠십오, 에이치피 삼천 중 천이백."]), ("공격력 +15%", ["공격력 플러스 십오 퍼센트."]),
    ("ㅋㅋㅋㅋ 미친", ["크크 미친."]), ("ㅇㅇ 알았어", ["응 알았어."]), ("꺄아아아아아악!!!", ["꺄아악!"]), ("하하하하하하!", ["하하하!"]),
    ("그는 \"좋아.\"라고 말했다.", ["그는 좋아라고 말했다."]), ("\"뭐?!\"", ["뭐?"]), ("제12화 검은 탑", ["제십이화 검은 탑."]), ("1개월, 1시즌", ["일개월, 일시즌."]),
    ("태그 : 무협, 회귀", []), ("태그 · #무협 #회귀", []), ("#무협 #회귀 #성장", []), ("태그가 붙은 옷이었다.", ["태그가 붙은 옷이었다."]), ("[작품 소개]", []), ("파일 이름 · 소설.txt", []), ("https://example.com/a?b=1", []), ("他走了。", []),
    ("그는 문을 열었다. 먼지가 날렸다.", ["그는 문을 열었다.", "먼지가 날렸다."]), ("그\u200b는 문\u200c을 열\u2060었다.", ["그는 문을 열었다."]),
    ("彼は静かに言った。", ["彼は静かに言った。"]), ("He didn't know.", ["He didn't know."]), ("Mr. Kim이 왔다.", ["Mr. Kim이 왔다."]), ("", []),
]
with tempfile.TemporaryDirectory() as td:
    td = Path(td)
    for n in ("tts_text_cli", "tts_pack_cli"):
        subprocess.run(["g++", "-O1", "-std=c++17", "-Wno-deprecated-declarations", str(root / f"tests/{n}.cpp"), "-o", str(td / n)], check=True)

    def say(text, *args):
        out = subprocess.run([str(td / "tts_text_cli"), *args], input=text.encode(), capture_output=True, check=True).stdout.decode()
        return [ln.split("|") for ln in out.splitlines()]
    for src, want in CASES:
        got = [r[2] for r in say(src)]
        assert got == want, (src, got, want)
    assert [r[2] for r in say("黑塔의 HP", "黑塔=흑탑|HP=체력")] == ["흑탑의 체력."]
    r = say("그는 걸었다.\n\n……\n그는 멈췄다.\n* * *\n다음 날이었다.")
    assert [int(x[0]) for x in r] == [1000, 1500, 400]
    long = "그는 " + "아주 먼 길을 걸어 마침내 도착한 그 마을에서 " * 30 + "쉬었다."
    parts = say(long)
    assert len(parts) > 3 and all(len(p[3]) < 260 for p in parts) and "".join(p[3].replace(" ", "") for p in parts) == long.replace(" ", "")
    rnd = os.urandom(300000) + b"a" * 700000 + bytes(range(256)) * 4000   # 압축 풀기: 여러 블록·긴 되풀이·빈 파일
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w:bz2") as t:
        for name, data in (("d/a.bin", rnd), ("d/empty", b""), ("d/b.txt", b"hello")):
            i = tarfile.TarInfo(name); i.size = len(data); t.addfile(i, io.BytesIO(data))
    f = td / "x.tar.bz2"; f.write_bytes(buf.getvalue())
    out = subprocess.run([str(td / "tts_pack_cli"), str(f)], capture_output=True, check=True, text=True).stdout.split("\n")
    assert out[:3] == [f"{n} {len(d)} {hashlib.sha256(d).hexdigest()}" for n, d in (("a.bin", rnd), ("empty", b""), ("b.txt", b"hello"))]
    bad = bytearray(buf.getvalue()); bad[len(bad) // 2] ^= 1
    for x in (bytes(bad), buf.getvalue()[:-2000]):
        f.write_bytes(x)
        assert subprocess.run([str(td / "tts_pack_cli"), str(f)], capture_output=True).returncode != 0
print(f"소리 내어 읽기 규칙 {len(CASES)}개 · 쉬는 길이 · 긴 문장 · 압축 풀기 시험: 통과")

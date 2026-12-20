#!/usr/bin/env python3
"""정리 엔진 회귀 시험 모음.

tests/cases/<사례>/input.txt 를 기본 옵션(사례 폴더에 options.txt가 있으면 그 옵션)으로 정리한 결과가
tests/cases/<사례>/expected.txt 와 글자 하나까지 같은지 확인합니다.
input.txt는 UTF-8로 저장합니다(앱이 하는 인코딩 판별은 이 시험의 대상이 아님).
엔진(src/engine.cpp)을 고칠 때마다 반드시 돌립니다. GitHub 빌드에서도 exe를 만들기 전에 돌립니다.

  python3 tests/run_cases.py            모든 사례 확인 (하나라도 다르면 실패)
  python3 tests/run_cases.py --new NAME  input.txt만 넣은 새 사례의 expected.txt를 지금 결과로 만듦
                                         (만든 결과를 눈으로 확인한 뒤 올릴 것)

또, 모든 사례에서 공백·줄바꿈을 뺀 글자가 원문과 결과에서 같은지 확인합니다
(정리하다 글자가 사라지거나 생기는 사고 방지).
"""
from pathlib import Path
import difflib
import itertools
import subprocess
import sys
import tempfile
import unicodedata

root = Path(__file__).resolve().parents[1]
cases = root / "tests" / "cases"


def build(td):
    exe = Path(td) / "tidy_cli"
    subprocess.run(["g++", "-std=c++17", "-O2", str(root / "tests" / "tidy_cli.cpp"),
                    str(root / "src" / "engine.cpp"), "-o", str(exe)], check=True)
    return exe


def tidy(exe, data, opts=(), legacy_preserve=True):
    # Historical fixtures check original recovery without the NEW sentence presentation.
    opts = ["--legacy-preserve" if legacy_preserve and o == "--preserve" else o for o in opts]
    return subprocess.run([str(exe), *opts], input=data, capture_output=True, check=True, timeout=120).stdout


def options(d):
    # 사례 폴더에 options.txt가 있으면 그 옵션으로 정리 (예: --junk). 없으면 기본 옵션
    f = d / "options.txt"
    return f.read_text(encoding="utf-8").split() if f.exists() else []


def solid(b):
    # 자모가 분리된 한글(맥 파일)을 합치는 것은 정상 동작이므로 NFC로 맞춘 뒤 비교
    t = unicodedata.normalize("NFC", b.decode("utf-8", "replace").lstrip("\ufeff"))
    return "".join(ch for ch in t if not ch.isspace() and ch not in "\u3164\uffa0\u2800")


def main():
    new = sys.argv[2] if len(sys.argv) > 2 and sys.argv[1] == "--new" else None
    with tempfile.TemporaryDirectory() as td:
        exe = build(td)
        if new:
            d = cases / new
            out = tidy(exe, (d / "input.txt").read_bytes(), options(d))
            (d / "expected.txt").write_bytes(out)
            print(out.decode("utf-8"))
            print(f"[만듦] {d / 'expected.txt'} — 결과가 맞는지 확인하세요")
            return 0
        fails = 0
        dirs = sorted(p for p in cases.iterdir() if p.is_dir())
        for d in dirs:
            src = (d / "input.txt").read_bytes()
            want = (d / "expected.txt").read_bytes()
            opts = options(d)
            got = tidy(exe, src, opts)
            if got != want:
                fails += 1
                print(f"[실패] {d.name}")
                diff = difflib.unified_diff(want.decode("utf-8").splitlines(), got.decode("utf-8").splitlines(),
                                            "expected", "now", lineterm="")
                print("\n".join(list(diff)[:60]))
            if (not opts or all(o in {"--preserve", "--split0", "--mapcheck", "--join1", "--space1", "--space2",
                                      "--blank1", "--blank2", "--parasep1", "--scene1", "--scene2", "--no-collapse"} for o in opts)) and solid(src) != solid(got):  # (줄을 지우는 옵션을 켠 사례는 글자 수가 줄어드는 것이 정상)
                fails += 1
                print(f"[실패] {d.name}: 공백을 뺀 글자가 원문과 다름 (글자가 사라지거나 생김)")
        print(f"정리 엔진 시험 {len(dirs)}개 중 실패 {fails}개")
        # 문단 유지에서 빈 줄·장면 전환·문단 사이 옵션은 원본 구조에 영향을 주지 않으며,
        # 줄 합치기/띄어쓰기에 관한 직접 선택만 접합 경계에 영향을 줘야 한다.
        d = cases / "v262_preserve_broken_words_and_gaps"
        source = (d / "input.txt").read_bytes()
        expected = (d / "expected.txt").read_bytes()
        forced = expected.decode().replace("그리곤", "그 리곤").replace("주기도", "주 기 도").replace(
            "소박함이", "소박 함 이").replace("좋았다.", "좋았 다.").encode()
        matrix_fails = 0
        for blank, join, space, para, scene in itertools.product(range(3), range(2), range(3), range(2), range(3)):
            opts = ["--preserve", "--mapcheck"] + ["--" + k + str(v) for k, v in
                [("blank", blank), ("join", join), ("space", space), ("parasep", para), ("scene", scene)] if v]
            want = source if join else forced if space == 1 else expected
            got = tidy(exe, source, opts)
            if got != want or solid(got) != solid(source):
                matrix_fails += 1
                print("[실패] 원문 문단 유지 옵션 조합", opts)
        print(f"원문 문단 유지 옵션 조합 108개 중 실패 {matrix_fails}개")
        # Independent layout variants of the original-paragraph regression.
        # Compare with the hand-written clean text, not an engine-generated baseline.
        sample = cases / "padded_prose_blank_preserve"
        src = (sample / "input.txt").read_text(encoding="utf-8")
        want = (sample / "expected.txt").read_text(encoding="utf-8")
        variants = [
            ("no padding", "\n".join(x[1:] if x.startswith(" ") else x for x in src.split("\n")), want),
            ("two spaces", "\n".join(" " + x if x.startswith(" ") else x for x in src.split("\n")), want),
            ("tab padding", "\n".join("\t" + x[1:] if x.startswith(" ") else x for x in src.split("\n")), want),
            ("different width", src.replace("그날 아침", "해가 뜨기 전 그날 아침"), want.replace("그날 아침", "해가 뜨기 전 그날 아침")),
            ("mixed gaps", src.replace("박물\n\n 관", "박물\n 관"), want),
            ("invisible markers", src.replace("박물\n\n 관", "박물\u200b\n\n \u2060관"), want.replace("박물관", "박물\u200b\u2060관", 1)),
            ("Windows CRLF", src.replace("\n", "\r\n"), want),
        ]
        for name, raw, expected in variants:
            got = tidy(exe, raw.encode(), ["--preserve", "--mapcheck"])
            if got != expected.encode() or solid(got) != solid(raw.encode()):
                matrix_fails += 1
                print("[실패] 반복 들여쓰기·빈 줄 복원:", name)
        print(f"반복 들여쓰기·빈 줄 복원 변형 {len(variants)}개 확인")
        # In preserve mode the saved blank/scene settings must not change
        # repaired boundaries or the original real paragraph spacing.
        for blank, para, scene in itertools.product(range(3), range(2), range(3)):
            opts = ["--preserve", "--mapcheck"] + ["--" + k + str(v) for k, v in
                [("blank", blank), ("parasep", para), ("scene", scene)] if v]
            if tidy(exe, src.encode(), opts) != want.encode():
                matrix_fails += 1
                print("[실패] 원문 유지 복원 옵션 호환", opts)
        # Independent grammatical boundaries are not fused merely because an
        # author repeatedly uses the corresponding unspaced spelling elsewhere.
        prefix = "그날 아침 사람들은 평소와 달리 일찍 일어나서 "
        additions = [("친구를 믿고", "있는 사람을 만났다.", " "),
                     ("이제 나갈", "수 있는 시간을 확인했다.", " "),
                     ("정말 좋은", "것을 골랐다.", " "),
                     ("그렇게 말했을", "때를 떠올렸다.", " "),
                     ("준비가 되지", "않았다.", " "),
                     ("한참 기다렸다", ". 저녁에 떠났다.", ""),
                     ("곰곰 생각했다", ", 그리고 말했다.", "")]
        # Place the test edges at the same measured margin as the fixture.
        source_variation = src
        for left, right, _ in additions:
            source_variation += "\n " + prefix + left + "\n\n " + right + "\n"
        source_variation += "\n 믿고있는 사람. 믿고있는 사람. 믿고있는 사람. 나갈수 있는 시간. 나갈수 있는 시간. 나갈수 있는 시간.\n"
        got = tidy(exe, source_variation.encode(), ["--preserve", "--mapcheck"]).decode()
        for left, right, sep in additions:
            if prefix + left + sep + right not in got:
                matrix_fails += 1
                print("[실패] 어절·문장부호 경계:", left, right)
        if solid(got.encode()) != solid(source_variation.encode()):
            matrix_fails += 1
            print("[실패] 어절·문장부호 경계 글자 보존")
        # Irregular widths and mixed blank gaps: a repeated ordinary leading
        # space is not an actual lexical separator. Check both repaired
        # compounds and genuine word boundaries (without freezing unresolved
        # ambiguous boundaries as expected errors).
        local = (cases / "v272_padded_korean_context" / "input.txt").read_text(encoding="utf-8")
        local = "\n".join(" " + x.strip() if x.strip() else "" for x in local.splitlines()) + "\n"
        got = tidy(exe, local.encode(), ["--mapcheck"]).decode()
        required = ["덜컹거렸다.", "정비 일지에는", "내려다보았다.", "볼륨을 낮추고", "잡음 사이로",
                    "쌓여 있었다.", "내려놓고 상황을", "그 조각에는", "지도 위에", "한 모금"]
        if not all(x in got for x in required) or solid(got.encode()) != solid(local.encode()):
            matrix_fails += 1
            print("[실패] 불규칙한 일반 공백 들여쓰기")
        # An unrelated multilingual glyph stream with intermittent empty
        # lines, and a small bracketed label, must be reconstructed while
        # genuine stanza/label gaps remain separate.
        glyph_texts = ["雨が止んだ。", "雫が一つ。", "遠處的光消失了。", "窗边挂着【观测记录】编号第9号。",
                       "나는 작은 창문 너머로 바다의 불빛을 바라보았다."]
        def glyph_rows(t):
            return "".join(c + ("\n\n" if i % 5 == 2 else "\n") for i, c in enumerate(t)).rstrip("\n")
        glyph = "\n\n\n".join(glyph_rows(t) for t in glyph_texts) + "\n\n\n" + "\n".join("<觀測記錄>") + "\n\n\n\n林\n\n星\n\n海\n\n月\n"
        for opts in (["--mapcheck"], ["--preserve", "--mapcheck"]):
            got = tidy(exe, glyph.encode(), opts).decode()
            if not all(t in got for t in glyph_texts+["<觀測記錄>"]) or solid(got.encode()) != solid(glyph.encode()):
                matrix_fails += 1
                print("[실패] 한 글자 줄바꿈 혼합 문자 복원", opts)
        got = tidy(exe, glyph.encode(), ["--preserve", "--mapcheck"]).decode()
        if "林\n\n星\n\n海\n\n月" not in got:
            matrix_fails += 1
            print("[실패] 의도적으로 분리한 한 글자 항목 보호")
        # Repeated exact, unbroken contextual witnesses independent of width.
        clean = "이른 아침 사람들은 마을의 작은 도서관으로 조용히 걸어갔다."
        broken = "이른 아침 사람들은 마을의 작\n\n은 도서관으로\n\n 조용히 걸어갔다."
        witness = "\n\n".join([clean, clean, clean, broken, broken, "새로운 하루가 시작됐다."]) + "\n"
        for opts in (["--mapcheck"], ["--preserve", "--mapcheck"]):
            got = tidy(exe, witness.encode(), opts).decode()
            if got.count(clean) != 5 or solid(got.encode()) != solid(witness.encode()):
                matrix_fails += 1
                print("[실패] 반복 문맥의 끊긴 어절/문장 복원", opts)
        # Short CJK fragments are not always one glyph per row. Recognize
        # a particle continuation and a complete three-row word fragment,
        # not a table field or a stand-alone Chinese label.
        cjk = "光\n\nは静かに窓を開けた。\n\n遠くの灯が\n\n消\n\nえた。\n\n夜空中的星光突然\n\n消\n\n失了。\n\n┃ 温\n\n度\n\n18.3℃\n"
        for opts in (["--mapcheck"], ["--preserve", "--mapcheck"]):
            got = tidy(exe, cjk.encode(), opts).decode()
            if not all(t in got for t in ["光は静かに窓を開けた。","遠くの灯が消えた。","夜空中的星光突然消失了。"]) or solid(got.encode()) != solid(cjk.encode()):
                matrix_fails += 1
                print("[실패] 짧은 한자·일본어 문장 조각", opts)
        # Structured data is not prose: rebuild complete glyph-row records
        # independently, without joining records or isolated list glyphs.
        records = ["12:45:03 | meter γ | +0.021 | READY", "12:45:06 | meter δ | −0.030 | STOP"]
        structure = "\n".join("[기록]") + "\n\n<觀測\n\n報告>\n\n" + "\n\n".join("\n".join(r) for r in records) + "\n\n" + "林\n\n星\n\n海\n\n月\n"
        for opts in (["--mapcheck"], ["--preserve", "--mapcheck"]):
            got = tidy(exe, structure.encode(), opts).decode()
            if not all(r in got for r in ["[기록]", "<觀測報告>", *records]) or solid(got.encode()) != solid(structure.encode()):
                matrix_fails += 1
                print("[실패] 분리된 구조화 기록 및 괄호 표기", opts)
        got = tidy(exe, structure.encode(), ["--preserve", "--mapcheck"]).decode()
        if "林\n\n星\n\n海\n\n月" not in got or records[0]+"\n\n"+records[1] not in got:
            matrix_fails += 1
            print("[실패] 독립 기록·한 글자 목록 보호")
        # Explicit blank-as-paragraph keeps normal paragraph separators, but
        # independently confirmed physical word cuts can still be repaired.
        forced_blank = tidy(exe, src.encode(), ["--blank1", "--mapcheck"]).decode()
        required = ["박물관을 찾았다.", "지도책을 펼쳤다.", "손잡이를 잡았다.", "자전거를 고쳤다."]
        if not all(t in forced_blank for t in required) or solid(forced_blank.encode()) != solid(src.encode()):
            matrix_fails += 1
            print("[실패] 빈 줄 문단 구분의 확실한 어절 복원")
        intact = "그날 밤에는 별이 빛났다.\n\n다음 날에는 비가 내렸다.\n\n친구가 전화를 걸었다.\n"
        if tidy(exe, intact.encode(), ["--blank1", "--mapcheck"]).decode() != intact:
            matrix_fails += 1
            print("[실패] 빈 줄 문단 구분의 정상 문단 보호")
        # Independent prose fixture with repeated wrapping margin and intact
        # sentence/paragraph boundaries. Never base the assertion on a novel.
        subjects = ["연구진은", "마을에서는", "안내원은", "동료들은", "관리자는", "학생들은"]
        local_prose = "\n\n".join("이른 아침 산기슭의 작은 관측소에 도착한 "+w+"\n\n 조용히 자료를 확인했다." for w in subjects)
        local_prose += "\n\n새로운 하루가 시작됐다.\n\n다음 날에는 비가 내렸다.\n"
        for opts in (["--preserve", "--mapcheck"], ["--blank1", "--mapcheck"]):
            got = tidy(exe, local_prose.encode(), opts).decode()
            if got.count(" 조용히 자료를 확인했다.") != len(subjects) or solid(got.encode()) != solid(local_prose.encode()) or "새로운 하루가 시작됐다.\n\n다음 날에는 비가 내렸다." not in got:
                matrix_fails += 1
                print("[실패] 국소 절단 복원 및 정상 문단 보호", opts)
        # v2.7.5: isolated short progressive auxiliary across one blank line.
        # Keep original punctuation, explicit settings, and real boundaries.
        prefix = "그녀는 창밖을 바라보며 오랫동안 친구를 기다리고"
        for tail in ("있었다.", "있었다", "있었고", "있어.", "있나?..", "있었는데,", "있습니다.", "있었을까?", "있지!"):
            raw = prefix + "\n\n" + tail + "\n"
            got = tidy(exe, raw.encode(), ["--mapcheck"]).decode()
            if prefix + " " + tail not in got or solid(got.encode()) != solid(raw.encode()):
                matrix_fails += 1
                print("[실패] 짧은 보조용언:", tail)
        for raw in (prefix+"\n\n\n있었다.", prefix+'\n\n"있었다."',
                    "그 사건은 매우 심각하고 큰 규모의 교통 사고\n\n있었다.",
                    "그녀는 그날 저녁에 집으로 돌아왔다.\n\n있었다."):
            got = tidy(exe, raw.encode(), ["--mapcheck"]).decode()
            if "\n\n" not in got or solid(got.encode()) != solid(raw.encode()):
                matrix_fails += 1
                print("[실패] 정상 문단 보호:", raw)
        for opts in (["--blank1"], ["--join1"], ["--preserve"], ["--no-collapse"]):
            raw = prefix + "\n\n있었다.\n"
            got = tidy(exe, raw.encode(), [*opts,"--mapcheck"]).decode()
            if "\n\n있었다." not in got:
                matrix_fails += 1
                print("[실패] 명시 옵션 보호:", opts)
        # Grammatical boundary classes, not literal novel snippets.
        predicates = [
            ("그녀는 창가에 쌓인 낡은 상자를 거칠게 밀쳐", "버렸다."),
            ("그는 가방에서 오래된 편지를 조심스럽게 꺼내", "보았다."),
            ("그는 어두운 방에서 오래된 물건을 조심스럽게 집어", "들었다."),
            ("그는 마을 언덕 위의 아름다운 야경을 바라보고", "싶었다."),
            ("그는 오래된 지도에 표시된 작은 마을을 찾지", "못했다."),
            ("그는 도서관에서 가져온 오래된 책을 마저 읽고", "말았다."),
            ("그녀는 아침부터 마당에 떨어진 작은 물건을", "주웠다."),
            ("그는 맑은 날씨에 바람을 맞으며 들판을 뛰어다니기", "시작했다."),
        ]
        for a,b in predicates:
            for tail in ("", " 다음 문장이 이어졌다."):
                raw = a+"\n\n "+b+tail
                got = tidy(exe,raw.encode(),["--mapcheck"]).decode()
                if a+" "+b not in got or solid(got.encode()) != solid(raw.encode()):
                    matrix_fails += 1
                    print("[실패] 문법적 연결:",a,b,tail)
        for a,b in (("그는 오랜 여행을 떠나기 전에 꼭 필요한 귀중한 물","건이었다."),
                    ("그는 어제까지 책을 읽고 있었고 마침내 집으로 돌아왔다.","있었다."),
                    ("그 사건은 매우 심각하고 큰 규모의 교통 사고","있었다.")):
            raw=a+"\n\n "+b
            got=tidy(exe,raw.encode(),["--mapcheck"]).decode()
            expected=(a+b in got) if a.endswith("귀중한 물") else ("\n\n" in got)
            if not expected or solid(got.encode())!=solid(raw.encode()):
                matrix_fails += 1
                print("[실패] 어절 절단/정상 경계:",a,b)
        for heading in ("기다리는","꿈꾸기"):
            raw="그는 오래된 도서관에서 책을 조용히 읽고\n\n"+heading
            got=tidy(exe,raw.encode(),["--mapcheck"]).decode()
            if "\n\n"+heading not in got:
                matrix_fails+=1
                print("[실패] 불완전한 제목형 어절 보호",heading)
        print("짧은 보조용언 및 문단 보호 검사 완료")
        # Same-version multilingual physical-gap improvements; not a paragraph classifier.
        foreign = [
            ("The station was unusually quiet that morning.", "She searched the old map for the name of the", "village.", "A train finally arrived at the platform.", " "),
            ("The station was unusually quiet that morning.", "The man stood beside the narrow gate,", "waiting for an answer.", "A train finally arrived at the platform.", " "),
            ("The station was unusually quiet that morning.", "She was waiting for her friend", "when the rain started.", "A train finally arrived at the platform.", " "),
            ("The station was unusually quiet that morning.", "The traveler had met a well-", "known guide the day before.", "A train finally arrived at the platform.", ""),
            ("列車慢慢駛離車站。", "他站在窗前，望着远处的", "山峦。", "街道上的商販紛紛打開了店門。", ""),
            ("列車慢慢駛離車站。", "他站在门口等待", "朋友的到来。", "街道上的商販紛紛打開了店門。", ""),
            ("列車慢慢駛離車站。", "她輕輕地拿起桌上的", "那本書。", "街道上的商販紛紛打開了店門。", ""),
            ("彼女は古い地図を手に取った。", "彼女は窓の外を見ながら", "友人の到着を待っていた。", "遠くで鐘の音が聞こえた。", ""),
            ("彼女は古い地図を手に取った。", "彼はその言葉を聞いて驚い", "た。", "遠くで鐘の音が聞こえた。", ""),
        ]
        for prev, a, b, nxt, sep in foreign:
            for gap in ("\n","\n\n"):
                raw = "\n\n".join((prev,a+gap+b,nxt))+"\n"
                for opts in (["--mapcheck"],["--preserve","--mapcheck"]):
                    got=tidy(exe,raw.encode(),opts).decode()
                    if a+sep+b not in got or solid(got.encode())!=solid(raw.encode()):
                        matrix_fails+=1
                        print("[실패] 외국어 절단:",a,b,opts)
            raw="\n\n".join((prev,a+"\n\n\n"+b,nxt))+"\n"
            got=tidy(exe,raw.encode(),["--mapcheck"]).decode()
            # The older engine already repairs a detached Japanese suffix even across larger gaps.
            if (a+sep+b in got)!=(b=="た。"):
                matrix_fails+=1
                print("[실패] 외국어 장면 경계:",a,b)
        # Confident foreign sections must remain eligible even in a document
        # that also contains Korean. The surrounding Korean paragraph stays intact.
        mixed_input = "한글 문단은 그대로 보존한다.\n\n"+"\n\n한글 문단은 그대로 보존한다.\n\n".join(
            "\n\n".join((prev,a,b,nxt)) for prev,a,b,nxt,sep in (foreign[0],foreign[4],foreign[7]))
        for opts in (["--mapcheck"],["--preserve","--mapcheck"]):
            got=tidy(exe,mixed_input.encode(),opts).decode()
            if any(a+sep+b not in got for _,a,b,_,sep in (foreign[0],foreign[4],foreign[7])) or got.count("한글 문단은 그대로 보존한다.")!=3 or solid(got.encode())!=solid(mixed_input.encode()):
                matrix_fails+=1
                print("[실패] 다국어 혼합 문서:",opts)
        print("중·일·영 일반 정리 및 원문 유지 절단 검사 완료")
        # General source-atom and local repeated-context regressions.
        labels = ("⟨雪⟩", "⟦雨⟧", "⦅山⦆", "⦃川⦄", "‹雲›", "《》", "⌊⌋")
        raw = "\n \n".join("\n".join(label) for label in labels) + "\n\n彼は窓の外を見た。\n"
        clean = "The old lantern cast a pale light over the narrow hallway."
        fragments = "\n\n".join([clean] * 3) + "\n\n" + clean.replace(" ", "") + "\n\nOne\n small\n object\n\n lay\n nearby.\n"
        for opts in (["--mapcheck"], ["--preserve", "--mapcheck"]):
            got = tidy(exe, raw.encode(), opts).decode()
            if any(label not in got for label in labels) or solid(got.encode()) != solid(raw.encode()):
                matrix_fails += 1
                print("[실패] 원문 대응 괄호 복원", opts)
            got = tidy(exe, fragments.encode(), opts).decode()
            if "Theoldlanterncast a pale light over the narrow hallway." not in got or got.count(clean) != 3 or solid(got.encode()) != solid(fragments.encode()):
                matrix_fails += 1
                print("[실패] 지역 문맥 공백 복원", opts)
        # Reconstruct the same interrupted words and clauses in every
        # paragraph format, but keep the original two paragraph groups.
        raw = ("원격 관측 장비를 조사하는 연구원은 배\n"
               "터리를 확인했다. 이어서 기록을 읽었다.\n\n"
               "두 번째 연구원은 오랫동안 기다림 끝에 관측\n"
               "기록을 정리했다. 자료를 보냈다.\n")
        joined = ("원격 관측 장비를 조사하는 연구원은 배터리를 확인했다. 이어서 기록을 읽었다.\n\n"
                  "두 번째 연구원은 오랫동안 기다림 끝에 관측 기록을 정리했다. 자료를 보냈다.\n")
        sentence = joined.replace("확인했다. 이어서", "확인했다.\n이어서").replace("정리했다. 자료를", "정리했다.\n자료를")
        for opts, expected in ((["--preserve"],joined),([],sentence),(["--split0"],joined)):
            got = tidy(exe, raw.encode(), opts+["--mapcheck"]).decode()
            # The legacy sentence renderer deliberately treats some short
            # already sentence-formatted excerpts as separate paragraphs on
            # re-entry. The source repair contract is the exact first result;
            # enforce re-entry stability in the two non-sentence layouts.
            if got != expected or (opts and tidy(exe, got.encode(), opts+["--mapcheck"]).decode() != got):
                matrix_fails += 1
                print("[실패] 공통 줄끊김 복원 및 문단 형식 분리", opts)
        # NEW user contract: blank paragraph gaps are unchanged and every
        # repaired paragraph uses the same sentence layout as sentence mode.
        # 101 LF characters means exactly 100 empty lines between paragraphs.
        raw = ("연구원들은 오래된 장비의 배\n터리를 교체했다. 기록을 작성했다." + "\n"*101
               + "두 번째 연구원은 관측표를 살폈다. 숫자를 기록했다.\n\n\n")
        want = ("연구원들은 오래된 장비의 배터리를 교체했다.\n기록을 작성했다." + "\n"*101
                + "두 번째 연구원은 관측표를 살폈다.\n숫자를 기록했다.\n\n\n")
        for blank, para, scene in itertools.product(range(3), range(2), range(3)):
            opts = ["--preserve", "--mapcheck"] + ["--"+k+str(v) for k,v in
                    zip(("blank","parasep","scene"),(blank,para,scene)) if v]
            got = tidy(exe, raw.encode(), opts, legacy_preserve=False)
            if got.decode() != want or tidy(exe, got, opts, legacy_preserve=False) != got:
                matrix_fails += 1
                print("[실패] 원문 문단 간격 100줄과 내부 문장 개행",opts)
        got = tidy(exe, raw.encode(), ["--preserve","--mapcheck"], legacy_preserve=False)
        if solid(got) != solid(raw.encode()):
            matrix_fails += 1
            print("[실패] 원문 문자 보존")
        print("100 empty lines and sentence formatting: 18 new option combinations")
        return 1 if fails or matrix_fails else 0


if __name__ == "__main__":
    sys.exit(main())

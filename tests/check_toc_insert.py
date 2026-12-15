#!/usr/bin/env python3
"""읽기 모드 [목차] → 목차 복사·목차 삽입(v2.5.6) 점검.

- src/main.cpp 의 목차 판별·글 앞 목차 찾기·목차 줄 만들기·목차 삽입 계산(BuildTocInsert)을
  떼어 g++ 로 컴파일해 실제 코드로 시험한다 (check_toc_lines.py 와 같은 방식).
- 정리 엔진(tests/tidy_cli.cpp)으로 목차를 넣은 글을 다시 정리해도 글 앞 목차로 알아보는지 확인한다.

사용: python3 tests/check_toc_insert.py
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
from check_toc_lines import extract  # noqa: E402

HEAD = "── 목차 ──"
IND = "　"


def build(d: str) -> str:
    src = open(os.path.join(ROOT, "src", "main.cpp"), encoding="utf-8").read()
    code = r'''
#include <string>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>
#include "reader_tools.h"  // rt::TocNumber (목차 번호)
#include "chapter_series.h"  // 반복 회차 (v2.6.1)
typedef std::u32string U32;
%s
static U32 Dec(const std::string& s) {
    U32 r; size_t i = 0;
    while (i < s.size()) {
        unsigned char c = s[i]; char32_t u; int n;
        if (c < 0x80) { u = c; n = 1; } else if ((c >> 5) == 6) { u = c & 31; n = 2; }
        else if ((c >> 4) == 14) { u = c & 15; n = 3; } else { u = c & 7; n = 4; }
        for (int k = 1; k < n && i + k < s.size(); ++k) u = (u << 6) | (s[i + k] & 63);
        r += u; i += n;
    }
    return r;
}
static std::string Enc(const U32& t) {
    std::string o;
    for (char32_t u : t) {
        if (u < 0x80) o += (char)u;
        else if (u < 0x800) { o += (char)(0xC0 | (u >> 6)); o += (char)(0x80 | (u & 63)); }
        else if (u < 0x10000) { o += (char)(0xE0 | (u >> 12)); o += (char)(0x80 | ((u >> 6) & 63)); o += (char)(0x80 | (u & 63)); }
        else { o += (char)(0xF0 | (u >> 18)); o += (char)(0x80 | ((u >> 12) & 63)); o += (char)(0x80 | ((u >> 6) & 63)); o += (char)(0x80 | (u & 63)); }
    }
    return o;
}
int main(int argc, char** argv) {
    // argv[1] = 입력 파일. 출력: 첫 줄 "ok found ours count oldBody newBody", 이어서 [목차 줄들] "@@", 이어서 새 글
    std::ifstream f(argv[1], std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    U32 t = Dec(ss.str());
    g_series = chapseries::detect(t);
    TocBlock blk = FindTocBlock(t);
    std::vector<U32> lines = TocEntries(t, blk);
    U32 nt; size_t ob = 0, nb = 0, cnt = 0; bool rep = false;
    bool ok = BuildTocInsert(t, nt, ob, nb, cnt, rep);
    printf("%%d %%d %%d %%zu %%zu %%zu\n", (int)ok, (int)blk.found, (int)blk.ours, lines.size(), ob, nb);
    for (auto& l : lines) printf("%%s\n", Enc(l).c_str());
    // 글 앞 목차의 회차 줄마다 클릭하면 갈 본문 위치 (-1: 못 찾음)
    int ents = 0;
    if (blk.found) {
        size_t a = 0;
        for (size_t i = 0; i <= t.size(); ++i) {
            if (i < t.size() && t[i] != '\n') continue;
            if (i > a && a >= blk.a && a < blk.b && IsChapterLine(t, a, i)) ++ents;
            a = i + 1;
        }
    }
    printf("@@T");
    for (int k = 0; k < ents; ++k) { size_t p = TocTargetOf(t, (size_t)k); printf(" %%ld", p == U32::npos ? -1L : (long)p); }
    printf("\n@@\n%%s", ok ? Enc(nt).c_str() : "");
}
''' % extract(src)
    cpp = os.path.join(d, "tocins.cpp")
    exe = os.path.join(d, "tocins")
    open(cpp, "w", encoding="utf-8").write(code)
    subprocess.run(["g++", "-std=c++17", "-O1", "-w", "-I", os.path.join(ROOT, "src"), cpp, "-o", exe], check=True)
    tidy = os.path.join(d, "tidy_cli")
    subprocess.run(["g++", "-std=c++17", "-O2", os.path.join(ROOT, "tests", "tidy_cli.cpp"),
                    os.path.join(ROOT, "src", "engine.cpp"), "-I", os.path.join(ROOT, "src"), "-o", tidy], check=True)
    return exe, tidy


class R:
    def __init__(self, out: str):
        head, rest = out.split("\n", 1)
        a = head.split()
        self.ok, self.found, self.ours = a[0] == "1", a[1] == "1", a[2] == "1"
        self.count, self.old_body, self.new_body = int(a[3]), int(a[4]), int(a[5])
        lines, rest2 = rest.split("@@T", 1)
        tline, self.new = rest2.split("\n@@\n", 1)
        self.targets = [int(x) for x in tline.split()]
        self.lines = lines.split("\n")[:-1] if lines else []


def run(exe: str, d: str, text: str) -> R:
    p = os.path.join(d, "in.txt")
    open(p, "w", encoding="utf-8", newline="\n").write(text)
    out = subprocess.run([exe, p], capture_output=True, check=True).stdout.decode("utf-8")
    return R(out)


def tidy(exe: str, text: str) -> str:
    return subprocess.run([exe], input=text.encode("utf-8"), capture_output=True, check=True).stdout.decode("utf-8")


fails = []


def check(name, cond, info=""):
    if not cond:
        fails.append(f"{name}: {info}")


ZW = "​"

PLAIN = """제1화 시작

그는 길을 떠났다. 바람이 불었다.

제2화 만남

"안녕." 그녀가 말했다.

제3화 이별

비가 내렸다.
"""

VOLUMES = """프롤로그

오래전 이야기다.

제1권 바다의 노래

제1화 항구

배가 들어왔다.

제2화 폭풍

파도가 높았다.

제2권 산의 노래

제3화 고개

길이 가팔랐다.

에필로그

모든 것이 끝났다.

외전

다른 이야기.
"""

CHINESE = """第一卷 风起

第一章 少年

他走了。

第二章 少女

她来了。

第二卷 云涌

第三章 重逢

他们见面了。
"""

ORIGINAL_TOC = """목차
제1화 시작
제2화 만남

제1화 시작

그는 길을 떠났다.

제2화 만남

그녀가 왔다.
"""

NOT_TOC = """목차

이 글에는 목차가 없다. 그냥 첫 문단이 목차라는 말로 시작한다.

제1화 시작

본문.
"""

with tempfile.TemporaryDirectory() as d:
    exe, tidy_exe = build(d)

    # 1. 회차만 있는 글: 들여쓰기 없이, 머리 줄 + 빈 줄 + 목차 줄(빈 줄 없이) + 빈 줄 두 줄 + 본문
    r = run(exe, d, "\n\n" + PLAIN)
    check("plain ok", r.ok and not r.found and r.count == 3, vars(r))
    check("plain lines", r.lines == ["제1화 시작", "제2화 만남", "제3화 이별"], r.lines)
    want = HEAD + "\n\n제1화 시작\n제2화 만남\n제3화 이별\n\n\n" + PLAIN
    check("plain layout", r.new == want, repr(r.new[:120]))
    check("plain body offsets", r.old_body == 2 and r.new_body == len(want) - len(PLAIN), (r.old_body, r.new_body))

    # 2. 다시 넣기: 목차가 두 번 생기지 않고 같은 글 (프로그램이 넣은 목차만 바꿈)
    r2 = run(exe, d, r.new)
    check("again found ours", r2.found and r2.ours and r2.count == 3, vars(r2))
    check("again same text", r2.ok and r2.new == r.new, repr(r2.new[:120]))

    # 3. 넣은 글을 정리 엔진으로 다시 정리해도 글 앞 목차로 알아보고, 목차에 회차가 두 번 나오지 않음
    t = tidy(tidy_exe, r.new)
    r3 = run(exe, d, t)
    check("retidy found ours", r3.found and r3.ours and r3.count == 3, (vars(r3), t[:120]))
    check("retidy reinsert body kept", r3.ok and r3.new.endswith(t[r3.old_body:]), "")

    # 4. 권·화 층: 권은 맨 위, 화는 한 칸 들여씀. 번호 없는 제목: 첫 권 앞은 맨 위, 외전·에필로그는 맨 위
    r = run(exe, d, VOLUMES)
    want_lines = ["프롤로그", "제1권 바다의 노래", IND + "제1화 항구", IND + "제2화 폭풍", "제2권 산의 노래", IND + "제3화 고개",
                  "에필로그", "외전"]
    check("volumes lines", r.lines == want_lines, r.lines)

    # 4-1. 권 안의 번호 없는 제목(서장)은 그 권 아래
    r = run(exe, d, "제1권 하늘\n\n서장\n\n글.\n\n제1화 시작\n\n글.\n\n제2권 땅\n\n제2화 끝\n\n글.\n")
    check("volume prologue", r.lines == ["제1권 하늘", IND + "서장", IND + "제1화 시작", "제2권 땅", IND + "제2화 끝"], r.lines)

    # 5. 중국어 卷·章
    r = run(exe, d, CHINESE)
    check("chinese lines", r.lines == ["第一卷 风起", IND + "第一章 少年", IND + "第二章 少女", "第二卷 云涌", IND + "第三章 重逢"], r.lines)

    # 6. 원래 있던 목차: 넣지 않음, 목차 목록에서는 그 줄을 빼고 본문 회차만
    r = run(exe, d, ORIGINAL_TOC)
    check("original not ours", r.found and not r.ours and not r.ok, vars(r))
    check("original entries", r.lines == ["제1화 시작", "제2화 만남"], r.lines)

    # 7. "목차"로 시작하지만 목차가 아닌 글: 글 앞 목차로 보지 않음
    r = run(exe, d, NOT_TOC)
    check("not toc", not r.found and r.ok and r.lines == ["제1화 시작"], vars(r))

    # 7-1. "목차" 바로 뒤에 빈 줄 없이 본문이 이어지면 목차 덩어리로 보지 않음 (본문의 첫 회차가 목차에서 빠지지 않게)
    r = run(exe, d, "목차\n제1화 시작\n" + "그는 길을 걸었다. " * 12 + "\n\n제2화 끝\n\n글.\n")
    check("toc head then body", not r.found and r.lines == ["제1화 시작", "제2화 끝"], vars(r))

    # 8. 회차 제목이 없는 글: 넣지 않음
    r = run(exe, d, "그냥 글입니다.\n\n둘째 문단.\n")
    check("no chapters", not r.ok and r.count == 0, vars(r))

    # 9. 제로폭 글자: 목차 줄에는 넣지 않고, 본문의 제로폭은 하나도 줄지 않음
    zw_text = "제" + ZW + "1화 시작\n\n본" + ZW + "문.\n\n제2화 끝\n\n끝" + ZW + ".\n"
    r = run(exe, d, zw_text)
    check("zw lines clean", r.lines == ["제1화 시작", "제2화 끝"], r.lines)
    check("zw body kept", r.ok and r.new.count(ZW) == zw_text.count(ZW) and r.new.endswith(zw_text), "")

    # 10. 글 앞의 제목·지은이 줄은 그대로 두고 그 위에 목차
    pre = "바다의 노래\n지은이: 아무개\n\n" + PLAIN
    r = run(exe, d, pre)
    check("title lines kept", r.ok and r.new.endswith(pre) and r.new.startswith(HEAD + "\n\n제1화"), repr(r.new[:80]))

    # 13. 글 앞 목차 클릭: 각 목차 줄이 본문의 그 회차로 (같은 제목은 순서대로, 넣은 목차·다시 정리한 글 모두)
    def starts(text, pos, want):
        return pos >= 0 and text[pos:pos + len(want)] == want
    r = run(exe, d, VOLUMES)
    r2 = run(exe, d, r.new)  # 목차를 넣은 글
    body_titles = ["프롤로그", "제1권 바다의 노래", "제1화 항구", "제2화 폭풍", "제2권 산의 노래", "제3화 고개", "에필로그", "외전"]
    check("click count", len(r2.targets) == len(body_titles), r2.targets)
    head_end = r.new.index("\n\n\n") + 3  # 넣은 목차 뒤 본문 시작
    for k, want in enumerate(body_titles):
        pos = r2.targets[k] if k < len(r2.targets) else -1
        check("click " + want, pos >= head_end and starts(r.new, pos, want), (k, pos))
    t = tidy(tidy_exe, r.new)
    r3 = run(exe, d, t)
    check("click after retidy", len(r3.targets) == 8 and all(starts(t, p, w) for p, w in zip(r3.targets, body_titles)), r3.targets)

    # 14. 권마다 같은 제목(프롤로그·제1화)이 다시 나오는 글: 목차에서 몇 번째인지 순서대로
    rep_text = "제1권\n\n프롤로그\n\n가.\n\n제1화 시작\n\n나.\n\n제2권\n\n프롤로그\n\n다.\n\n제1화 시작\n\n라.\n"
    r = run(exe, d, rep_text)
    r2 = run(exe, d, r.new)
    # 각 목차 줄 → 그 제목 줄, 그리고 그 아래 본문이 순서대로 가·나·다·라 (두 번째 프롤로그는 둘째 권의 것)
    want = [("제1권", None), ("프롤로그", "가."), ("제1화 시작", "나."), ("제2권", None), ("프롤로그", "다."), ("제1화 시작", "라.")]
    ok = len(r2.targets) == len(want)
    for p, (title, after) in zip(r2.targets, want):
        ok = ok and starts(r.new, p, title)
        if after: ok = ok and r.new[p:].split("\n\n")[1].strip() == after
    check("click repeated titles", ok, r2.targets)
    order = r2.targets
    check("click repeated order", order == sorted(order) and len(set(order)) == len(order), order)

    # 15. 원래 있던 목차의 제목이 본문과 조금 다르면 번호로 찾음, 없는 회차는 못 찾음(-1)
    orig = "목차\n1화 시작\n2화 만남\n제9화 없음\n\n제1화 시작\n\n가.\n\n제2화 만남의 날\n\n나.\n"
    r = run(exe, d, orig)
    check("click original by number", len(r.targets) == 3 and starts(orig, r.targets[0], "제1화 시작") and
          starts(orig, r.targets[1], "제2화 만남의 날") and r.targets[2] == -1, r.targets)

if fails:
    print("목차 복사·삽입 시험 실패:")
    for f in fails:
        print("  -", f)
    sys.exit(1)
print("목차 복사·삽입 시험 15묶음: 실패 0개")

"""음성 파일로 저장할 때 글을 파일 단위로 나누기 (src/tts_parts.h)"""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "src"
code = r'''
#include "tts_parts.h"
#include <cassert>
#include <cstdio>
using namespace tts_parts;
int main() {
    U t = U"머리글\n\n제1권 시작\n\n제1화  검은 탑\n\n본문 하나.\n\n제2화\n본문 둘.\n\n01\n01｜밤\n본문 셋.\n";
    std::vector<size_t> s;
    for (const char32_t* k : {U"제1권", U"제1화", U"제2화", U"01\n", U"01｜"}) s.push_back(t.find(k));
    auto p = Chapters(t, s);
    assert(p.size() == 4 && p[0].no == 0 && p[0].a == 0 && p[1].no == 1 && p[3].no == 3);
    assert(p[1].title == U"제1권 시작 제1화 검은 탑" && p[2].title == U"제2화" && p[3].title == U"01｜밤");  // 잇달아 나온 제목은 한 회차
    for (size_t k = 1; k < p.size(); ++k) assert(p[k].a == p[k - 1].b);  // 빠지거나 겹치는 글이 없음
    assert(p.back().b == t.size() && Chapters(t, {}).empty());
    auto c = Clip(p, p[2].a + 3, t.size());
    assert(c.size() == 2 && c[0].no == 2 && c[0].a == p[2].a + 3);  // 가운데부터 저장해도 번호가 같음
    U big; for (int i = 0; i < 1000; ++i) big += U"그는 문을 열었다.\n";
    auto q = ByLength(big, 0, big.size(), 2000);
    assert(q.size() == 4 && q[0].a == 0 && q.back().b == big.size());
    for (size_t k = 1; k < q.size(); ++k) assert(q[k].a == q[k - 1].b && big[q[k].a - 1] == '\n' && q[k].no == (int)k + 1);
    assert(ByLength(U"한 줄뿐인 글", 0, 7, 2).size() == 1);
    assert(FileTitle(U"제1화: \"왜?\" / 끝...", 40) == U"제1화 왜 끝" && FileTitle(U"가나다라", 2) == U"가나");
    puts("tts parts: PASS");
}
'''
with tempfile.TemporaryDirectory() as d:
    f = Path(d) / "t.cpp"
    f.write_text(code, encoding="utf-8")
    subprocess.run(["g++", "-O1", "-std=c++17", "-Wall", "-D_GLIBCXX_ASSERTIONS", f"-I{src}", str(f), "-o", f"{d}/t"], check=True)
    subprocess.run([f"{d}/t"], check=True)

#!/usr/bin/env python3
"""읽기 모드에서 고친 내용을 원본에도 반영하는 계산(src/reader_tools.h 의 rt::ApplyEdit) 시험 (v2.5.7).

실제 정리 엔진(src/engine.cpp)으로 시험 사례·예제 글을 정리한 뒤, 결과 글을 무작위로 고치고
(문장 지우기 · 표식 글 넣기 · 바꾸기 · 글 앞 목차 넣기) 원본에 반영해서 다음을 확인한다.
  1. 위치 표: 고친 결과의 모든 글자가 새 원본의 맞는 글자를 가리킴 (그대로인 글자는 원래 원본 글자, 넣은 글자는 넣은 글자)
  2. 새 원본: 넣은 글은 그대로 들어가고, 지운 문장은 빠짐
  3. 다시 정리: 새 원본을 같은 옵션으로 다시 정리해도 넣은 글이 남고 지운 문장은 없음
     (공백·줄바꿈을 뺀 글이 고친 결과와 같은지도 셈)

사용: python3 tests/check_edit_source.py
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include "%(engine_h)s"
#include "%(rt)s"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
using namespace std;
static u32string Dec(const string& s) {
    u32string r; size_t i = 0;
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) i = 3;
    while (i < s.size()) {
        unsigned char c = s[i]; int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        char32_t u = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
        for (int k = 1; k < n && i + k < s.size(); ++k) u = (u << 6) | (s[i + k] & 0x3F);
        r += u; i += n;
    }
    for (size_t k = 0; k < r.size(); ++k) if (r[k] == U'\r') { if (k + 1 < r.size() && r[k + 1] == U'\n') r.erase(k, 1); else r[k] = U'\n'; }
    return r;
}
static unsigned long long seed = 777;
static unsigned R(unsigned n) { seed = seed * 6364136223846793005ULL + 1442695040888963407ULL; return (unsigned)((seed >> 33) %% n); }
static bool Sp(char32_t c) { return c == ' ' || c == '\n' || c == '\t' || c == 0x3000; }
static u32string NoSp(const u32string& t) { u32string r; for (char32_t c : t) if (!Sp(c)) r += c; return r; }
int main(int argc, char** argv) {
    int files = 0, trials = 0, mapBad = 0, insBad = 0, delBad = 0, retidyIns = 0, retidyDel = 0, same = 0;
    for (int f = 1; f < argc; ++f) {
        ifstream in(argv[f], ios::binary); stringstream ss; ss << in.rdbuf();
        u32string src = Dec(ss.str());
        if (src.size() < 20) continue;
        ++files;
        TidyOptions o;
        vector<int> am;
        u32string a = TidyProcess(src, o, nullptr, &am);
        for (int t = 0; t < 40; ++t) {
            ++trials;
            u32string b = a;
            vector<u32string> inserted, deleted;
            int edits = 1 + R(4);
            for (int e = 0; e < edits; ++e) {
                int kind = R(4);
                if (kind == 0 || kind == 2) {  // 문장(줄 일부) 지우기: 한 번만 나오는 6글자 이상만 확인 대상으로
                    if (b.size() < 10) continue;
                    size_t p = R((unsigned)b.size() - 8), n = 6 + R(30);
                    if (p + n > b.size()) n = b.size() - p;
                    u32string piece = b.substr(p, n);
                    bool onlySp = true; for (char32_t c : piece) if (!Sp(c)) onlySp = false;
                    if (onlySp) continue;
                    b.erase(p, n);
                    u32string core = NoSp(piece);
                    if (core.size() >= 6 && NoSp(a).find(core) != NoSp(a).rfind(core)) {}
                    else if (core.size() >= 6) deleted.push_back(core);
                    if (kind == 2) {  // 바꾸기: 지운 자리에 표식
                        u32string m = U"※바꿈" + u32string(1, (char32_t)(U'가' + t * 7 + e)) + U"※";
                        b.insert(p, m); inserted.push_back(m);
                    }
                } else if (kind == 1) {  // 표식 글 넣기 (문단 사이 새 줄이거나 문장 가운데)
                    size_t p = b.empty() ? 0 : R((unsigned)b.size());  // 짧은 글을 앞에서 다 지웠으면 맨 앞에
                    u32string m = U"《넣은글" + u32string(1, (char32_t)(U'가' + t * 7 + e)) + U"》";
                    if (R(2)) m = U"\n" + m + U"\n";
                    b.insert(p, m); inserted.push_back(NoSp(m));
                } else {  // 글 앞 목차
                    u32string m = U"── 목차 ──\n제1화\n제2화\n\n\n";
                    if (b.compare(0, m.size(), m) != 0) { b.insert(0, m); }
                }
            }
            {   // 뒤에 한 지우기가 앞에 넣은 표식을 지웠으면 확인 대상에서 뺌
                u32string bn = NoSp(b); vector<u32string> keep;
                for (auto& m : inserted) if (bn.find(NoSp(m)) != u32string::npos) keep.push_back(m);
                inserted.swap(keep);
            }
            u32string ns; vector<int> bm;
            rt::ApplyEdit(src, a, am, b, ns, bm);
            // 1. 위치 표
            bool ok = bm.size() == b.size();
            vector<rt::DiffSeg> segs; rt::DiffSegs(a, b, segs);
            for (auto& g : segs) {
                if (!ok) break;
                for (size_t k = 0; k < g.be - g.bs && ok; ++k) {
                    int v = bm[g.bs + k];
                    if (v < 0 || (size_t)v >= ns.size()) {
                        // 결과 끝 줄바꿈 등은 원본 끝(글 길이)을 가리킬 수 있음
                        // 결과 끝 줄바꿈 등은 원본 끝(글 길이)을 가리킬 수 있고, 정리하며 넣은 공백·줄바꿈은 그 원본 글자를 지웠으면 끝 자리를 가리킴
                        if (!(g.eq && v == (int)ns.size() && (am[g.as + k] == (int)src.size() || Sp(a[g.as + k])))) ok = false;
                        continue;
                    }
                    if (g.eq) {
                        int s0 = am[g.as + k];
                        if (s0 < 0 || (size_t)s0 >= src.size()) { ok = false; continue; }
                        // 정리하며 넣은 공백·줄바꿈(원본의 글자를 가리킴)은 그 글자를 지웠으면 바로 뒤 자리를 가리키면 됨
                        if (Sp(a[g.as + k]) && !Sp(src[s0])) continue;
                        if (ns[v] != src[s0]) ok = false;
                    }
                    else if (ns[v] != b[g.bs + k]) ok = false;
                }
            }
            if (!ok) ++mapBad;
            // 2. 새 원본
            u32string nsn = NoSp(ns);
            for (auto& m : inserted) if (nsn.find(NoSp(m)) == u32string::npos) { ++insBad; break; }
            for (auto& d : deleted) if (nsn.find(d) != u32string::npos && NoSp(b).find(d) == u32string::npos) { ++delBad; break; }
            // 3. 다시 정리
            u32string re = TidyProcess(ns, o, nullptr, nullptr);
            u32string ren = NoSp(re);
            bool ri = true, rd = true;
            for (auto& m : inserted) if (ren.find(NoSp(m)) == u32string::npos) ri = false;
            for (auto& d : deleted) if (ren.find(d) != u32string::npos && NoSp(b).find(d) == u32string::npos) rd = false;
            if (ri) ++retidyIns;
            if (rd) ++retidyDel;
            if (ren == NoSp(b)) ++same;
        }
    }
    printf("files %%d trials %%d mapBad %%d insBad %%d delBad %%d retidyIns %%d retidyDel %%d same %%d\n",
           files, trials, mapBad, insBad, delBad, retidyIns, retidyDel, same);
    return 0;
}
'''


def main():
    inputs = sorted(str(p) for p in (root / "tests" / "cases").glob("*/input.txt"))
    inputs += sorted(str(p) for p in (root / "dist" / "samples").glob("*.txt"))
    with tempfile.TemporaryDirectory() as td:
        cpp = Path(td) / "edit_src.cpp"
        exe = Path(td) / "edit_src"
        cpp.write_text(HARNESS % {"engine_h": (root / "src" / "engine.h").as_posix(),
                                  "rt": (root / "src" / "reader_tools.h").as_posix()}, encoding="utf-8")
        subprocess.run(["g++", "-std=c++17", "-O2", "-Wall", str(cpp), str(root / "src" / "engine.cpp"), "-o", str(exe)], check=True)
        out = subprocess.run([str(exe)] + inputs, capture_output=True, text=True, check=True).stdout.strip()
    v = dict(zip(out.split()[0::2], map(int, out.split()[1::2])))
    t = v["trials"]
    print(f"글 {v['files']}개 · 고쳐 본 횟수 {t}: 위치 표 틀림 {v['mapBad']} · 넣은 글 빠짐 {v['insBad']} · 지운 문장 남음 {v['delBad']}")
    print(f"다시 정리해도 넣은 글 남음 {v['retidyIns']}/{t} · 지운 문장 없음 {v['retidyDel']}/{t} · 고친 결과와 글자 같음(공백 빼고) {v['same']}/{t}")
    bad = v["mapBad"] or v["insBad"] or v["delBad"] or v["retidyIns"] < t or v["retidyDel"] < t
    print("고친 내용 원본 반영 시험:", "실패" if bad else "통과")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())

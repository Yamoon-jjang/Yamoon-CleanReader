// 야문 클린리더 - 음성 파일로 저장할 때 글을 파일 단위로 나누기 (플랫폼 독립, 헤더만) (v2.12.0)
#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace tts_parts {
using U = std::u32string;
struct Part { size_t a = 0, b = 0; int no = 0; U title; };  // [a, b), no: 파일 번호 (0 = 첫 회차 앞의 글), title: 회차 제목

inline bool Blank(char32_t c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0x3000 || c == 0xA0 || c == 0xFEFF || (c >= 0x200B && c <= 0x200F) || c == 0x2060; }
inline size_t LineEnd(const U& t, size_t a) { size_t e = t.find(U'\n', a); return e == U::npos ? t.size() : e; }

// 회차마다. starts: 회차 제목 줄의 시작 (차례대로, 글 앞 목차 줄은 뺀 것)
// 제목 줄이 잇달아 나오면(제1권 / 제1화, 01 / 01｜제목) 한 회차로 봄
inline std::vector<Part> Chapters(const U& t, const std::vector<size_t>& starts) {
    std::vector<Part> r;
    if (starts.empty()) return r;
    auto title = [&](size_t a) {
        U s; size_t e = LineEnd(t, a);
        for (size_t i = a; i < e; ++i) { if (!Blank(t[i])) s += t[i]; else if (!s.empty() && s.back() != ' ' && t[i] != 0xFEFF && !(t[i] >= 0x200B && t[i] <= 0x200F) && t[i] != 0x2060) s += U' '; }
        while (!s.empty() && s.back() == ' ') s.pop_back();
        return s;
    };
    auto text = [&](size_t a, size_t b) { return std::any_of(t.begin() + (long)a, t.begin() + (long)b, [](char32_t c) { return !Blank(c); }); };
    if (text(0, starts[0])) { Part p; p.b = starts[0]; r.push_back(p); }
    int no = 0;
    for (size_t k = 0; k < starts.size(); ++k) {
        if (k && !text(std::min(LineEnd(t, starts[k - 1]), starts[k]), starts[k])) {  // 앞 제목과 이 제목 사이에 본문이 없음
            U s = title(starts[k]);
            if (s.find(r.back().title) != U::npos) r.back().title = s; else r.back().title += U" " + s;
            continue;
        }
        if (!r.empty()) r.back().b = starts[k];
        Part p; p.a = starts[k]; p.no = ++no; p.title = title(p.a);
        r.push_back(p);
    }
    r.back().b = t.size();
    return r;
}
// 읽을 글자 수 (소리 길이 어림)
inline size_t Weight(const U& t, size_t a, size_t b) {
    size_t n = 0;
    for (size_t i = a; i < b; ++i) { char32_t c = t[i]; if (c >= 0x3040 || (c >= '0' && c <= '9')) n += 2; else if ((c | 32) >= 'a' && (c | 32) <= 'z') ++n; }
    return (n + 1) / 2;
}
// [a, b)를 읽을 글자 want개쯤마다 줄이 끝나는 곳에서
inline std::vector<Part> ByLength(const U& t, size_t a, size_t b, size_t want) {
    std::vector<Part> r;
    size_t n = 0, from = a, left = Weight(t, a, b);
    for (size_t i = a; i < b;) {
        size_t e = std::min(b, LineEnd(t, i) + 1), w = Weight(t, i, e);
        n += w; left -= std::min(left, w); i = e;
        if (n >= want && i < b && left > want / 4) { Part p; p.a = from; p.b = i; p.no = (int)r.size() + 1; r.push_back(p); from = i; n = 0; }
    }
    if (from < b) { Part p; p.a = from; p.b = b; p.no = (int)r.size() + 1; r.push_back(p); }
    return r;
}
// 범위 [a, b)에 걸친 것만 (번호와 제목은 그대로)
inline std::vector<Part> Clip(const std::vector<Part>& v, size_t a, size_t b) {
    std::vector<Part> r;
    for (Part p : v) { p.a = std::max(p.a, a); p.b = std::min(p.b, b); if (p.a < p.b) r.push_back(p); }
    return r;
}
// 파일 이름에 쓸 수 있는 글자만, 길면 자름
inline U FileTitle(const U& s, size_t max) {
    U r;
    for (char32_t c : s) {
        if (c < 32 || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*') c = ' ';
        if (c == ' ' && (r.empty() || r.back() == ' ')) continue;
        if (r.size() >= max) break;
        r += c;
    }
    while (!r.empty() && (r.back() == ' ' || r.back() == '.')) r.pop_back();
    return r;
}
}  // namespace tts_parts

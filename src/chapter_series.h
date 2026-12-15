// 반복되는 회차 제목 줄 알아보기 (v2.6.1) — 헤더만, 플랫폼 독립. 정리 엔진(engine.cpp)과 읽기 모드 목차(main.cpp)가 같이 씀.
//
// "【古代修真】01", "01｜雪落他肩頭", "［番外］3", "-1-", "第一卷天下大亂"처럼 단위 낱말(화·장·章 등)이 없거나
// 붙여 쓴 회차 줄은 줄 하나만 보고는 본문과 가리기 어려움. 그래서 글 전체를 한 번 훑어
//   같은 모양(같은 괄호·같은 안쪽 글·같은 구분 부호) + 번호
// 인 줄이 여러 번 나오고, 그 번호가 1, 2, 3 …처럼 차례로 늘어나며, 줄과 줄 사이가 떨어져 있을 때(목록이 아님)만
// 그 모양을 회차 제목으로 봄. 시스템 안내 줄(【當前道心碎裂度：0%】)·번호 목록·짧은 대사는 이 조건에 걸리지 않음.
// 글 전체를 한 번만 훑고(줄 수에 비례), 결과(회차로 본 모양 목록)로 줄마다 빠르게 확인함.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace chapseries {

typedef std::u32string U;

inline bool invisible(char32_t c) {
    return c == 0x200B || c == 0x200C || c == 0x200D || c == 0xFEFF || c == 0x2060 || c == 0xAD || c == 0x180E ||
           c == 0x200E || c == 0x200F || (c >= 0x202A && c <= 0x202E) || (c >= 0x2061 && c <= 0x2064) ||
           (c >= 0x2066 && c <= 0x2069) || (c >= 0xFE00 && c <= 0xFE0F);
}
inline bool space(char32_t c) { return c == ' ' || c == '\t' || c == 0x3000 || c == 0xA0 || c == '\r'; }
inline bool digit(char32_t c) { return (c >= '0' && c <= '9') || (c >= 0xFF10 && c <= 0xFF19); }
inline bool among(char32_t c, const char32_t* s) { for (; *s; ++s) if (*s == c) return true; return false; }
inline int hanDigit(char32_t c) {
    static const char32_t* d = U"零一二三四五六七八九";
    for (int k = 0; d[k]; ++k) if (d[k] == c) return k;
    if (c == 0x3007 /*〇*/) return 0;
    if (c == 0x4E24 /*两*/ || c == 0x5169 /*兩*/) return 2;
    static const char32_t* f = U"壹贰貳叁參肆伍陆陸柒捌玖";
    static const int fv[] = {1, 2, 2, 3, 3, 4, 5, 6, 6, 7, 8, 9};
    for (int k = 0; f[k]; ++k) if (f[k] == c) return fv[k];
    return -1;
}
inline long hanUnit(char32_t c) {
    return (c == 0x5341 /*十*/ || c == 0x62FE /*拾*/) ? 10 : (c == 0x767E /*百*/ || c == 0x4F70 /*佰*/) ? 100
         : (c == 0x5343 /*千*/ || c == 0x4EDF /*仟*/) ? 1000 : 0;
}
// v[i]부터 번호(아라비아·전각 숫자 6자리까지, 또는 한자 숫자 8자까지)를 읽음. 끝 위치를 j에. 없으면 -1
inline long readNum(const U& v, size_t i, size_t& j) {
    size_t n = v.size(), k = i;
    long num = 0;
    while (k < n && digit(v[k]) && k - i < 6) { num = num * 10 + (v[k] <= '9' ? v[k] - '0' : v[k] - 0xFF10); ++k; }
    if (k > i) { if (k < n && digit(v[k])) return -1; j = k; return num; }
    long total = 0, sec = 0, cur = 0;
    bool any = false;
    while (k < n && k - i < 8) {
        int d = hanDigit(v[k]);
        if (d >= 0) { cur = cur * 10 + d; any = true; ++k; continue; }   // 一二三 / 二〇 (자릿수 나열)
        long mul = hanUnit(v[k]);
        if (mul) { sec += (cur ? cur : 1) * mul; cur = 0; any = true; ++k; continue; }
        if (v[k] == 0x4E07 /*万*/ || v[k] == 0x842C /*萬*/) { total += (sec + cur) * 10000; sec = cur = 0; any = true; ++k; continue; }
        break;
    }
    if (!any) return -1;
    j = k;
    return total + sec + cur;
}
inline char32_t closeOf(char32_t c) {
    switch (c) {
        case 0x3010: return 0x3011; case 0xFF3B: return 0xFF3D; case '[': return ']'; case '(': return ')';
        case 0xFF08: return 0xFF09; case '{': return '}'; case 0xFF5B: return 0xFF5D; case 0x300A: return 0x300B;
        case 0x3008: return 0x3009; case '<': return '>'; case 0xFF1C: return 0xFF1E; case 0x300C: return 0x300D;
        case 0x300E: return 0x300F; case 0x3014: return 0x3015; case 0x3016: return 0x3017; case 0x27E6: return 0x27E7;
        case 0x3018: return 0x3019;
    }
    return 0;
}
// 같은 글자로 앞뒤를 감싸는 꾸밈: -古代- ~01~ ★01★ #01#
inline bool symWrap(char32_t c) { return among(c, U"-–—―~～=＝*＊#＃◆◇■□★☆●○◎※·•・_"); }
// 번호 뒤 구분 부호 (뒤에 제목이 옴)
inline bool sep(char32_t c) { return among(c, U"｜|:：.．、-–—―·・/／~～_"); }
// 단위 글자 (第N卷 꼴: 第 뒤에 번호와 이 글자)
inline bool unitChar(char32_t c) { return among(c, U"章話话回卷巻节節集幕部篇季"); }

// (쪽 번호처럼 숫자만 있는 줄 "12"·"- 12 -"·"[12]"는 회차로 보지 않음: 아래 lineShape 끝)
// 회차 줄 모양. key: 모양 이름(같은 key끼리 번호 차례를 봄), num: 번호, title: 번호 뒤 제목이 시작하는 곳(없으면 end)
struct Shape { U key; long num = -1; size_t title = 0, end = 0; };

// v: 한 줄 (보이지 않는 글자는 빼고 넘기는 것이 좋음. 남아 있으면 건너뜀). 회차 줄 모양이면 true
inline bool lineShape(const U& v0, Shape& s) {
    U v; std::vector<size_t> at;
    for (size_t i = 0; i < v0.size() && v.size() < 120; ++i) if (!invisible(v0[i])) { v += v0[i]; at.push_back(i); }
    size_t a = 0, b = v.size();
    while (a < b && space(v[a])) ++a;
    while (b > a && space(v[b - 1])) --b;
    if (b <= a || b - a > 50) return false;
    for (size_t k = a; k < b; ++k) if (among(v[k], U"。；;")) return false;   // 문장 (제목에는 마침표가 없음. 쉼표는 "紅燭交頸，此生折腰" 같은 제목에도 씀)
    auto rest = [&](size_t j, bool needSep) -> bool {   // 번호 뒤: 줄 끝, 또는 띄어쓰기·구분 부호 뒤 제목
        if (j >= b) { s.title = s.end = b; return true; }
        if (digit(v[j]) || v[j] == '%' || v[j] == 0xFF05) return false;
        size_t k = j;
        bool gap = false;
        if (needSep) {   // 번호에 붙은 짧은 영문 표시: 05HH · 12H · 3ex (뒤는 줄 끝·띄어쓰기·구분 부호·괄호)
            size_t q = j;
            while (q < b && ((v[q] >= 'A' && v[q] <= 'Z') || (v[q] >= 'a' && v[q] <= 'z')) && q - j < 4) ++q;
            if (q > j && q - j <= 3 && (q >= b || space(v[q]) || sep(v[q]) || closeOf(v[q]) || among(v[q], U"(（"))) { k = q; gap = true; }
        }
        while (k < b && (space(v[k]) || sep(v[k]))) { gap = true; ++k; }
        if (needSep && !gap) return false;
        if (k < b && (digit(v[k]) || v[k] == '%')) return false;   // 12.5 / 3:30 / 1-2 같은 수
        s.title = k; s.end = b;
        return true;
    };
    auto keyOf = [&](size_t x, size_t y) { U k; for (size_t q = x; q < y; ++q) if (!space(v[q])) k += v[q]; return k; };
    char32_t c0 = v[a];
    size_t j = 0;
    // 1) 괄호로 감싼 앞머리: 【古代修真】01 · 【古代修真】 01 제목 · 【01】 · ［番外］3
    char32_t cl = closeOf(c0);
    bool symmetric = !cl && symWrap(c0);
    if (cl || symmetric) {
        size_t r = a; while (r < b && v[r] == c0) ++r;   // 같은 꾸밈이 여러 개: --古代--
        size_t run = r - a;
        size_t k = r;
        if (cl) { while (k < b && v[k] != cl && k - r <= 20) ++k; if (k >= b || v[k] != cl) return false; }
        else {
            while (k < b && v[k] != c0 && k - r <= 20) ++k;
            if (k >= b) return false;
            size_t e = k; while (e < b && v[e] == c0) ++e;
            if (e - k != run) return false;
        }
        size_t inA = r, inB = k;
        size_t after = cl ? k + 1 : k + run;
        while (inA < inB && space(v[inA])) ++inA;
        while (inB > inA && space(v[inB - 1])) --inB;
        if (inB <= inA) return false;
        long n = readNum(v, inA, j);
        if (n >= 0 && j == inB) {                       // 【01】 제목 / -1-
            if (!rest(after, false)) return false;
            s.key = U(1, c0) + U"#" + U(1, cl ? cl : c0); s.num = n;
        } else {                                        // 【古代修真】01
            size_t p = after; while (p < b && space(v[p])) ++p;
            if (p >= b) return false;
            n = readNum(v, p, j);
            if (n < 0 || !rest(j, true)) return false;
            s.key = U(1, c0) + keyOf(inA, inB) + U(1, cl ? cl : c0) + U"#"; s.num = n;
        }
    } else if (c0 == 0x7B2C /*第*/) {
        // 2) 第 + 번호 + 단위 + 붙여 쓴 제목: 第一卷天下大亂 (단위 뒤가 띄어 쓴 줄은 원래 판별이 알아봄)
        size_t p = a + 1; while (p < b && space(v[p]) && p - a < 3) ++p;
        long n = readNum(v, p, j);
        if (n < 0) return false;
        while (j < b && space(v[j]) && j - p < 10) ++j;
        if (j >= b || !unitChar(v[j])) return false;
        s.key = U(U"第#") + v[j]; s.num = n;
        s.title = j + 1; while (s.title < b && (space(v[s.title]) || sep(v[s.title]))) ++s.title;
        s.end = b;
    } else {
        // 3) 번호로 시작: 01｜雪落他肩頭 · 12 · 一 · 3. 제목
        long n = readNum(v, a, j);
        if (n < 0) return false;
        if (j < b && !space(v[j]) && !sep(v[j])) return false;      // 3화 · 3人 · 1st 등은 아님
        if (j < b && (v[j] == '.' || v[j] == 0xFF0E) && j + 1 < b && !space(v[j + 1])) return false;   // 3.Hello 같은 줄
        if (!rest(j, false)) return false;
        U k = U"#";
        size_t q = j; while (q < b && space(v[q])) ++q;
        if (q >= b) k += U"$";
        else if (sep(v[q])) k += v[q];
        else k += U" ";
        s.key = k; s.num = n;
    }
    // 쪽 번호와 같은 꼴은 회차로 보지 않음: 숫자만 있는 줄 "12", "- 12 -", "[12]", "(12)", "<12>", "=12=" (정리 엔진의 쪽 번호 판별과 같은 꾸밈)
    if (s.title >= s.end && (s.key == U"#$" || (s.key.size() == 3 && s.key[1] == '#' && among(s.key[0], U"-–—―[(<=~～_*"))))
        return false;
    // 결과 자리: 넘겨받은 줄(v0)의 자리로 되돌림
    auto back = [&](size_t x) { return x < at.size() ? at[x] : v0.size(); };
    s.title = back(s.title);
    s.end = s.end >= v.size() ? v0.size() : back(s.end - 1) + 1;
    if (s.title > s.end) s.title = s.end;
    return true;
}

// 권 끝 표시 줄: "（第一卷【古代修真】・完）", "——【第二卷《權臣折腰》・完】——" (회차 제목이 아님)
inline bool endMarker(const U& v0) {
    U v; for (char32_t c : v0) if (!invisible(c) && !space(c)) v += c;
    size_t b = v.size();
    while (b > 0 && among(v[b - 1], U")）]］】>＞〉》」』〕-–—―~～=＝*＊")) --b;
    return b >= 3 && v[b - 1] == 0x5B8C /*完*/ && among(v[b - 2], U"・·•");
}

// 글 전체에서 회차로 볼 모양 목록
struct Series {
    std::vector<U> keys;   // 정렬됨
    bool empty() const { return keys.empty(); }
    bool match(const U& line, Shape* out = nullptr) const {
        if (keys.empty()) return false;
        Shape s;
        if (!lineShape(line, s) || endMarker(line)) return false;
        if (!std::binary_search(keys.begin(), keys.end(), s.key)) return false;
        if (out) *out = s;
        return true;
    }
};

inline Series detect(const U& text) {
    struct Hit { U key; long num; size_t line; };
    std::vector<Hit> hits;
    size_t a = 0, n = text.size(), line = 0;
    while (a <= n) {
        size_t e = text.find(U'\n', a); if (e == U::npos) e = n;
        if (e - a <= 160) {
            size_t k = a; while (k < e && (space(text[k]) || invisible(text[k]))) ++k;
            if (k < e) {
                char32_t c = text[k];
                if (digit(c) || hanDigit(c) >= 0 || hanUnit(c) || closeOf(c) || symWrap(c) || c == 0x7B2C) {   // 빠른 거르기
                    Shape s;
                    U ln = text.substr(a, e - a);
                    if (lineShape(ln, s) && !endMarker(ln)) hits.push_back({s.key, s.num, line});
                }
            }
        }
        ++line;
        a = e + 1;
        if (e >= n) break;
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) { return x.key < y.key; });
    Series r;
    for (size_t i = 0; i < hits.size();) {
        size_t j = i; while (j < hits.size() && hits[j].key == hits[i].key) ++j;
        size_t cnt = j - i;
        if (cnt >= 3) {
            size_t plus = 0, reset = 0;
            std::vector<size_t> gaps;
            for (size_t k = i + 1; k < j; ++k) {
                long p = hits[k - 1].num, c = hits[k].num;
                if (c == p + 1) plus++;
                else if (c <= 1 && p >= 2) reset++;      // 편마다 번호를 1부터 다시 셈 (글 앞 목차 뒤 본문 포함)
                gaps.push_back(hits[k].line - hits[k - 1].line);
            }
            std::sort(gaps.begin(), gaps.end());
            size_t steps = cnt - 1;
            // 다시 1부터 세는 곳은 드물어야 함(편이 바뀔 때만): 회차마다 1, 2, 3으로 다시 세는 소제목 번호는 회차가 아님
            //   (드물다 = 열 번에 한 번 이하, 또는 다시 세기 전까지 평균 15회 이상 이어짐)
            bool order = plus * 10 >= steps * 6 && (plus + reset) * 20 >= steps * 17 && (reset * 10 <= cnt || cnt >= 15 * (reset + 1));
            bool apart = gaps[gaps.size() / 2] >= 4;      // 줄마다 이어진 번호 목록이 아님
            if (order && apart) r.keys.push_back(hits[i].key);
        }
        i = j;
    }
    std::sort(r.keys.begin(), r.keys.end());
    return r;
}

}  // namespace chapseries

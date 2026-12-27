// TextTidy - 문단 정리 엔진
#include "engine.h"
#include <thread>
#include <exception>
#include "chapter_series.h"
#include "repair_lexicon.h"
#include <vector>
#include <array>
#include <cstdint>
#include <regex>
#include <map>
#include <unordered_map>
#include <algorithm>
#include <climits>
#include <cstring>
#include <string_view>
#include <unordered_set>
#include <optional>
#include "tag_line.h"

namespace {

typedef char32_t C;
typedef std::u32string S;

// 공백으로 보이는 글자: 일반 공백, 탭, 전각 공백, NBSP 등 유니코드 공백과
// 한글 채움 문자(ㅤ U+3164, ﾠ U+FFA0, 초성·중성 채움)와 점자 공백(⠀)처럼 "빈칸"으로 쓰이는 글자
bool isWS(C c) {
    if (c > ' ' && c < 0xA0) return false;  // 흔한 글자 빠른 길 (결과 같음)
    return c == ' ' || c == '\t' || c == 0x3000 || c == 0xA0 || (c >= 0x2000 && c <= 0x200A) ||
           c == 0x202F || c == 0x205F || c == 0x1680 || c == 0x3164 || c == 0xFFA0 || c == 0x115F ||
           c == 0x1160 || c == 0x2800;
}
// 낱말 단위로 넘긴 좁은 한글 글인가: 문장 중간에서 넘어간 줄 상당수가 한계 폭보다 짧고, 그 까닭이 "다음 낱말이 들어갈 자리가 없어서"임
// (글자 단위로 자른 글은 문장 중간에서 넘어간 줄이 거의 모두 꽉 차 있음)
struct WrapVote { int u = 0, shortN = 0, nofit = 0;
    void add(int len, int first, int top) { ++u; if (len < top - 1) ++shortN; if (len + 1 + first > top) ++nofit; }
    bool word() const { return u >= 8 && shortN * 100 >= u * 25 && nofit * 100 >= u * 90; } };
// 보이지 않는 서식 문자(결합자·방향 표시·소프트 하이픈·이체 선택자 등). 원문 그대로 두되,
// 문장 끝·줄 첫머리 판단 같은 곳에서는 없는 것처럼 건너뛰고 봄
bool isInvisible(C c) {
    if (c < 0xAD || (c >= 0xAC00 && c <= 0xD7A3)) return false;  // 빠른 길 (결과 같음)
    return c == 0x200B || c == 0x200C || c == 0x200D || c == 0xFEFF || c == 0x2060 || c == 0xAD || c == 0x180E ||
           c == 0x200E || c == 0x200F || (c >= 0x202A && c <= 0x202E) || (c >= 0x2061 && c <= 0x2064) ||
           (c >= 0x2066 && c <= 0x2069) || (c >= 0xFE00 && c <= 0xFE0F);
}
// 보이지 않는 글자를 건너뛴 마지막/첫 글자
C lastVis(const S& t) { for (size_t i = t.size(); i > 0; --i) if (!isInvisible(t[i - 1])) return t[i - 1]; return 0; }
C firstVis(const S& t) { for (C c : t) if (!isInvisible(c)) return c; return 0; }
bool isHangul(C c) { return (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0x3130 && c <= 0x318F) || (c >= 0x1100 && c <= 0x11FF); }
bool isHangulSyl(C c) { return c >= 0xAC00 && c <= 0xD7A3; }
bool isKanaHan(C c) { return (c >= 0x3040 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF); }
bool isAsciiAlpha(C c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool isDigit(C c) { return (c >= '0' && c <= '9') || (c >= 0xFF10 && c <= 0xFF19); }
bool isLetterDigit(C c) {
    if (c < 0x80) return isAsciiAlpha(c) || isDigit(c);
    if (isHangul(c) || isKanaHan(c) || isDigit(c) || (c >= 0xC0 && c <= 0x24F) || (c >= 0x370 && c <= 0x4FF) ||
        (c >= 0xFF21 && c <= 0xFF3A) || (c >= 0xFF41 && c <= 0xFF5A) || (c >= 0x2160 && c <= 0x217F))
        return true;
    // 그 밖의 문자: 아르메니아·히브리·아랍·인도계·태국·라오·티베트·미얀마·조지아·에티오피아·크메르·베트남 (문장부호는 제외)
    if (c == 0x589 || c == 0x5BE || c == 0x5C0 || c == 0x5C3 || c == 0x5C6 || c == 0x60C || c == 0x61B || c == 0x61F ||
        c == 0x66A || c == 0x66B || c == 0x66C || c == 0x6D4 || c == 0x964 || c == 0x965 || c == 0xF0D || c == 0x104A ||
        c == 0x104B || (c >= 0x1360 && c <= 0x1368) || (c >= 0x17D4 && c <= 0x17DA))
        return false;
    return (c >= 0x530 && c <= 0x74F) || (c >= 0x900 && c <= 0xDFF) || (c >= 0xE00 && c <= 0xEFF) || (c >= 0xF00 && c <= 0xFFF) ||
           (c >= 0x1000 && c <= 0x109F) || (c >= 0x10A0 && c <= 0x10FF) || (c >= 0x1200 && c <= 0x137F) ||
           (c >= 0x1780 && c <= 0x17FF) || (c >= 0x1E00 && c <= 0x1EFF);
}
// 옛 모바일 txt는 CP949 바이트 수로 잘랐으므로 그 기준의 폭
int cw(C c) {
    if (c < 0x80) return 1;
    if (isInvisible(c)) return 0;
    if ((c >= 0x1100 && c <= 0x115F) || (c >= 0x2000 && c <= 0x2BFF) || (c >= 0x2E80 && c <= 0xA4CF) ||
        (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) ||
        (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || c >= 0x20000 || c == 0xB7)
        return 2;
    return 1;
}
int widthOf(const S& s) { int w = 0; for (C c : s) w += cw(c); return w; }

bool isStrongTerm(C c) {
    return c == '.' || c == '!' || c == '?' || c == 0x3002 || c == 0xFF01 || c == 0xFF1F || c == 0xFF0E ||
           c == 0x61F || c == 0x6D4 || c == 0x964 || c == 0x965 || c == 0x589 || c == 0x1362 || c == 0x37E ||  // ؟ ۔ । ॥ ։ ። ;
           c == 0x104B || c == 0xF0D || c == 0x17D4;  // 미얀마 ။ 티베트 ། 크메르 ។
}
bool isWeakTerm(C c) {
    return c == 0x2026 || c == 0x2025 || c == '~' || c == 0xFF5E || c == 0x2661 || c == 0x2665 || c == 0x266A ||
           c == 0x266C || c == 0x2606 || c == 0x2605;
}
bool isTermChar(C c) { return isStrongTerm(c) || isWeakTerm(c); }
bool isOpenQuote(C c) { return c == '"' || c == 0x201C || c == 0x201E || c == 0x2018 || c == '\'' || c == 0x300C || c == 0x300E || c == 0xAB || c == 0x2039; }
bool isCloseQuote(C c) { return c == '"' || c == 0x201D || c == 0x2019 || c == '\'' || c == 0x300D || c == 0x300F || c == 0xBB || c == 0x203A; }
bool isUpperWest(C c) {  // 대소문자가 있는 문자(라틴·그리스·키릴)의 대문자
    if (c < 0x80) return c >= 'A' && c <= 'Z';
    if (c >= 0xC0 && c <= 0xDE) return c != 0xD7;
    if (c >= 0x100 && c <= 0x17F) {  // 폴란드어·체코어·터키어 등
        if (c == 0x130 || c == 0x178) return true;
        if (c == 0x131 || c == 0x138 || c == 0x149 || c == 0x17F) return false;
        if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) != 0;
        return (c & 1) == 0;
    }
    if (c == 0x386 || (c >= 0x388 && c <= 0x38F && c != 0x38B && c != 0x38D) || (c >= 0x391 && c <= 0x3AB && c != 0x3A2)) return true;  // 그리스어
    if (c >= 0x400 && c <= 0x42F) return true;                                      // 키릴 (우크라이나어 Є І Ї 포함)
    if (c >= 0x460 && c <= 0x4FF) return (c & 1) == 0 && !(c >= 0x482 && c <= 0x489);  // 키릴 확장 (Ґ 등)
    if (c >= 0x1E00 && c <= 0x1EFF) return (c & 1) == 0;                            // 베트남어
    return false;
}
bool isLowerWest(C c) {
    if (c < 0x80) return c >= 'a' && c <= 'z';
    if (c >= 0xDF && c <= 0xFF) return c != 0xF7;
    if (c >= 0x100 && c <= 0x17F) return !isUpperWest(c);
    if (c == 0x390 || (c >= 0x3AC && c <= 0x3CE)) return true;
    if (c >= 0x430 && c <= 0x45F) return true;
    if (c >= 0x460 && c <= 0x4FF) return (c & 1) != 0 && !(c >= 0x482 && c <= 0x489);
    if (c >= 0x1E00 && c <= 0x1EFF) return (c & 1) != 0;
    return false;
}
bool isDashC(C c) { return c == 0x2014 || c == 0x2013; }
// 러시아어 등에서 "— 대사"로 시작하는 문단 (한글·한자·가나가 없는 글)
bool isDashDialogue(const S& u) {
    size_t i = 0;
    while (i < u.size() && (isWS(u[i]) || isInvisible(u[i]))) ++i;
    if (i + 1 >= u.size() || !isDashC(u[i])) return false;
    C d = u[i + 1];
    if (!(isWS(d) || isUpperWest(d) || isLowerWest(d) || d == 0xBF || d == 0xA1 || d == 0xAB || d == '"' || d == 0x201E || d == 0x201C)) return false;
    for (C c : u) if (isHangul(c) || isKanaHan(c)) return false;
    return true;
}
bool isCloseBracket(C c) { return c == ')' || c == ']' || c == 0x3011 || c == 0x3009 || c == 0x300B || c == 0xFF09; }

// 문장 끝으로 볼 만한 한글 어미
bool isEndingSyl(C c) {
    static const char32_t e[] = U"다요죠까네군지야아어래냐해라자니오";
    for (const char32_t* p = e; *p; ++p) if (*p == c) return true;
    return false;
}
bool isLineEndSyl(C c) {  // 줄 끝이 이것이면 문장이 끝났다고 봄(구두점 없는 글)
    static const char32_t e[] = U"다요죠까네";
    for (const char32_t* p = e; *p; ++p) if (*p == c) return true;
    return false;
}

bool startsWith(const S& s, size_t pos, const char32_t* w) {
    size_t i = 0;
    for (; w[i]; ++i) if (pos + i >= s.size() || s[pos + i] != w[i]) return false;
    return true;
}
bool startsWithCI(const S& s, const char* w) {
    size_t i = 0;
    for (; w[i]; ++i) {
        if (i >= s.size()) return false;
        C c = s[i]; if (c >= 'A' && c <= 'Z') c += 32;
        if (c != (C)w[i]) return false;
    }
    return true;
}

// 0: 끝나지 않음, 1: 약하게 끝남(어미·괄호), 2: 문장부호로 끝남
int endKind(const S& t) {
    if (t.empty()) return 0;
    C c = lastVis(t);
    if (!c) return 0;
    if (isCloseQuote(c)) return 2;
    if (c == 0x201C || c == 0xAB) {
        size_t k = t.size(); while (k > 0 && isInvisible(t[k - 1])) --k;
        bool hg = false; for (C x : t) if (isHangul(x)) { hg = true; break; }
        if (!hg && k >= 2 && isTermChar(t[k - 2])) return 2;
    }
    if (isCloseBracket(c)) return 1;
    if (isTermChar(c)) return 2;
    if (isLineEndSyl(c)) return 1;
    if (c >= 0xE00 && c <= 0xEFF) return 1;  // 태국어·라오어는 문장 끝 부호가 없어 줄 끝을 문장 끝으로 봄
    if (c >= 0x3131 && c <= 0x318E) return 1;  // ㅋㅋ ㅎㅎ ㅠㅠ
    return 0;
}

bool isSymbolLine(const S& t) {
    for (C c : t) if (isLetterDigit(c)) return false;
    return !t.empty();
}

// 그림 문자(이모지): ✅ 🍵 ❤️ 👍🏻 등. 이체 선택자·결합자·피부색 표시 포함
bool isEmojiC(C c) {
    if (c == 0x2605 || c == 0x2606) return false;  // ★ ☆ 는 구분선·제목 장식으로 따로 다룸
    return (c >= 0x1F000 && c <= 0x1FAFF) || (c >= 0x2600 && c <= 0x27BF) || (c >= 0x2B50 && c <= 0x2B55) ||
           c == 0xFE0F || c == 0x200D || c == 0x20E3 || c == 0x3030 || c == 0x303D || c == 0x3297 || c == 0x3299;
}
// 표의 한 줄: "| 이름 | 설명 |" (앞뒤가 | ). 다른 줄과 잇거나 문장마다 나누지 않음
bool isTableRow(const S& t) {
    size_t a = 0, b = t.size();
    while (a < b && (isWS(t[a]) || isInvisible(t[a]))) ++a;
    while (b > a && (isWS(t[b - 1]) || isInvisible(t[b - 1]))) --b;
    if (b - a < 2 || t[a] != '|' || t[b - 1] != '|') return false;
    return true;
}
// 목록 항목으로 시작하는 줄: "* 항목" "- 항목" "• 항목" "✅ 항목" "1. 항목" "2) 항목" "① 항목"
// (앞 줄에 이어 붙이면 안 됨)
bool isListItemStart(const S& t) {
    size_t i = 0, n = t.size();
    while (i < n && (isWS(t[i]) || isInvisible(t[i]))) ++i;
    if (i >= n) return false;
    C c = t[i];
    auto spAfter = [&](size_t k) { return k < n && isWS(t[k]); };
    if ((c == '*' || c == '-' || c == '+' || c == 0x2022 || c == 0x00B7 || c == 0x25E6 || c == 0x25AA || c == 0x2023 ||
         c == 0x2043 || c == 0x25CF || c == 0x25CB || c == 0x25A0 || c == 0x25A1 || c == 0x25B6 || c == 0x25B8 ||
         c == 0x25BA || c == 0x2192 || c == 0x2605 || c == 0x2606 || c == 0x203B) && spAfter(i + 1)) return true;
    if (c >= 0x2460 && c <= 0x2473) return true;               // ① ~ ⑳
    if (c == 0x2705 || c == 0x2611 || c == 0x2612 || c == 0x2714 || c == 0x2716 || c == 0x274C || c == 0x2610) return true;  // ✅ ☑ ☒ ✔ ✖ ❌ ☐
    if (isDigit(c)) {
        size_t k = i; while (k < n && isDigit(t[k])) ++k;
        if (k - i <= 2 && k < n && (t[k] == '.' || t[k] == ')') && spAfter(k + 1)) return true;
    }
    return false;
}

bool isHeading(const S& t, int w) {
    if (t.empty()) return false;
    {   // "# 【제목】(1-2) 저자… 글자 수: 1234" 같은 회차 머리말은 길어도 제목
        size_t k = 0; while (k < t.size() && (isInvisible(t[k]) || isWS(t[k]))) ++k;
        if (k < t.size() && t[k] == '#') {
            size_t q = k + 1; while (q < t.size() && (t[q] == '#' || t[q] == ' ')) ++q;
            if (q < t.size() && t[q] == 0x3010 && t.find(0x3011, q) != S::npos && w <= 240) return true;
        }
    }
    if (w > 40) return false;
    C c = firstVis(t);
    bool pat = false;
    if (isDigit(c)) {
        // "1화", "3. 제목", "12장" 등. 소수("3.5리 정도…")는 제목 번호가 아님
        size_t k = 0; while (k < t.size() && (isInvisible(t[k]) || isWS(t[k]))) ++k;
        while (k < t.size() && isDigit(t[k])) ++k;
        pat = !(k + 1 < t.size() && t[k] == '.' && isDigit(t[k + 1]));
    }
    else if (c == 0xC81C /*제*/ && t.size() > 1 && (isDigit(t[1]) || (t[1] == ' ' && t.size() > 2 && isDigit(t[2])))) pat = true;
    else if (c == 0x7B2C /*第*/ || c == '#' || c == '<' || c == 0x3008 || c == 0x300A || c == '[' || c == 0x3010 || c == '=' ||
             c == '-' || c == '+' || c == '*' || c == 0x25C6 || c == 0x25C7 || c == 0x25A0 || c == 0x25A1 || c == 0x25CF ||
             c == 0x25CB || c == 0x2605 || c == 0x2606 || c == 0x203B || c == 0x25B6 || c == 0x25B7 || c == 0x25BA)
        pat = true;
    else if (startsWithCI(t, "ep.") || startsWithCI(t, "ch.")) pat = true;
    else {
        // 영어 낱말은 뒤에 글자가 더 붙지 않아야 제목: "Part 2" "Chapter IV" (O)  "party." "parting" "chapters" (X)
        static const char* ew[] = {"prologue", "epilogue", "chapter", "episode", "part", nullptr};
        for (int i = 0; ew[i]; ++i) {
            size_t len = 0; while (ew[i][len]) ++len;
            if (startsWithCI(t, ew[i]) && (t.size() == len || !isLetterDigit(t[len]) || isDigit(t[len]))) { pat = true; break; }
        }
        static const char32_t* kw[] = {U"프롤로그", U"에필로그", U"외전", U"후기", U"작가", U"서장", U"종장",
                                       U"막간", U"번외", U"특별편", U"공지", U"챕터", U"목차", U"序", nullptr};
        for (int i = 0; !pat && kw[i]; ++i) if (startsWith(t, 0, kw[i])) { pat = true; break; }
    }
    if (!pat) return false;
    return endKind(t) != 2 || w <= 10;
}

struct Line {
    S t;
    std::vector<int> m;  // t[k]의 원본 위치
    int lead = 0;       // 앞 공백 폭
    bool trail = false; // 뒤에 공백이 있었음
    int gap = 0;        // 앞에 있던 빈 줄 수
    int w = 0;
    int rw = 0;         // 앞 공백 포함 원래 폭(고정폭 판정용)
    bool head = false, sym = false;
    bool afterJunk = false;  // 바로 앞에서 쪽 번호·광고 줄을 지웠음 (그 간격은 장면 전환이 아님)
    bool dz = false;    // 이 줄 뒤의 빈 줄 1개는 문단 구분이 아니라 끊긴 줄 사이 (글 일부만 "줄마다 빈 줄"인 구간)
    bool lj = false;    // 이 줄 둘레에 끊긴 줄이 많음 (글 일부만 끊긴 구간): 글 전체 판정과 상관없이 이음
    int  run = 0;       // 빈 줄 없이 이어진 줄 묶음의 줄 수
    bool subT = false;  // 바로 앞 회차 번호 줄("제2장")의 부제 줄 — 번호 줄과 한 줄로 합침 (v2.5.8)
    bool chapLong = false;  // 문장으로 쓴 긴 회차 제목 줄 ("제1장. …했다.") (v2.5.8)
    char tag = 0;       // 태그 줄: 1 = "태그 : …"의 첫 줄, 2 = 다음 줄로 이어진 태그 값 (v2.11.0)
};

// ---------- 문장 나누기 ----------
bool isAbbrev(const S& p, size_t dot) {
    // dot 위치의 '.' 앞 단어가 약어/이니셜인지
    size_t b = dot;
    auto wl = [](C c) { return isUpperWest(c) || isLowerWest(c) || (c >= 0x180 && c <= 0x24F); };
    while (b > 0 && wl(p[b - 1])) --b;
    size_t len = dot - b;
    if (len == 0) return false;
    if (len == 1 && isUpperWest(p[b])) return true;  // J. K.
    if (len == 1 && b > 0 && p[b - 1] == '.') return true;  // p.m. i.e. z.B. Т.е. 의 끝 글자
    S word = p.substr(b, len);
    for (auto& ch : word) if (ch >= 'A' && ch <= 'Z') ch += 32;
    static const char32_t* ab[] = {U"mr", U"mrs", U"ms", U"dr", U"st", U"vs", U"etc", U"no", U"jr", U"sr", U"prof", U"e", U"i", U"inc", U"ltd", U"co", U"vol", U"fig", U"approx", U"nr", U"str", U"bzw", U"usw", U"vgl", U"ca", U"mme", U"mlle",
                                  U"jan", U"feb", U"mar", U"apr", U"jun", U"jul", U"aug", U"sep", U"sept", U"oct", U"nov", U"dec",
                                  U"gen", U"gov", U"sgt", U"capt", U"lt", U"col", U"rev", U"hon", U"dept", U"univ", U"corp", U"messrs",
                                  U"sig", U"sigg", U"dott", U"avv", U"ing", U"sra", U"srta", U"hr", U"fr", U"frl", U"mgr", nullptr};
    for (int i = 0; ab[i]; ++i) if (word == ab[i]) return true;
    return false;
}

bool attachedAfterQuote(const S& p, size_t pos) {
    static const char32_t* w[] = {U"하고", U"하며", U"하면서", U"하는", U"하자", U"하곤", U"하던", U"하더니", U"하니",
                                  U"라고", U"라며", U"라는", U"라면서", U"이라고", U"이라며", U"이라는", U"란 ", U"이란 ", nullptr};
    for (int i = 0; w[i]; ++i) if (startsWith(p, pos, w[i])) return true;
    return false;
}

struct Range { size_t a, len; };
// 따옴표·괄호 짝 찾기. role: 0 보통 글자(짝 없는 따옴표 포함), 1 여는 것, 2 닫는 것
// startQ: 앞 문단에서 열린 채 넘어온 따옴표 (0 없음, 1 곧은 ", 2 둥근 “ 「 『)
// endQ: 이 문단 끝에서 열린 채 남은 따옴표 (다음 문단으로 이어지는 대사)
static const size_t kMaxOpenTail = 300;  // 닫히지 않은 따옴표가 이보다 길게 이어지면 따옴표로 보지 않음
bool isBrOpen(C c) {
    return c == '(' || c == '[' || c == 0xFF08 || c == 0xFF3B || c == 0x3010 || c == 0x3014 || c == 0x300A || c == 0x3008 ||
           c == 0x3016 || c == 0xAB || c == 0x2039 || c == 0x27E6 || c == 0x27EA || c == 0x3018;
}
C brCloseOf(C c) {
    switch (c) {
        case '(': return ')'; case '[': return ']'; case 0xFF08: return 0xFF09; case 0xFF3B: return 0xFF3D;
        case 0x3010: return 0x3011; case 0x3014: return 0x3015; case 0x300A: return 0x300B; case 0x3008: return 0x3009;
        case 0x3016: return 0x3017; case 0xAB: return 0xBB; case 0x2039: return 0x203A; case 0x27E6: return 0x27E7;
        case 0x27EA: return 0x27EB; case 0x3018: return 0x3019;
    }
    return 0;
}
bool isBrClose(C c) {
    return c == ')' || c == ']' || c == 0xFF09 || c == 0xFF3D || c == 0x3011 || c == 0x3015 || c == 0x300B || c == 0x3009 ||
           c == 0x3017 || c == 0xBB || c == 0x203A || c == 0x27E7 || c == 0x27EB || c == 0x3019;
}
C qCloseOf(C c) { return c == 0x201E ? 0x201C : c == 0x201C ? 0x201D : c == 0x2018 ? 0x2019 : c == 0x300C ? 0x300D : c == 0x300E ? 0x300F : 0; }
bool isQClose(C c) { return c == 0x201D || c == 0x2019 || c == 0x300D || c == 0x300F; }
static bool straightResync(const S& p, int startQ, std::vector<char>& role, bool& inside, size_t& lastOpen, int nq);  // 아래 fixSpacing 앞
void encloseRoles(const S& p0, int startQ, std::vector<char>& role, int& endQ) {
    // 독일식 »대사«: 한글 없는 문단에서 » 가 « 보다 먼저 나오고 바로 뒤에 글자가 오면 짝을 뒤집어 봄
    S sw; const S* pp = &p0;
    {
        size_t fa = p0.find(0xAB), fb = p0.find(0xBB);
        bool hg = false; for (C x : p0) if (isHangul(x)) { hg = true; break; }
        if (!hg && fb != S::npos && fa != S::npos && fb < fa && fb + 1 < p0.size() && !isWS(p0[fb + 1])) {
            sw = p0;
            for (auto& x : sw) { if (x == 0xAB) x = 0xBB; else if (x == 0xBB) x = 0xAB; }
            pp = &sw;
        }
    }
    const S& p = *pp;
    size_t n = p.size();
    role.assign(n, 0);
    endQ = 0;
    // 곧은 따옴표: 차례로 여닫음
    {
        bool inside = startQ == 1;
        size_t lastOpen = SIZE_MAX;
        int nq = 0;
        for (size_t i = 0; i < n; ++i) {
            if (p[i] != '"') continue;
            nq++;
            if (inside) { role[i] = 2; inside = false; lastOpen = SIZE_MAX; }
            else { role[i] = 1; inside = true; lastOpen = i; }
        }
        // 원문에서 따옴표 하나가 빠지거나 남으면 차례로 여닫는 짝이 그 뒤로 모두 뒤집혀(대사↔서술) 문단 끝까지 망가짐.
        // 자리로 보아 여는 것/닫는 것이 뚜렷한 따옴표와 어긋나는 곳이 여럿이면, 짝 잃은 따옴표 하나를 버리고 다시 맞춤
        // (어긋남이 가장 적은 짝을 고름). 원문이 바른 글은 어긋남이 없어 예전 그대로.
        straightResync(p, startQ, role, inside, lastOpen, nq);
        if (inside && lastOpen != SIZE_MAX) {
            if (n - lastOpen > kMaxOpenTail) role[lastOpen] = 0; else endQ = 1;
        }
    }
    // 곧은 작은따옴표: 문단 안에서 짝이 맞을 때만 (영문 don't 같은 줄임표는 제외)
    {
        std::vector<size_t> sq;
        for (size_t i = 0; i < n; ++i) {
            if (p[i] != '\'') continue;
            bool apos = i > 0 && i + 1 < n && isAsciiAlpha(p[i - 1]) && isAsciiAlpha(p[i + 1]);
            if (!apos) sq.push_back(i);
        }
        // 영문 복수 소유격·줄임말("convicts' cells", "Holmes' attention", "'tis", "'em")을 빼고 봐서 짝이 맞으면 그것을 씀
        if (!sq.empty()) {
            auto elision = [&](size_t i) {
                static const char32_t* ew[] = {U"tis ", U"twas ", U"em ", U"em,", U"em.", U"cause ", U"til ", U"round ", nullptr};
                for (int k = 0; ew[k]; ++k) {
                    S w = ew[k]; bool ok = true;
                    for (size_t q = 0; q < w.size(); ++q) {
                        if (i + 1 + q >= n) { ok = false; break; }
                        C c = p[i + 1 + q]; if (c >= 'A' && c <= 'Z') c += 32;
                        if (c != w[q]) { ok = false; break; }
                    }
                    if (ok && (i == 0 || !isAsciiAlpha(p[i - 1]))) return true;
                }
                return false;
            };
            std::vector<size_t> s2;
            for (size_t i : sq) {
                bool poss = i > 0 && (p[i - 1] == 's' || p[i - 1] == 'S') && (i + 1 >= n || !isAsciiAlpha(p[i + 1])) &&
                            i > 1 && isAsciiAlpha(p[i - 2]);
                if (!poss && !elision(i)) s2.push_back(i);
            }
            if (s2.size() % 2 == 0) sq.swap(s2);
        }
        if (sq.size() % 2 == 0)
            for (size_t k = 0; k + 1 < sq.size(); k += 2) { role[sq[k]] = 1; role[sq[k + 1]] = 2; }
    }
    // 둥근·낫표 따옴표, 괄호: 쌓아서 짝 맞춤
    std::vector<size_t> st;
    bool virt = startQ == 2;
    for (size_t i = 0; i < n; ++i) {
        C c = p[i];
        if (c == 0x201C && !st.empty() && p[st.back()] == 0x201E) { role[st.back()] = 1; role[i] = 2; st.pop_back(); continue; }  // 독일식 „…“
        if (qCloseOf(c) || isBrOpen(c)) { st.push_back(i); continue; }
        if (isQClose(c) || isBrClose(c)) {
            if (!st.empty()) {
                C o = p[st.back()];
                C want = qCloseOf(o) ? qCloseOf(o) : brCloseOf(o);
                if (want == c) { role[st.back()] = 1; role[i] = 2; st.pop_back(); continue; }
                // 짝이 안 맞으면 안쪽 것을 버리고 다시 봄
                bool matched = false;
                for (size_t k = st.size(), lim = 0; k-- > 0 && lim < 8; ++lim) {
                    C o2 = p[st[k]];
                    if ((qCloseOf(o2) ? qCloseOf(o2) : brCloseOf(o2)) == c) { role[st[k]] = 1; role[i] = 2; st.resize(k); matched = true; break; }
                }
                if (matched) continue;
            }
            if (virt && isQClose(c) && st.empty()) { role[i] = 2; virt = false; }
        }
    }
    for (size_t k : st) {  // 닫히지 않은 것: 짧은 둥근 따옴표만 다음 문단으로 이어지는 대사로 봄
        if (qCloseOf(p[k]) && n - k <= kMaxOpenTail && k == st.front()) { role[k] = 1; if (!endQ) endQ = 2; }
    }
}

// 글자 종류: 1 한글, 2 한자·가나, 3 로마자, 0 그 밖
static int scriptFamily(C c) { return isHangulSyl(c) ? 1 : isKanaHan(c) ? 2 : isAsciiAlpha(c) ? 3 : 0; }
std::vector<Range> splitSentences(const S& p, int startQ = 0, bool inSpeech = false) {
    std::vector<Range> out;
    size_t n = p.size();
    std::vector<char> role; int endQ;
    encloseRoles(p, startQ, role, endQ);
    // 중국어·일본어 문단인가: 한자·가나가 있고 한글이 거의 없음 (한자 섞인 한국어 글은 제외)
    size_t nHg = 0, nKH = 0;
    for (C c : p) { if (isHangulSyl(c)) nHg++; else if (isKanaHan(c)) nKH++; }
    bool cjkPara = nKH > 0 && nHg * 20 < nKH;
    bool westPara = nHg == 0 && nKH == 0;  // 한글·한자·가나가 없는 글 (영어·유럽어)
    size_t nGr = 0, nLa = 0;
    if (westPara) for (C c : p) { if (c >= 0x370 && c <= 0x3FF) nGr++; else if (isAsciiAlpha(c)) nLa++; }
    bool greekPara = nGr > nLa;  // 그리스어: ; 가 물음표
    auto term = [&](C c) { return isTermChar(c) || (greekPara && c == ';'); };
    int depth = startQ ? 1 : 0;       // 따옴표·괄호 깊이
    bool encAtStart = startQ != 0;    // 가장 바깥 것이 조각 첫머리에서 열렸나
    bool encQuote = startQ != 0;      // 가장 바깥 것이 따옴표인가 (아니면 괄호)
    size_t start = 0;
    bool seenText = false;  // 지금 조각에 글자가 나왔나 (조각 첫머리 판단)
    auto cutAt = [&](size_t pos) {  // pos: 다음 조각 시작 위치
        if (pos <= start) return;
        size_t a = start, b = pos;
        while (a < b && isWS(p[a])) ++a;
        while (b > a && isWS(p[b - 1])) --b;
        if (b > a) out.push_back({a, b - a});
        start = pos;
        seenText = false;
    };
    auto nextNonWS = [&](size_t i) { while (i < n && isWS(p[i])) ++i; return i; };
    // "— 대사! — сказал он." 처럼 줄표로 쓴 짧은 대사 문단은 따옴표 대사처럼 한 덩어리로 둠
    // (긴 대사는 splitLongSpeech가 대사 안에서 줄만 바꿈)
    if (westPara && !inSpeech && isDashDialogue(p)) { cutAt(n); return out; }
    // 가장 바깥 따옴표·괄호가 닫힌 직후 (i = 닫는 글자 위치)
    // - 안에서 문장이 끝났고 바로 다음이 새 대사면 거기서 나눔: "안녕." "반가워."
    // - 대사 뒤에 이어지는 서술은 붙여 둠: "빨리 시작해!" 드렉셀은 고함을 질렀다.
    // - 문장 첫머리에서 연 괄호 속 문장이 끝났으면 나눔: (그는 떠났다.) 다음 날…
    auto afterClose = [&](size_t i) {
        C last = i > 0 ? p[i - 1] : 0;
        bool ended = isTermChar(last);
        // 말끝을 흐린 대사: 닫는 따옴표 바로 앞의 줄표 (「実は――」 "사실은――" “我——”)
        // 줄표 자체는 문장 끝 글자가 아니므로 따옴표가 닫힐 때만 끝난 것으로 봄 (문장 중간 ――는 그대로)
        // 일본어 웹소설의 가운뎃점 말줄임 (「そう・・・」): 두 개 이상일 때만 (ジョン・スミス의 ・는 아님)
        if (!ended && encQuote && (last == 0x2015 || last == 0x2014 || last == 0x2013 || last == 0x2500 ||
                                   ((last == 0x30FB || last == 0xFF65) && i >= 2 && (p[i - 2] == 0x30FB || p[i - 2] == 0xFF65))))
            ended = true;
        size_t q = nextNonWS(i + 1);
        if (q >= n) return;
        if (ended && ((isOpenQuote(p[q]) && p[q] != '\'') || (p[q] == 0xBB && role[q] == 1))) { cutAt(q); return; }
        if (!encQuote && encAtStart && ended && (q > i + 1 || cjkPara) && !attachedAfterQuote(p, q)) { cutAt(q); return; }
        // 영어·유럽어: 대사가 끝나고 대문자로 새 문장 시작 ("Yes." It cost...)
        C u = p[q];
        if (westPara && encQuote && ended && q > i + 1 && (isUpperWest(u) || u == 0xBF || u == 0xA1)) cutAt(q);
        // 문장이 끝난 대사 바로 뒤에 다른 글자 종류의 문장이 붙음 (v2.8.3): "…거든요.”雨が止んだ。"
        if (ended && q == i + 1) {
            size_t k = i; while (k > 0 && (isTermChar(p[k - 1]) || isCloseQuote(p[k - 1]))) --k;
            C b0 = k > 0 ? p[k - 1] : 0;
            if (scriptFamily(b0) && scriptFamily(u) && scriptFamily(b0) != scriptFamily(u)) cutAt(q);
        }
    };

    auto isSepSym = [](C c) {
        return c == '*' || c == '-' || c == '=' || c == '#' || c == '~' || c == 0x25C6 || c == 0x25C7 || c == 0x25A0 ||
               c == 0x25A1 || c == 0x25CB || c == 0x25CF || c == 0x2605 || c == 0x2606 || c == 0x2500 || c == 0x2501 ||
               c == 0xFF0A || c == 0x203B;
    };
    for (size_t i = 0; i < n; ++i) {
        C c = p[i];
        if (depth == 0 && isSepSym(c) && (i == 0 || isWS(p[i - 1]))) {
            size_t j = i; int cnt = 0;
            while (j < n && (isSepSym(p[j]) || p[j] == ' ')) { if (p[j] != ' ') cnt++; ++j; }
            if (cnt >= 3 && (j >= n || isWS(p[j - 1]))) {
                cutAt(i);
                cutAt(j);
                i = j - 1;
                continue;
            }
        }
        if (role[i] == 1) {
            if (depth == 0) { encAtStart = !seenText; encQuote = !isBrOpen(c) || c == 0xAB || c == 0x2039; }  // « » 는 유럽식 따옴표
            seenText = true;
            depth++;
            continue;
        }
        if (!isWS(c)) seenText = true;
        if (role[i] == 2) {
            if (depth > 0) { depth--; if (depth == 0) afterClose(i); }
            continue;
        }
        if (depth > 0) continue;
        if (!term(c)) continue;

        // 종결부호 묶음
        size_t j = i;
        while (j + 1 < n && term(p[j + 1])) ++j;
        bool strong = false;
        int dotCount = 0;
        for (size_t k = i; k <= j; ++k) {
            if (p[k] == '!' || p[k] == '?' || p[k] == 0x3002 || p[k] == 0xFF01 || p[k] == 0xFF1F ||
                (p[k] != '.' && p[k] != 0xFF0E && isStrongTerm(p[k])) || (greekPara && p[k] == ';')) strong = true;
            if (p[k] == '.') dotCount++;
        }
        bool onlyOneDot = (j == i && c == '.');
        if (onlyOneDot) strong = true;
        C before = i > 0 ? p[i - 1] : 0;
        if (onlyOneDot && (isAbbrev(p, i) || (isDigit(before) && i + 1 < n && isDigit(p[i + 1])))) { i = j; continue; }
        if (onlyOneDot && isDigit(before)) {  // "1. 서론" "12. 그날" 같은 번호 매김
            size_t a = start; while (a < i && isWS(p[a])) ++a;
            bool num = a < i;
            for (size_t q = a; q < i; ++q) if (!isDigit(p[q])) { num = false; break; }
            if (num && i - a <= 3) { i = j; continue; }
            size_t q = i + 1; while (q < n && isWS(p[q])) ++q;
            if (q < n && isDigit(p[q])) { i = j; continue; }  // "1. 2. 3." 나열
        }
        bool endOk = strong || isEndingSyl(before);
        size_t after = j + 1;
        if (after >= n) { i = j; continue; }
        C nx = p[after];
        if (westPara) {
            size_t q = nextNonWS(after);
            // 대사 뒤 말꼬리 "— сказал он" "– said he" 는 앞 대사에 붙임
            if (q < n && isDashC(p[q])) { size_t r = nextNonWS(q + 1); if (r < n && isLowerWest(p[r])) { i = j; continue; } }
            // 문장은 소문자로 시작하지 않으므로, 뒤가 소문자면 약어이거나 문장 중간: "Np. wczoraj" "p. m. con" "т.зв. «новий»"
            size_t r = q;
            while (r < n && (isOpenQuote(p[r]) || isBrOpen(p[r]))) ++r;
            if (r < n && r > after && isLowerWest(p[r])) { i = j; continue; }
            // 소문자 약어 뒤 숫자: "godz. 5" "str. 12" "s. 30"
            if (onlyOneDot && q > after && q < n && isDigit(p[q])) {
                size_t b = i; while (b > 0 && isLowerWest(p[b - 1])) --b;
                if (i > b && i - b <= 5 && (b == 0 || !isUpperWest(p[b - 1]))) { i = j; continue; }
            }
            // 독일어 날짜 "am 3. Oktober"
            if (onlyOneDot && isDigit(before) && q < n && isUpperWest(p[q])) {
                static const char32_t* mon[] = {U"Januar", U"Februar", U"März", U"April", U"Mai", U"Juni", U"Juli", U"August",
                                                U"September", U"Oktober", U"November", U"Dezember", U"Jänner", nullptr};
                bool m = false;
                for (int k = 0; mon[k] && !m; ++k) if (startsWith(p, q, mon[k])) m = true;
                if (m) { i = j; continue; }
            }
            // 말줄임표 뒤 대문자로 새 문장: "ворчать… Когда" "more... Wait" "¿Qué?"
            if (!endOk && isWS(nx) && q < n && (isUpperWest(p[q]) || p[q] == 0xBF || p[q] == 0xA1)) { cutAt(q); i = j; continue; }
        }
        auto jamoTail = [&](size_t q) { return q < n && p[q] >= 0x3131 && p[q] <= 0x318E; };  // "뭐해? ㅋㅋ" "좋아!ㅎㅎ" 같은 웃음·울음 표시는 앞 문장에 붙임
        if (isWS(nx)) {
            // 문장 끝 뒤의 이모지("말씀해 주십시오! 🍵")는 앞 문장에 붙이고, 그 뒤에 글이 더 있으면 거기서 나눔
            size_t q0 = nextNonWS(after), qe = q0;
            while (qe < n && (isEmojiC(p[qe]) || (isWS(p[qe]) && qe + 1 < n && isEmojiC(p[nextNonWS(qe)])))) ++qe;
            if (qe > q0 && (qe >= n || isWS(p[qe]))) {
                if (endOk && qe < n) cutAt(nextNonWS(qe));
                i = qe - 1;
                continue;
            }
            if (endOk && !(strong && jamoTail(nextNonWS(after)))) {
                // 문장 끝 뒤에 띄어 쓴 말줄임표·문장부호만 있는 토막("다음과 같다. ……")은 앞 문장에 붙임 —
                // 혼자 떨어지면 구분선처럼 보임. 그 뒤에 글이 더 있으면 토막 뒤에서 나눔
                size_t q = nextNonWS(after), e = q;
                auto dotLike = [](C c) { return c == '.' || c == 0x2026 || c == 0x2025 || c == '!' || c == '?' || c == 0xFF01 || c == 0xFF1F; };
                while (e < n && dotLike(p[e])) ++e;
                if (e > q && (e >= n || isWS(p[e]))) {
                    if (e < n) cutAt(nextNonWS(e));
                    i = e - 1;
                    continue;
                }
                cutAt(q);
            }
        } else if (isOpenQuote(nx) && nx != '\'') {
            cutAt(after);
        } else if (isHangulSyl(nx) && isHangulSyl(before) && (strong && (!onlyOneDot || isEndingSyl(before)))) {
            // 줄바꿈이 공백 없이 지워진 글: "했다.그는"
            cutAt(after);
        } else if (strong && p[i] != 0x2026 && p[i] != 0x2025 && scriptFamily(before) && scriptFamily(nx) &&
                   scriptFamily(before) != scriptFamily(nx)) {
            // 글자 종류가 바뀌는 곳 (v2.8.3): "지나갔다.真帆は", "いなかった。서윤은", "observatory.雨が"
            cutAt(after);
        } else if (cjkPara && !isCloseQuote(nx) && !isCloseBracket(nx) && nx != 0xFF09 && nx != 0x3015 && nx != 0x3017) {
            // 중국어·일본어: 。！？ 뒤에 띄어쓰기 없이 다음 문장이 이어짐 ("。。。" 같은 말줄임은 제외)
            bool wide = false, dotsOnly = j > i;
            for (size_t k = i; k <= j; ++k) {
                if (p[k] == 0x3002 || p[k] == 0xFF01 || p[k] == 0xFF1F) wide = true;
                if (p[k] != 0x3002) dotsOnly = false;
            }
            // 반각 부호로 쓴 글: "他走了.她问" "彼は言った!彼女は"
            bool half = isKanaHan(before) && (isKanaHan(nx) || isOpenQuote(nx)) &&
                        (strong || onlyOneDot) && p[i] != 0x2026 && p[i] != 0x2025;
            if ((wide && !dotsOnly) || half) cutAt(after);
        }
        i = j;
    }
    cutAt(n);
    return out;
}

bool isDialogue(const S& u) {
    if (isDashDialogue(u)) return true;
    C f = firstVis(u);
    if (!isOpenQuote(f)) return false;
    if (f == 0xAB || f == 0x2039) {  // «제목»을 처럼 닫는 따옴표 뒤에 한글이 붙으면 제목·인용
        C cl = f == 0xAB ? 0xBB : 0x203A;
        size_t k = u.find(f);
        size_t e = u.find(cl, k + 1);
        if (e != S::npos && e + 1 < u.size() && isHangulSyl(u[e + 1])) return false;
    }
    return true;
}

// 글 + 각 글자의 원본 위치
struct TM {
    S t;
    std::vector<int> m;
    void add(C c, int pos) { t += c; m.push_back(pos); }
    void add(const TM& o) { t += o.t; m.insert(m.end(), o.m.begin(), o.m.end()); }
    void add(const S& s, int pos) { for (C c : s) add(c, pos); }
    TM sub(size_t a, size_t len) const { TM r; r.t = t.substr(a, len); r.m.assign(m.begin() + a, m.begin() + a + len); return r; }
    int first() const { return m.empty() ? 0 : m[0]; }
};

// 보이지 않는 글자를 잠시 빼고 f로 다듬은 뒤, 원래 위치 순서대로 다시 끼움 (순서·개수 그대로 보존)
template <class F> TM visApply(const TM& x, F f) {
    bool any = false;
    for (C c : x.t) if (isInvisible(c)) { any = true; break; }
    if (!any) return f(x);
    TM v; std::vector<size_t> invIdx;
    for (size_t i = 0; i < x.t.size(); ++i) {
        if (isInvisible(x.t[i])) invIdx.push_back(i); else v.add(x.t[i], x.m[i]);
    }
    TM r = f(v), out;
    size_t q = 0;
    for (size_t j = 0; j < r.t.size(); ++j) {
        while (q < invIdx.size() && x.m[invIdx[q]] < r.m[j]) { out.add(x.t[invIdx[q]], x.m[invIdx[q]]); ++q; }
        out.add(r.t[j], r.m[j]);
    }
    for (; q < invIdx.size(); ++q) out.add(x.t[invIdx[q]], x.m[invIdx[q]]);
    return out;
}

TM collapseSpaces(const TM& s) {
    TM r; r.t.reserve(s.t.size()); r.m.reserve(s.m.size());
    bool prevSp = false;
    for (size_t i = 0; i < s.t.size(); ++i) {
        C c = s.t[i];
        if (c == ' ') { if (!prevSp) r.add(c, s.m[i]); prevSp = true; }
        else { r.add(c, s.m[i]); prevSp = false; }
    }
    return r;
}

bool isSpaceLike(C c) { return c == ' ' || c == 0x3000 || c == '\t'; }

// 글자마다 띄어 쓴 글("안 녕 하 세 요  반 가 워 요")인가: 한 글자 토큰이 대부분이고 진짜 띄어쓰기는 두 칸 이상
bool detectLetterSpaced(const S& t) {
    int tokens = 0, single = 0, multiRuns = 0;
    size_t i = 0, n = t.size();
    while (i < n) {
        while (i < n && isSpaceLike(t[i])) ++i;
        if (i >= n) break;
        size_t a = i;
        while (i < n && !isSpaceLike(t[i])) ++i;
        tokens++;
        if (i - a == 1 && isHangulSyl(t[a])) single++;
        size_t sp = i;
        while (i < n && isSpaceLike(t[i])) ++i;
        if (i < n && i - sp >= 2) multiRuns++;
    }
    return tokens >= 8 && single * 10 >= tokens * 7 && multiRuns >= 2;
}

// 공백·문장부호 다듬기
// 곧은 따옴표 " 의 자리로 본 성격: 1 여는 자리, 2 닫는 자리, 0 알 수 없음
//   여는 자리: 앞이 공백·글 첫머리·여는 괄호이고 뒤에 글자가 옴     ( 말했다. "그래 )
//   닫는 자리: 앞에 글자·문장부호가 붙어 있고 뒤가 공백·글 끝·문장부호·닫는 괄호   ( 그래." 그가 )
//              또는 앞이 문장 끝 글자이고 뒤에 말을 받는 조사가 붙음   ( 그래."라고 )
static int straightSide(const S& p, size_t i) {
    size_t n = p.size();
    size_t a = i; while (a > 0 && isInvisible(p[a - 1])) --a;
    size_t b = i + 1; while (b < n && isInvisible(p[b])) ++b;
    C pc = a > 0 ? p[a - 1] : 0, nc = b < n ? p[b] : 0;
    bool pSp = pc == 0 || isWS(pc) || isBrOpen(pc);
    bool nSp = nc == 0 || isWS(nc);
    if (pSp && !nSp && !isTermChar(nc) && nc != ',' && !isBrClose(nc)) return 1;
    if (!pSp && (nSp || isTermChar(nc) || nc == ',' || isBrClose(nc))) return 2;
    if (!pSp && isTermChar(pc) && isHangulSyl(nc)) {
        static const char32_t* sfx[] = {U"라고", U"이라고", U"하고", U"하며", U"하는", U"라며", U"라는", U"란", U"냐고", U"며", U"고", nullptr};
        for (int k = 0; sfx[k]; ++k) { S w = sfx[k]; if (p.compare(b, w.size(), w) == 0) return 2; }
    }
    return 0;
}
// 짝을 바꿨으면 true
// nq: 문단의 곧은 따옴표 수 (부르는 쪽이 이미 셈)
static bool straightResync(const S& p, int startQ, std::vector<char>& role, bool& inside, size_t& lastOpen, int nq) {
    // 먼저 할당 없이 어긋남만 셈 (대부분의 문단은 여기서 끝남)
    if (nq < 3) return false;
    int seqBad = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        if (p[i] != '"') continue;
        int sd = straightSide(p, i);
        if (sd && sd != role[i]) seqBad++;
    }
    if (seqBad < 2) return false;
    std::vector<size_t> q;
    q.reserve(nq);
    for (size_t i = 0; i < p.size(); ++i) if (p[i] == '"') q.push_back(i);
    std::vector<int> side(q.size());
    for (size_t k = 0; k < q.size(); ++k) side[k] = straightSide(p, q[k]);
    // 따옴표마다 [밖, 안] 두 상태의 최소 어긋남. 할 수 있는 일: 열기·닫기·버리기(짝 없는 것으로)·다시 열기(앞에 연 것을 버리고 엶)
    const int kStray = 3;  // 버리는 값 (어긋남 1 = 2)
    size_t m = q.size();
    const int INF = 1 << 28;
    std::vector<std::array<int, 2>> cost(m + 1, {INF, INF});
    std::vector<std::array<signed char, 2>> act(m + 1, {-1, -1});  // 0 열기, 1 닫기, 2 버리기, 3 다시 열기
    std::vector<std::array<signed char, 2>> from(m + 1, {-1, -1});
    cost[0][startQ == 1 ? 1 : 0] = 0;
    for (size_t k = 0; k < m; ++k) {
        int sd = side[k];
        for (int st = 0; st < 2; ++st) {
            int c0 = cost[k][st];
            if (c0 >= INF) continue;
            auto relax = [&](int ns, int add, int a) {
                if (c0 + add < cost[k + 1][ns]) { cost[k + 1][ns] = c0 + add; act[k + 1][ns] = (signed char)a; from[k + 1][ns] = (signed char)st; }
            };
            if (st == 0) { relax(1, sd == 2 ? 2 : 0, 0); relax(0, kStray, 2); }
            else { relax(0, sd == 1 ? 2 : 0, 1); relax(1, kStray + (sd == 2 ? 2 : 0), 3); relax(1, kStray, 2); }
        }
    }
    int endSt = cost[m][0] <= cost[m][1] ? 0 : 1;
    // 원래 짝의 값 (끝 상태 그대로)과 비교해 뚜렷이 나을 때만
    int seqCost = seqBad * 2;
    if (cost[m][endSt] + 2 > seqCost) return false;
    std::vector<signed char> a(m);
    int stt = endSt;
    for (size_t k = m; k > 0; --k) { a[k - 1] = act[k][stt]; stt = from[k][stt]; }
    size_t open = SIZE_MAX;
    bool in = startQ == 1;
    for (size_t k = 0; k < m; ++k) {
        size_t i = q[k];
        switch (a[k]) {
            case 0: role[i] = 1; open = i; in = true; break;
            case 1: role[i] = 2; open = SIZE_MAX; in = false; break;
            case 2: role[i] = 0; break;
            case 3: if (open != SIZE_MAX) role[open] = 0; role[i] = 1; open = i; in = true; break;
        }
    }
    inside = in; lastOpen = open;
    return true;
}
// 시험용: 낱말 경계만 판정하는 소형 어휘 근거. 문장 전체를 교정하지 않음.
int repairLex(const S& w) {
    if (w.size() < 2 || w.size() > 8) return 0;
    uint64_t h = 14695981039346656037ULL;
    for (C c : w) { if (!isHangulSyl(c)) return 0; h = (h ^ uint64_t(c)) * 1099511628211ULL; }
    h &= ~uint64_t(3);
    // Exact same sorted table and hash comparison, indexed by top 16 bits.
    static const auto index=[]{
        std::array<size_t,65537> v{};
        size_t i=0;const size_t n=sizeof(kRepairLexicon)/sizeof(kRepairLexicon[0]);
        for(size_t b=0;b<65536;++b){while(i<n&&(kRepairLexicon[i]>>48)<b)++i;v[b]=i;}
        v[65536]=n;return v;
    }();
    const size_t b=size_t(h>>48);
    auto end=std::begin(kRepairLexicon)+index[b+1];
    auto p=std::lower_bound(std::begin(kRepairLexicon)+index[b],end,h);
    return p!=end && (*p & ~uint64_t(3))==h ? int(*p & 3) : 0;
}
S repairLast(const S& t) {
    size_t e=t.size(), a=e; while(a && isHangulSyl(t[a-1])) --a;
    return t.substr(a,e-a);
}
S repairFirst(const S& t) {
    size_t e=0; while(e<t.size() && isHangulSyl(t[e])) ++e;
    return t.substr(0,e);
}
bool repairStarts(std::u32string_view t, std::u32string_view p) { return !p.empty() && t.size()>=p.size() && t.compare(0,p.size(),p)==0; }
bool repairOneOf(std::u32string_view w, std::initializer_list<const C*> ws) {
    for(auto p:ws) if(w==p) return true;
    return false;
}
// 조사와 용언 어미는 독립 어절이 아니지만, 짧은 어절은 동음이의어도 많으므로
// 단독으로 충분한 근거가 아니면 사전/문맥 확인 뒤에만 사용.
bool repairParticle(const S& w) {
    return repairOneOf(w,{U"이",U"가",U"은",U"는",U"을",U"를",U"의",U"에",U"로",U"과",U"와",U"도",U"만",
      U"에서",U"에게",U"께서",U"으로",U"까지",U"부터",U"처럼",U"마다",U"라도",U"이라도",U"조차",U"마저",U"이나",U"나",U"밖에",U"이라면",U"이라고"});
}
bool repairEnding(const S& w) {
    if(w.empty() || repairParticle(w)) return true;
    for(const C* e:{U"았다",U"었다",U"였다",U"았",U"었",U"였",U"겠다",U"겠",U"는다",U"ㄴ다",U"다는",U"다고",U"다며",U"다니",U"다",U"도록",U"더라",U"더니",U"더라도",U"면서",U"으며",U"으면",U"지만",U"지",U"려고",U"려",U"니까",U"습니다",U"습니까",U"네요",U"어요",U"아요",U"요",U"이다",U"이었다",U"이었",U"이지",U"이지만",U"이고",U"인",U"이라",U"하다",U"하",U"한",U"할",U"했",U"해",U"한다",U"되",U"된",U"됐",U"된다",U"스런",U"스러운",U"스럽",U"스러",U"기",U"고",U"며",U"면",U"니",U"서",U"어",U"아",U"여",U"게"}) {
        if(repairStarts(w,e)) return true;
    }
    return false;
}
struct TidyMemo {
    std::array<std::unordered_map<S,int>,9> words;
};
static thread_local TidyMemo* activeTidyMemo=nullptr;
struct TidyMemoScope {
    TidyMemo memo;
    TidyMemo* previous;
    TidyMemoScope():previous(activeTidyMemo){if(!previous)activeTidyMemo=&memo;}
    ~TidyMemoScope(){activeTidyMemo=previous;}
};
template<class F> auto memoWord(size_t i,const S& w,F evaluate)->decltype(evaluate()){
    using R=decltype(evaluate());
    if(!activeTidyMemo||w.size()>20)return evaluate();
    auto& cache=activeTidyMemo->words[i];
    auto found=cache.find(w);
    if(found!=cache.end())return R(found->second);
    R value=evaluate();
    if(cache.size()<32768)cache.emplace(w,int(value));
    return value;
}
bool repairIndependent(const S& w) {
    return memoWord(0,w,[&](){
    if(w.empty()) return false;
    if(repairOneOf(w,{U"날",U"말",U"집",U"꽃",U"길",U"달",U"밤",U"눈",U"손",U"물",U"산",U"일",U"해",U"몸",U"기",U"차",U"방",U"책",U"옷",U"밥",U"돈",U"땅",U"불",U"별",U"꿈",U"힘",U"발",U"문",U"글",U"곳",U"뒤",U"앞",U"때",U"것",U"뿐",U"중",U"수",U"새",U"돌",U"칼",U"콩",U"풀",U"숲"})) return true;
    if(repairLex(w)) return true;
    for(size_t k=2;k<w.size() && k<=8;++k)
        if(repairLex(w.substr(0,k)) && repairEnding(w.substr(k))) return true;
    return false;

    });
}
bool repairConnective(const S& w) {
    return repairOneOf(w,{U"그리고",U"그리곤",U"그러나",U"그런데",U"그러자",U"그러면",U"그러므로",
        U"그렇지만",U"그럼에도",U"하지만",U"따라서",U"더구나",U"게다가",U"그리하여",U"만큼",U"만큼의"});
}
// cross-boundary 어휘 근거: 어간이 실제로 경계를 넘고 나머지가 조사/어미인 경우.
// "할 수 / 없다", "갈 수 / 있는": 의존 명사 '수'와 있다·없다는 늘 띄어 씀
bool repairCanSpace(const S& l,const S& r) { return l.size()==1&&l[0]==U'수'&&!r.empty()&&(r[0]==U'없'||r[0]==U'있'); }
bool repairLexicalCross(const S& l,const S& r) {
    if(repairCanSpace(l,r)) return false;
    if(l.empty()||r.empty()||l.size()+r.size()>20) return false;
    S w=l+r; if(repairConnective(w)) return true;
    if(repairIndependent(l)&&repairIndependent(r)) return false;
    for(size_t k=l.size()+1;k<=w.size()&&k<=8;++k) {
        S root=w.substr(0,k), tail=w.substr(k);
        if(!repairEnding(tail)) continue;
        if(repairLex(root)) return true;
        // 활용시 받침 ㄴ/ㄹ/ㅁ/ㅆ이 생긴 어간의 사전형 (나타난+다는).
        C c=root.back(); int j=int(c-0xAC00)%28;
        if(j==4||j==8||j==16||j==20) {
            root.back()-=j; if(repairLex(root)&2) return true;
        }
    }
    return false;
}
// 엄격한 어형 근거: 어간/명사에 정확한 조사·어미가 붙은 경우만 확인한다.
// 기존 느슨한 어휘 판정은 남겨 두고, 새 보조 판정은 복원 경계에서만 사용한다.
bool repairNominalTail(const S& s) {
    return memoWord(1,s,[&](){
    return repairParticle(s) || repairOneOf(s,{U"에서는",U"에서도",U"에서부터",U"에게는",U"에게도",U"으로는",U"으로도",
        U"로는",U"로도",U"까지는",U"까지도",U"부터는",U"부터도",U"만은",U"만도",U"에는",U"에도",U"와는",U"과는",
        U"들은",U"들이",U"들을",U"들의",U"들도",U"들에게",U"들",U"님",U"님은",U"님이",U"님을",U"님의",U"님께",
        U"이라는",U"라는",U"이라고",U"라고",U"이라며",U"라며",U"이라도",U"라도",U"이라서",U"라서"});

    });
}
bool repairVerbTail(const S& s) {
    return memoWord(2,s,[&](){
    return repairOneOf(s,{U"다",U"고",U"며",U"면",U"니",U"자",U"지",U"게",U"기",U"기를",U"기도",U"기만",U"기에",U"기는",
        U"지만",U"지요",U"죠",U"지자",U"지며",U"지고",U"지면",U"지면서",U"지기",U"지도록",
        U"면서",U"으며",U"으면서",U"으면",U"으니",U"니까",U"으니까",U"려고",U"으려고",U"도록",U"더니",U"더라도",
        U"다가",U"거나",U"거든",U"는데",U"은데",U"는다",U"는지",U"는",U"던",U"던가",U"던데",U"던지",
        U"아",U"어",U"여",U"아서",U"어서",U"여서",U"서",U"서는",U"서도",U"아도",U"어도",U"여도",
        U"아요",U"어요",U"여요",U"네요",U"군요",U"습니다",U"습니까",U"니다",U"십니다",U"세요",U"으세요",
        U"았다",U"었다",U"였다",U"았어",U"었어",U"였어",U"았고",U"었고",U"였고",U"았지만",U"었지만",U"였지만",
        U"았으며",U"었으며",U"였으며",U"았던",U"었던",U"였던",U"았는지",U"었는지",U"였는지",U"았다고",U"었다고",U"였다고",
        U"겠다",U"겠다고",U"겠지",U"겠습니다",U"다는",U"다고",U"다며",U"다니",U"다던",U"듯",U"을까",U"을지",U"으실"});

    });
}
// 활용된 받침과 음절 축약을 제한적으로 되짚음. 사전에 있는 용언 어간만 근거로 인정.
bool repairVerbStem(const S& s) {
    return memoWord(3,s,[&](){
    if(s.empty()) return false;
    if(repairLex(s)&2) return true;
    if(s.size()<2 || s.size()>8) return false;
    C c=s.back();
    if(!isHangulSyl(c)) return false;
    int j=int(c-0xAC00)%28, v=(int(c-0xAC00)/28)%21;
    S root=s;
    if(j==4||j==8||j==16||j==20) {
        root.back()=c-j;
        if(repairLex(root)&2) return true;
    }
    // ㅏ/ㅓ/ㅐ/ㅕ/ㅘ/ㅝ/ㅙ/ㅚ/ㅟ → 다단계 추측 없이 실제 사전 어간만 확인.
    if(j==0||j==20) {
        int from=-1;
        if(v==9) from=8; // ㅘ → ㅗ
        if(v==14) from=13; // ㅝ → ㅜ
        if(v==6) from=20; // ㅕ → ㅣ
        if(v==10) from=11; // ㅙ → ㅚ
        if(from>=0) {
            root.back()=c-j+(from-v)*28;
            if(repairLex(root)&2) return true;
        }
    }
    return false;

    });
}
// 0: 근거 없음, 1: 명사 계열(조사가 붙은 형태 포함), 2: 용언 활용형.
int repairWordShape(const S& w) {
    return memoWord(4,w,[&](){
    if(w.empty()||w.size()>20) return 0;
    int result=repairLex(w)&1;
    for(size_t k=2;k<=w.size() && k<=10;++k) {
        S root=w.substr(0,k), tail=w.substr(k);
        if(tail.empty()) continue; // 어간 자체는 독립 어절로 보지 않음.
        if((repairLex(root)&1) && repairNominalTail(tail)) result|=1;
        if(repairVerbStem(root)&&repairVerbTail(tail)) result|=2;
        // 명사 + 하다/되다 계열 접사, 합성 용언의 흔한 활용.
        if((repairLex(root)&1) && repairOneOf(tail,{U"하다",U"한다",U"했다",U"하고",U"하는",U"하며",U"하여",U"하면",
            U"하지만",U"한",U"할",U"함",U"하게",U"하기",U"하기도",U"해야",U"하자",U"하였다",U"하던",U"하려고",
            U"되다",U"됐다",U"된",U"될",U"되어",U"되고",U"되는",U"되며",U"되면",U"되었다",U"되지"})) result|=2;
    }
    return result;

    });
}
// 사전은 두 음절 이상을 담으므로 한 음절 명사·대명사 및 용언도 독립 어절
// 후보로 보호한다. 붙일 근거로 쓰지 않고 오접합을 막는 용도로만 사용.
bool repairStandaloneShape(const S& w) {
    return memoWord(5,w,[&](){
    if(w.empty()) return false;
    if(repairWordShape(w)) return true;
    S root(1,w[0]), tail=w.substr(1);
    bool nominal=repairIndependent(root) || repairOneOf(root,{U"나",U"너",U"저",U"그",U"이",U"소",U"개",U"새",U"쪽",
        U"분",U"약",U"점",U"빛",U"향",U"꽃",U"반",U"종",U"장",U"원",U"시",U"년",U"월",U"층",U"선",U"차",U"군",
        U"양",U"형",U"왕",U"성",U"곁",U"틈",U"결",U"줄",U"막",U"음",U"뜻",U"살",U"숲",U"섬",U"돌"});
    if(nominal && (tail.empty()||repairNominalTail(tail))) return true;
    bool verb=repairOneOf(root,{U"가",U"오",U"하",U"보",U"주",U"되",U"살",U"먹",U"읽",U"쓰",U"걷",U"듣",U"놓",U"받",
        U"알",U"울",U"웃",U"열",U"닫",U"서",U"타",U"자",U"쉬",U"피",U"믿",U"앉",U"뛰",U"입",U"벗",U"찾",U"묻",
        U"잊",U"넘",U"막",U"잡",U"들",U"차",U"켜",U"끌",U"쌓",U"닦",U"씻",U"쏘",U"박",U"얻",U"갖",U"꺾",
        U"붙",U"찍",U"눕",U"내",U"쥐",U"나"});
    return verb && !tail.empty() && repairVerbTail(tail);

    });
}
bool repairStrictCross(const S& l,const S& r) {
    if(repairCanSpace(l,r)) return false;
    if(l.empty()||r.empty()||l.size()+r.size()>20) return false;
    S w=l+r;
    if(!repairWordShape(w)) return false;
    // 서로 독립적인 두 어절은 붙이지 않음. 한 음절의 흔한 명사도 보호.
    bool li=repairStandaloneShape(l);
    bool ri=repairStandaloneShape(r);
    if(li&&ri) return false;
    // 완성된 독립 어절 + 애매한 한 음절(만/도/자 등)의 오탐은 피한다.
    if(li && r.size()==1 && !repairParticle(r) && !(repairVerbStem(l)&&repairVerbTail(r))) return false;
    // 기존 독립 어절로 볼 수 있는 쪽이 두 글자 이상인 경우, 정확한 어형 근거도 요구함.
    if(ri && l.size()==1 && repairIndependent(l)) return false;
    return true;
}
bool repairBoundEnding(const S& l,const S& r,bool fragment,bool prose) {
    if(repairCanSpace(l,r)) return false;
    if(l.empty()||r.empty()) return false;
    C last=l.back(); int jong=int(last-0xAC00)%28;
    // ㅆ/ㄴ 등의 활용형과 분리된 종결·연결 어미.
    if(jong==20 && repairOneOf(r,{U"다",U"고",U"지만",U"으며",U"으면",U"던",U"기",U"기에",U"는데",U"다며",U"다고"})) return true;
    if(repairOneOf(r,{U"았다",U"었다",U"였다",U"았던",U"었던",U"였던",U"었기",U"았기",U"였기",U"었으며",U"았으며",U"였으며",U"겠습니다",U"습니다",U"습니까"})) return fragment||prose;
    if(repairOneOf(r,{U"이었다",U"이었고",U"이었지만",U"이지",U"이라도",U"이라고",U"이라며",U"이라면"}) && (fragment||prose)) return true;
    if(repairParticle(r) && l.size()>=2 && (prose||fragment)) {
        if(r==U"은"||r==U"이"||r==U"을"||r==U"과") return jong!=0;
        if(r==U"는"||r==U"가"||r==U"를"||r==U"와") return jong==0;
        return r!=U"나" && r!=U"만";
    }
    if((r==U"서"||r==U"도") && repairOneOf(S(1,last),{U"아",U"어",U"여",U"해"}) && (fragment||prose)) return true;
    if(r==U"지" && (repairLex(l)&2) && (fragment||prose)) return true;
    if(l.size()>=2 && repairLex(l) && repairOneOf(r,{U"한다",U"했다",U"하다",U"하고",U"하는",U"하며",U"하였다"}) && (fragment||prose)) return true;
    if(l.size()==1 && repairOneOf(l,{U"주",U"하",U"보",U"가",U"오",U"되",U"쓰",U"타",U"서",U"자",U"알",U"받",U"먹"}) &&
       repairOneOf(r,{U"어",U"아",U"고",U"기",U"며",U"면",U"니",U"지",U"였다"})) return fragment;
    return false;
}

TM fixSpacing(const TM& in, int& fixes, bool& letterSpaced, int startQ = 0, bool preserveWide = false, bool repairWide = false) {
    const S& t0 = in.t;
    size_t n0 = t0.size();
    // 1) 전각 공백·탭 -> 공백, 자간 띄운 글 복원, 연속 공백 1칸
    TM a; a.t.reserve(n0); a.m.reserve(n0);
    bool ls = detectLetterSpaced(t0);
    {   // 글자 사이를 크게 벌린 짧은 제목 한 줄: "경       고" "머  리  말" -> "경고" "머리말"
        int tokens = 0; bool ok = true, anyGap = false;
        for (size_t i = 0; i < n0 && ok;) {
            if (isSpaceLike(t0[i])) { ++i; continue; }
            if (!isHangulSyl(t0[i]) || (i + 1 < n0 && !isSpaceLike(t0[i + 1]))) { ok = false; break; }
            tokens++;
            size_t j = i + 1; while (j < n0 && isSpaceLike(t0[j])) ++j;
            if (j < n0) { if (j - (i + 1) < 2 && t0[i + 1] != 0x3000) ok = false; anyGap = true; }
            i = j;
        }
        if (ok && anyGap && tokens >= 2 && tokens <= 6) {
            TM r;
            for (size_t i = 0; i < n0; ++i) if (!isSpaceLike(t0[i])) r.add(t0[i], in.m[i]);
            fixes++;
            return r;
        }
    }
    if (ls) letterSpaced = true;
    for (size_t i = 0; i < n0;) {
        if (isSpaceLike(t0[i])) {
            size_t j = i;
            while (j < n0 && isSpaceLike(t0[j])) ++j;
            size_t run = j - i;
            if (ls && run == 1 && i > 0 && j < n0) { fixes++; i = j; continue; }  // 글자 사이 한 칸은 없앰
            if (!ls && run >= 4 && i > 0 && j < n0) {
                if (preserveWide && (isTermChar(t0[i-1]) || isCloseQuote(t0[i-1]))) {
                    for (size_t k=i;k<j;++k) a.add(t0[k],in.m[k]);
                    i=j; continue;
                }
                if (repairWide && isHangulSyl(t0[i-1]) && isHangulSyl(t0[j])) {
                    size_t u=i,v=j; while(u&&isHangulSyl(t0[u-1])&&i-u<21)--u; while(v<n0&&isHangulSyl(t0[v])&&v-j<21)++v;
                    S l=t0.substr(u,i-u), r=t0.substr(j,v-j);
                    if (repairLexicalCross(l,r) || repairBoundEnding(l,r,true,true) || repairStrictCross(l,r)) {
                        fixes++; i=j; continue;
                    }
                }
            }
            if (run > 1 || t0[i] != ' ') fixes++;
            if (!a.t.empty()) a.add(U' ', in.m[i]);
            i = j;
            continue;
        }
        a.add(t0[i], in.m[i]);
        ++i;
    }
    while (!a.t.empty() && a.t.back() == ' ') { a.t.pop_back(); a.m.pop_back(); }
    // 2) ". . ." -> "..."
    {
        TM b; b.t.reserve(a.t.size()); b.m.reserve(a.m.size());
        for (size_t i = 0; i < a.t.size(); ++i) {
            if (a.t[i] == '.' && i + 4 < a.t.size() + 0 && a.t[i + 1] == ' ' && a.t[i + 2] == '.' && a.t[i + 3] == ' ' && a.t[i + 4] == '.') {
                size_t j = i;
                while (j + 2 < a.t.size() && a.t[j + 1] == ' ' && a.t[j + 2] == '.') { b.add(U'.', a.m[j]); j += 2; fixes++; }
                b.add(U'.', a.m[j]);
                i = j;
                continue;
            }
            b.add(a.t[i], a.m[i]);
        }
        a = std::move(b);
    }
    // 3) 따옴표 짝 (곧은 따옴표는 짝이 맞을 때만)
    const S& t = a.t;
    size_t n = t.size();
    int dq = 0;
    for (C c : t) if (c == '"') dq++;
    // 앞 문단에서 이어진 대사면 첫 따옴표가 닫는 것. 끝에서 열린 채 남는 것(다음 문단으로 이어지는 대사)도 허용
    bool dqOK = dq % 2 == 0 || startQ == 1;
    std::vector<char> dqOpen(n, 0);
    std::vector<char> dqRole;  // 짝을 다시 맞춘 경우: 1 여는 것, 2 닫는 것, 0 짝 없는 것 (비어 있으면 차례대로)
    { bool open = startQ != 1; size_t last = SIZE_MAX;
      for (size_t i = 0; i < n; ++i) if (t[i] == '"') { dqOpen[i] = open; open = !open; last = i; }
      if (!dqOK && last != SIZE_MAX && dqOpen[last] && n - last <= kMaxOpenTail) dqOK = true;
      // 따옴표 하나가 빠지거나 남은 문단: 문장 나누기와 같은 방식으로 짝을 다시 맞춤 (encloseRoles 참고)
      if (dq >= 3) {
          std::vector<char> rl(n, 0);
          for (size_t i = 0; i < n; ++i) if (t[i] == '"') rl[i] = dqOpen[i] ? 1 : 2;
          bool ins = false; size_t lo = SIZE_MAX;
          if (straightResync(t, startQ, rl, ins, lo, dq)) { dqRole.swap(rl); dqOK = true; }
      } }
    // 원문 문단 유지: 앞 문단에서 시작한 대사를 여기서 닫더라도 문단은 합치지 않는다.
    // 닫는 곧은 따옴표가 문장 맨 끝에 하나만 있으면 여는 것으로 잘못 보아 공백을 삽입하지 않음.
    if (preserveWide && repairWide && startQ == 0 && dq == 1 && n >= 3 && t.back() == '"' &&
        straightSide(t, n-1) == 2 && isTermChar(t[n-2])) {
        dqOpen[n-1]=0; dqOK=true;
    }
    bool dePara = false;  // 독일식 „…“ 글: “ 가 닫는 따옴표 (한글·한자 없는 글에서만)
    {
        bool hg = false, de = false;
        for (C c : t) { if (isHangul(c) || isKanaHan(c)) { hg = true; break; } if (c == 0x201E) de = true; }
        dePara = de && !hg;
    }
    auto isOpenQ = [&](size_t i) {
        C c = t[i];
        if (c == '"') return dqRole.empty() ? dqOK && dqOpen[i] : dqRole[i] == 1;
        if (c == 0x201C && dePara) return false;
        return c == 0x201E || c == 0x201C || c == 0x2018 || c == 0x300C || c == 0x300E || c == '(' || c == '[' || c == 0x3010;
    };
    auto isCloseQ = [&](size_t i) {
        C c = t[i];
        if (c == '"') return dqRole.empty() ? dqOK && !dqOpen[i] : dqRole[i] == 2;
        if (c == 0x201C && dePara) return true;
        return c == 0x201D || c == 0x300D || c == 0x300F || c == ')' || c == ']' || c == 0x3011;
    };
    auto isWordCh = [](C c) { return isLetterDigit(c); };
    // 프랑스어 글은 ! ? ; : 앞을 띄우는 게 맞춤법이므로 그대로 둠 (한글 없는 글에서 « » 나 프랑스어 글자가 보일 때)
    bool frPara = false;
    {
        bool hg = false, fr = false;
        for (C c : t) { if (isHangul(c) || isKanaHan(c)) { hg = true; break; } if (c == 0xAB || c == 0xBB || c == 0xE9 || c == 0xE8 || c == 0xEA || c == 0xE0 || c == 0xE7 || c == 0xF9) fr = true; }
        frPara = !hg; (void)fr;
    }
    // 4) 문장부호 주변
    TM r; r.t.reserve(n + n / 20); r.m.reserve(n + n / 20);
    for (size_t i = 0; i < n; ++i) {
        C c = t[i];
        if (c == ' ') {
            C prev = r.t.empty() ? 0 : r.t.back();
            size_t pi = i - 1;  // 원래 앞 글자 위치
            C next = i + 1 < n ? t[i + 1] : 0;
            // 문장부호 앞의 공백: "했다 ." "왜 ?" "그래 ," -> 붙임 (말줄임표 "그리고 ..."는 둠)
            bool nextPunct = (next == '.' || next == ',' || next == '!' || next == '?' || next == ';' || next == 0xFF0C || next == 0x3001);
            if (frPara && (next == '!' || next == '?' || next == ';')) nextPunct = false;
            if (nextPunct && prev && (isWordCh(prev) || isCloseQuote(prev)) && !(next == '.' && i + 2 < n && t[i + 2] == '.')) { fixes++; continue; }
            // 문장 끝 말줄임표 앞 공백: "없었다 ..." "그래 …" (뒤가 끝이거나 공백일 때만)
            if ((next == '.' || next == 0x2026) && prev && isEndingSyl(prev)) {
                size_t j = i + 1; while (j < n && (t[j] == '.' || t[j] == 0x2026)) ++j;
                bool ell = (next == 0x2026) || j - (i + 1) >= 2;
                if (ell && (j >= n || t[j] == ' ' || isCloseQ(j))) { fixes++; continue; }
            }
            // 여는 따옴표/괄호 바로 뒤, 닫는 따옴표/괄호 바로 앞의 공백
            if (i > 0 && isOpenQ(pi)) { fixes++; continue; }
            if (i + 1 < n && isCloseQ(i + 1)) {
                // 글 속 인용의 문장부호 뒤 공백은 둠: 모든 글에서 "~다. " 뒤마다 (대사 "그래. " 는 붙임)
                bool keep = false;
                if (prev == '.') {
                    size_t o = i;
                    while (o > 0 && !isOpenQ(o - 1)) --o;
                    if (o > 0) {
                        size_t k = o - 1;
                        while (k > 0 && t[k - 1] == ' ') --k;
                        keep = k > 0 && !isTermChar(t[k - 1]) && !isCloseQuote(t[k - 1]);
                    }
                }
                if (!keep) { fixes++; continue; }
            }
            r.add(c, a.m[i]);
            continue;
        }
        r.add(c, a.m[i]);
        C prev = r.t.size() >= 2 ? r.t[r.t.size() - 2] : 0;  // 고친 뒤 기준의 앞 글자 ("했다 .그" -> "했다.그")
        C next = i + 1 < n ? t[i + 1] : 0;
        if (!next || next == ' ') continue;
        // 말줄임표 뒤 공백 누락: "않았다……그저" (말줄임표 앞이 문장 끝 어미일 때만)
        if ((c == '.' || c == 0x2026 || c == 0x2025) && isHangulSyl(next)) {
            size_t b = i + 1; int cnt = 0;
            while (b > 0 && (t[b - 1] == '.' || t[b - 1] == 0x2026 || t[b - 1] == 0x2025)) { --b; cnt += (t[b] == '.') ? 1 : 2; }
            if (cnt >= 2 && b > 0 && isEndingSyl(t[b - 1])) { r.add(U' ', a.m[i + 1]); fixes++; continue; }
        }
        // 쉼표 뒤 공백 누락: "그러나,그는" (숫자 1,000은 제외)
        if ((c == ',' || c == 0xFF0C) && prev && !isDigit(prev) && (isHangulSyl(next) || isAsciiAlpha(next)) && (isHangul(prev) || isAsciiAlpha(prev) || isCloseQuote(prev))) {
            r.add(U' ', a.m[i + 1]); fixes++; continue;
        }
        // 문장 끝 뒤 공백 누락: "했다.그는" "뭐?그래" (. 는 한글 어미 뒤만)
        if ((c == '.' || c == '!' || c == '?') && isHangulSyl(prev) && (c != '.' || isEndingSyl(prev))) {
            bool nextOpenCurly = next == 0x201C || next == 0x300C || next == 0x300E;
            if (isHangulSyl(next) || nextOpenCurly || (next == '"' && (dqRole.empty() ? dqOK && dqOpen[i + 1] : dqRole[i + 1] == 1))) { r.add(U' ', a.m[i + 1]); fixes++; continue; }
        }
    }
    while (!r.t.empty() && r.t.back() == ' ') { r.t.pop_back(); r.m.pop_back(); }
    return r;
}

// 끝의 공백 제거 (보이지 않는 글자는 남기고 그 앞뒤 공백만 지움)
void trimTailWS(TM& p) {
    size_t k = p.t.size();
    while (k > 0 && (isWS(p.t[k - 1]) || isInvisible(p.t[k - 1]))) --k;
    TM r = p.sub(0, k);
    for (size_t i = k; i < p.t.size(); ++i) if (isInvisible(p.t[i])) r.add(p.t[i], p.m[i]);
    p = r;
}
// 보이는 글자만 모은 글 + 원래 위치
void visProject(const S& t, S& v, std::vector<size_t>& idx) {
    v.clear(); idx.clear();
    for (size_t i = 0; i < t.size(); ++i) if (!isInvisible(t[i])) { v += t[i]; idx.push_back(i); }
}
// 한 줄로 이어진 글에서 "문장 끝 + 두 칸 이상 공백"이 문단 구분 역할을 하는 경우 나눔
// (모든 문장 뒤에 두 칸을 치는 습관이면 문단 구분이 아니므로 나누지 않음)
std::vector<TM> splitWideGaps(const TM& x, int& count) {
    std::vector<TM> out;
    S t; std::vector<size_t> idx;
    visProject(x.t, t, idx);  // 판단은 보이는 글자로
    size_t n = t.size();
    std::vector<size_t> cuts;  // 다음 문단 시작 위치
    int wide = 0, single = 0;
    for (size_t i = 0; i + 1 < n; ++i) {
        C c = t[i];
        if (!(isTermChar(c) || isCloseQuote(c))) continue;
        if (!isSpaceLike(t[i + 1])) continue;
        if (i + 1 < n && (isTermChar(t[i + 1]))) continue;
        size_t j = i + 1;
        bool full = false;
        while (j < n && isSpaceLike(t[j])) { if (t[j] == 0x3000) full = true; ++j; }
        if (j >= n) break;
        if (j - (i + 1) >= 2 || full) { wide++; cuts.push_back(j); } else single++;
    }
    if (wide < 2 || wide * 10 > (wide + single) * 6) { out.push_back(x); return out; }
    size_t start = 0;
    for (size_t c : cuts) { size_t oc = idx[c]; out.push_back(x.sub(start, oc - start)); start = oc; }
    out.push_back(x.sub(start, x.t.size() - start));
    count += (int)cuts.size();
    for (auto& p : out) trimTailWS(p);  // 끝 공백 정리
    return out;
}

// 쪽 번호 줄: "- 12 -", "12 / 300", "Page 12", "p.12", "[12]", "12쪽", 또는 숫자만
bool isPageNumLine(const S& t, bool& pureDigits) {
    pureDigits = false;
    if (t.empty() || t.size() > 20) return false;
    size_t i = 0, n = t.size();
    auto skipSp = [&]() { while (i < n && (t[i] == ' ' || t[i] == 0x3000)) ++i; };
    bool deco = false;
    skipSp();
    while (i < n && (t[i] == '-' || t[i] == 0x2013 || t[i] == 0x2014 || t[i] == '[' || t[i] == '(' || t[i] == '<' || t[i] == '=')) { ++i; deco = true; }
    skipSp();
    S low;
    for (size_t k = i; k < n; ++k) { C c = t[k]; if (c >= 'A' && c <= 'Z') c += 32; low += c; }
    size_t k = 0;
    if (low.compare(0, 4, U"page") == 0) { k = 4; deco = true; }
    else if (low.compare(0, 2, U"p.") == 0) { k = 2; deco = true; }
    i += k;
    skipSp();
    size_t d0 = i;
    while (i < n && isDigit(t[i])) ++i;
    size_t nd = i - d0;
    if (nd == 0 || nd > 4) return false;
    skipSp();
    if (i < n && t[i] == '/') {  // 12 / 300
        ++i; skipSp();
        size_t e0 = i;
        while (i < n && isDigit(t[i])) ++i;
        if (i == e0) return false;
        deco = true;
        skipSp();
    }
    if (i < n && (t[i] == 0xCABD /*쪽*/ || t[i] == 0xD398 /*페*/)) {
        deco = true;
        while (i < n && isHangulSyl(t[i])) ++i;
        skipSp();
    }
    while (i < n && (t[i] == '-' || t[i] == 0x2013 || t[i] == 0x2014 || t[i] == ']' || t[i] == ')' || t[i] == '>' || t[i] == '=')) { ++i; deco = true; }
    skipSp();
    if (i != n) return false;
    pureDigits = !deco;
    return true;
}

// HTML 찌꺼기: 알려진 개체/태그만 처리. 반환: 소비한 글자 수(0 = 해당 없음), 대체 글자(0 = 없음), newline = 줄바꿈 태그
size_t matchHtml(const S& in, size_t i, C& repl, bool& newline) {
    repl = 0; newline = false;
    size_t n = in.size();
    if (in[i] == '&') {
        struct E { const char32_t* name; C ch; };
        static const E ents[] = {{U"&nbsp;", ' '}, {U"&quot;", '"'}, {U"&amp;", '&'}, {U"&lt;", '<'}, {U"&gt;", '>'},
                                 {U"&apos;", '\''}, {U"&#39;", '\''}, {U"&hellip;", 0x2026}, {U"&middot;", 0xB7},
                                 {U"&lsquo;", 0x2018}, {U"&rsquo;", 0x2019}, {U"&ldquo;", 0x201C}, {U"&rdquo;", 0x201D},
                                 {U"&ndash;", 0x2013}, {U"&mdash;", 0x2014}, {nullptr, 0}};
        for (int k = 0; ents[k].name; ++k) if (startsWith(in, i, ents[k].name)) { repl = ents[k].ch; return std::char_traits<char32_t>::length(ents[k].name); }
        if (i + 3 < n && in[i + 1] == '#') {  // &#12345; / &#x1F600;
            size_t j = i + 2; bool hex = false; unsigned long v = 0;
            if (j < n && (in[j] == 'x' || in[j] == 'X')) { hex = true; ++j; }
            size_t d0 = j;
            while (j < n && j - d0 < 7) {
                C c = in[j];
                if (c >= '0' && c <= '9') v = v * (hex ? 16 : 10) + (c - '0');
                else if (hex && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) v = v * 16 + ((c | 0x20) - 'a' + 10);
                else break;
                ++j;
            }
            if (j > d0 && j < n && in[j] == ';' && v > 0 && v < 0x110000) { repl = (C)v; return j + 1 - i; }
        }
        return 0;
    }
    if (in[i] == '<') {
        size_t j = i + 1;
        if (j < n && in[j] == '/') ++j;
        size_t t0 = j;
        while (j < n && j - t0 < 8 && isAsciiAlpha(in[j])) ++j;
        if (j == t0) return 0;
        S name;
        for (size_t k = t0; k < j; ++k) name += (C)(in[k] | 0x20);
        static const char32_t* tags[] = {U"br", U"p", U"div", U"span", U"b", U"i", U"u", U"strong", U"em", U"font", U"hr", nullptr};
        bool known = false;
        for (int k = 0; tags[k]; ++k) if (name == tags[k]) { known = true; break; }
        if (!known) return 0;
        if (j < n && !(in[j] == '>' || in[j] == ' ' || in[j] == '/')) return 0;
        size_t e = j;
        while (e < n && e - j < 300 && in[e] != '>' && in[e] != '\n' && in[e] != '<') ++e;
        if (e >= n || in[e] != '>') return 0;
        newline = name == U"br" || name == U"p" || name == U"div" || name == U"hr";
        return e + 1 - i;
    }
    return 0;
}

// 지우는 줄에 들어 있던 보이지 않는 글자는 원문 보존을 위해 남은 줄로 옮김: 앞 줄 끝, 없으면 대기
template <class LineT>
void keepInvisible(const LineT& dead, std::vector<LineT>& kept, S& pend, std::vector<int>& pendM) {
    for (size_t k = 0; k < dead.t.size(); ++k) {
        if (!isInvisible(dead.t[k])) continue;
        if (!kept.empty()) { kept.back().t += dead.t[k]; kept.back().m.push_back(dead.m[k]); }
        else { pend += dead.t[k]; pendM.push_back(dead.m[k]); }
    }
}
S visText(std::u32string_view t) { auto p=std::find_if(t.begin(),t.end(),isInvisible); if(p==t.end())return S(t); S r(t.begin(),p);r.reserve(t.size());for(;p!=t.end();++p)if(!isInvisible(*p))r+=*p;return r; }

template <class LineT>
void takePending(LineT& L, S& pend, std::vector<int>& pendM) {
    if (pend.empty()) return;
    L.t.insert(0, pend);
    L.m.insert(L.m.begin(), pendM.begin(), pendM.end());
    pend.clear(); pendM.clear();
}

bool isHan(C c) { return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0xF900 && c <= 0xFAFF); }

// 따옴표·말줄임표·한자·전각 정리 (문단 단위)
TM charStyle(const TM& in, const TidyOptions& opt, int& fixes) {
    const S& t = in.t;
    size_t n = t.size();
    TM r; r.t.reserve(n); r.m.reserve(n);
    // 곧은/둥근 큰따옴표 짝
    int dq = 0, lc = 0, rc = 0;
    for (C c : t) { if (c == '"') dq++; else if (c == 0x201C) lc++; else if (c == 0x201D) rc++; }
    bool dqOK = dq % 2 == 0;
    bool openNext = true;
    for (size_t i = 0; i < n; ++i) {
        C c = t[i];
        int pos = in.m[i];
        // 괄호 속 한자
        if (opt.stripHanja && (c == '(' || c == 0xFF08)) {
            size_t j = i + 1; bool allHan = true;
            while (j < n && t[j] != ')' && t[j] != 0xFF09 && j - i <= 20) { if (!isHan(t[j]) && t[j] != ' ' && t[j] != 0xB7 && t[j] != ',') allHan = false; ++j; }
            if (j < n && j > i + 1 && allHan && (t[j] == ')' || t[j] == 0xFF09)) {
                // 앞이 한자 단어면 "學校(학교)" 꼴이 아니므로 그냥 괄호째 지움
                fixes++;
                i = j;
                continue;
            }
        }
        if (opt.stripHanja && isHan(c)) {
            // 學校(학교) -> 학교 : 한자 덩어리 뒤에 괄호 속 한글
            size_t j = i; while (j < n && isHan(t[j])) ++j;
            if (j < n && (t[j] == '(' || t[j] == 0xFF08)) {
                size_t k = j + 1; bool allHg = true;
                while (k < n && t[k] != ')' && t[k] != 0xFF09 && k - j <= 20) { if (!isHangul(t[k]) && t[k] != ' ') allHg = false; ++k; }
                if (k < n && k > j + 1 && allHg) {
                    for (size_t q = j + 1; q < k; ++q) r.add(t[q], in.m[q]);
                    fixes++;
                    i = k;
                    continue;
                }
            }
        }
        // 말줄임표
        if (opt.ellipsisMode && (c == '.' || c == 0x2026 || c == 0x2025 || c == 0x3002)) {
            size_t j = i; int dots = 0, ell = 0, other = 0;
            while (j < n && (t[j] == '.' || t[j] == 0x2026 || t[j] == 0x2025 || t[j] == 0x3002)) {
                if (t[j] == '.') dots++; else if (t[j] == 0x3002) other++; else ell++;
                ++j;
            }
            bool isEll = ell > 0 || dots >= 2 || other >= 2;
            if (isEll) {
                const char32_t* want = opt.ellipsisMode == 1 ? U"…" : opt.ellipsisMode == 2 ? U"……" : U"...";
                S old = t.substr(i, j - i);
                if (old != want) fixes++;
                for (const char32_t* w = want; *w; ++w) r.add(*w, pos);
                i = j - 1;
                continue;
            }
        }
        // 전각 -> 반각
        if (opt.fullToHalf && c >= 0xFF01 && c <= 0xFF5E) {
            r.add(c - 0xFEE0, pos); fixes++; continue;
        }
        // 따옴표: 1 둥근 “ ” ‘ ’, 2 곧은 " ', 3 낫표 「 」 『 』, 4 꺾쇠 « » ‹ › (v2.5.8: 3·4 추가, 모든 방식이 다른 모양 따옴표도 맞춤)
        if (opt.quoteMode == 2) {
            if (c == 0x201C || c == 0x201D || c == 0x201E || c == 0x00AB || c == 0x00BB || c == 0x300C || c == 0x300D) { r.add(U'"', pos); fixes++; continue; }
            if (c == 0x2018 || c == 0x2019 || c == 0x201A || c == 0x300E || c == 0x300F || c == 0x2039 || c == 0x203A) {
                C p = i > 0 ? t[i - 1] : 0, nx = i + 1 < n ? t[i + 1] : 0;
                r.add(U'\'', pos); if (!(c == 0x2019 && isLetterDigit(p) && isLetterDigit(nx))) fixes++; continue;
            }
        } else if (opt.quoteMode == 1 || opt.quoteMode == 3 || opt.quoteMode == 4) {
            static const C kQ[5][4] = {{0, 0, 0, 0}, {0x201C, 0x201D, 0x2018, 0x2019}, {0, 0, 0, 0}, {0x300C, 0x300D, 0x300E, 0x300F}, {0xAB, 0xBB, 0x2039, 0x203A}};
            const C* q = kQ[opt.quoteMode];
            C p = i > 0 ? t[i - 1] : 0, nx = i + 1 < n ? t[i + 1] : 0;
            int role = 0;  // 1 큰 여는, 2 큰 닫는, 3 작은 여는, 4 작은 닫는
            if (c == 0x201C || c == 0x300C || c == 0xAB) role = 1;
            else if (c == 0x201D || c == 0x300D || c == 0xBB) role = 2;
            else if (c == 0x2018 || c == 0x300E || c == 0x2039) role = 3;
            else if (c == 0x300F || c == 0x203A) role = 4;
            else if (c == 0x2019) role = (isLetterDigit(p) && isLetterDigit(nx)) ? 0 : 4;  // It’s 같은 줄임표는 그대로
            if (role) {
                C to = q[role - 1];
                if (to != c) fixes++;
                r.add(to, pos); continue;
            }
            if (c == '"' && dqOK) { r.add(openNext ? q[0] : q[1], pos); openNext = !openNext; fixes++; continue; }
            if (c == '\'' && opt.quoteMode == 1) {  // 짝 없는 곧은 작은따옴표('90년대 등)는 낫표·꺾쇠로 바꾸지 않음
                if (!(isAsciiAlpha(p) && isAsciiAlpha(nx))) {  // don't 같은 영어 축약은 그대로
                    bool open = !p || p == ' ' || isOpenQuote(p) || p == '(';
                    r.add(open ? (C)0x2018 : (C)0x2019, pos); fixes++; continue;
                }
            }
        }
        r.add(c, pos);
    }
    (void)lc; (void)rc;
    return r;
}

// 마크다운 굵게 표시: "**글**" -> "글" (v2.5.8, [쪽 번호·광고·HTML 제거]를 켰을 때). 문단 안에서 짝이 맞는 것만
// (여는 ** 뒤·닫는 ** 앞은 글자, 사이 300자 안). 별표가 셋 이상 이어진 곳(*** 구분선, ****)은 건드리지 않음
TM stripBold(const TM& in, int& fixes) {
    const S& t = in.t;
    if (t.size() < 5 || t.find(U"**") == S::npos) return in;
    std::vector<size_t> at;  // 정확히 별표 두 개인 자리
    for (size_t k = 0; k + 1 < t.size(); ++k) {
        if (t[k] != '*' || t[k + 1] != '*') continue;
        if ((k > 0 && t[k - 1] == '*') || (k + 2 < t.size() && t[k + 2] == '*')) { while (k + 1 < t.size() && t[k + 1] == '*') ++k; continue; }
        at.push_back(k); ++k;
    }
    auto solid = [&](size_t k) { return k < t.size() && !isWS(t[k]) && !isInvisible(t[k]); };
    std::vector<char> del;
    int pairs = 0;
    auto canOpen = [&](size_t a) {  // 여는 **: 앞이 줄 처음·띄어쓰기·문장부호 (글자·숫자 바로 뒤는 "2**3", "글씨**다"처럼 여는 것이 아님)
        size_t k = a; while (k > 0 && isInvisible(t[k - 1])) --k;
        return solid(a + 2) && (k == 0 || !isLetterDigit(t[k - 1]));
    };
    for (size_t q = 0; q + 1 < at.size();) {
        size_t a = at[q], b = at[q + 1];
        if (canOpen(a) && b > a + 2 && b - a <= 300 && solid(b - 1)) {
            if (del.empty()) del.assign(t.size(), 0);
            del[a] = del[a + 1] = del[b] = del[b + 1] = 1;
            pairs++; q += 2;
        } else ++q;
    }
    if (!pairs) return in;
    TM r; r.t.reserve(t.size()); r.m.reserve(t.size());
    for (size_t k = 0; k < t.size(); ++k) if (!del[k]) r.add(t[k], in.m[k]);
    fixes += pairs;
    return r;
}

// 사용자 치환 (문단 단위)
TM applyReplaces(const TM& in, const TidyOptions& opt, int& hits) {
    if (opt.replaces.empty()) return in;
    TM cur = in;
    for (auto& rp : opt.replaces) {
        const S& f = rp.first;
        if (f.empty()) continue;
        size_t p = cur.t.find(f);
        if (p == S::npos) continue;
        TM r; r.t.reserve(cur.t.size()); r.m.reserve(cur.m.size());
        size_t i = 0;
        while (p != S::npos) {
            for (size_t k = i; k < p; ++k) r.add(cur.t[k], cur.m[k]);
            for (C c : rp.second) r.add(c, cur.m[p]);
            hits++;
            i = p + f.size();
            p = cur.t.find(f, i);
        }
        for (size_t k = i; k < cur.t.size(); ++k) r.add(cur.t[k], cur.m[k]);
        // 치환으로 생긴 앞뒤·연속 공백 정리
        TM c2 = collapseSpaces(r);
        size_t a = 0; while (a < c2.t.size() && c2.t[a] == ' ') ++a;
        size_t b = c2.t.size(); while (b > a && c2.t[b - 1] == ' ') --b;
        cur = c2.sub(a, b - a);
    }
    return cur;
}

// 주소(URL)만 있는 줄: "www.abc.com", "출처: http://..."
bool isUrlLine(const S& t) {
    size_t p = S::npos;
    for (const char32_t* k : {U"http://", U"https://", U"www."}) {
        size_t q = t.find(k);
        if (q != S::npos && (p == S::npos || q < p)) p = q;
    }
    if (p == S::npos) return false;
    size_t e = p;
    while (e < t.size() && t[e] != ' ' && t[e] < 0x3000) ++e;  // 주소 끝
    int rest = 0;
    for (size_t i = 0; i < t.size(); ++i) if ((i < p || i >= e) && isLetterDigit(t[i])) rest++;
    return rest <= 8;
}

// v2.5.0 홍보·광고 줄 ("쪽 번호·광고·HTML 제거"를 켰을 때만). 본문을 지우지 않도록 아주 좁게 봄:
// 1) 웹 주소 + 뚜렷한 홍보 말이 함께 있고, 본문 문장처럼 끝나지 않는 짧은 줄
//    "무료 소설 사이트 abc.xyz 에서 최신화를 보세요!"   (주소만 있는 줄은 위 isUrlLine이 이미 지움)
// 2) 연재 사이트 독자 부탁 줄이 글 안에 두 번 이상 똑같이 나올 때: "선작과 추천 부탁드립니다!"
//    (한 번만 나오는 줄은 본문일 수 있어 남김. 방송·채팅 장면에 흔한 구독·좋아요·후원·댓글은 보지 않음)
// 따옴표·괄호 속 말이 든 줄(대사·인용), "~다." "~까?"로 끝나는 줄(본문 서술·질문)은 지우지 않음
bool hasCI(const S& t, const char* w) {
    size_t n = strlen(w);
    for (size_t i = 0; i + n <= t.size(); ++i) {
        size_t k = 0;
        for (; k < n; ++k) { C c = t[i + k]; if (c >= 'A' && c <= 'Z') c += 32; if (c != (C)(unsigned char)w[k]) break; }
        if (k == n) return true;
    }
    return false;
}
bool hasWebAddr(const S& t) {
    for (const char* k : {"http://", "https://", "www.", "t.me/", "open.kakao", "discord.gg", "bit.ly/"}) if (hasCI(t, k)) return true;
    // 낱말.com 같은 도메인 (앞은 영문·숫자·-, 뒤는 영문이 이어지지 않음)
    static const char* tld[] = {"com", "net", "org", "kr", "me", "io", "xyz", "cc", "tv", "link", "site", "top", "club", "info", "biz", "shop", "app", "to", "gg", "ly", nullptr};
    auto al = [](C c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    auto an = [&](C c) { return al(c) || (c >= '0' && c <= '9') || c == '-'; };
    for (size_t i = 1; i + 2 < t.size(); ++i) {
        if (t[i] != '.' || !an(t[i - 1])) continue;
        size_t b = i; while (b > 0 && an(t[b - 1])) --b;
        if (i - b < 2) continue;
        for (int k = 0; tld[k]; ++k) {
            size_t n = strlen(tld[k]), j = i + 1, q = 0;
            for (; q < n && j + q < t.size(); ++q) { C c = t[j + q]; if (c >= 'A' && c <= 'Z') c += 32; if (c != (C)(unsigned char)tld[k][q]) break; }
            if (q == n && (j + n >= t.size() || !al(t[j + n]))) return true;
        }
    }
    return false;
}
// 본문 서술·질문처럼 끝나는 줄: 마지막 한글이 "다"(…했다. …한다. 단 "…니다"는 안내문)이거나 물음표로 끝남
bool endsLikeProse(const S& t) {
    size_t e = t.size();
    while (e > 0 && (t[e - 1] == ' ' || t[e - 1] == '.' || t[e - 1] == '!' || t[e - 1] == '~' || t[e - 1] == 0x2026)) --e;
    if (e > 0 && (t[e - 1] == '?' || t[e - 1] == 0xFF1F)) return true;
    if (e > 0 && t[e - 1] == U'다') return !(e > 1 && t[e - 2] == U'니');
    return false;
}
bool isPromoLine(const S& t, int sameLines) {
    if (t.empty() || t.size() > 120) return false;
    for (C c : t)  // 대사·인용·괄호 속 말이 든 줄
        if (isOpenQuote(c) || c == 0x201D || c == 0x300D || c == 0x300F || c == 0x2019 || c == '(' || c == 0xFF08) return false;
    if (endsLikeProse(t)) return false;
    if (hasWebAddr(t)) {
        static const char32_t* ko[] = {U"무료", U"사이트", U"텍본", U"다운로드", U"다운받", U"토렌트", U"오픈채팅", U"텔레그램",
                                       U"디스코드", U"바로가기", U"최신화", U"首发", U"免费", U"下载", U"本站", U"网址", U"無料", nullptr};
        for (int k = 0; ko[k]; ++k) if (t.find(ko[k]) != S::npos) return true;
        for (const char* w : {"free", "download"}) if (hasCI(t, w)) return true;
        return false;
    }
    if (t.size() <= 40 && sameLines >= 2) {
        bool ask = false;
        for (const char32_t* w : {U"부탁드립니다", U"부탁드려요", U"부탁합니다"})
            if (t.find(w) != S::npos) { ask = true; break; }
        if (!ask) return false;
        for (const char32_t* w : {U"선작", U"선호작", U"추천", U"코멘트", U"별점", U"작품 알림", U"알림 설정", U"쿠폰"})
            if (t.find(w) != S::npos) return true;
    }
    return false;
}

// 이어진 글 속 회차 제목 위치: "… 했다. 제2화 …", "… 끝. 3화 …", "Chapter 4"
bool chapterAt(const S& t, size_t i, size_t& len, bool mid = false) {
    size_t j = i, n = t.size();
    if (i >= n) return false;
    // 괄호로 감싼 회차 표시: [제1화] 【2화】 <3화> 〈외전〉 《프롤로그》
    {
        C o = t[i], want = 0;
        if (o == '[') want = ']'; else if (o == 0x3010) want = 0x3011; else if (o == '<') want = '>';
        else if (o == 0x3008) want = 0x3009; else if (o == 0x300A) want = 0x300B;  // ( )는 "(3장 참고)" 같은 참조가 흔해 제외
        if (want) {
            size_t k = i + 1;
            while (k < n && t[k] == ' ') ++k;
            size_t l2;
            if (k < n && t[k] != want && t[k] != '[' && chapterAt(t, k, l2)) {  // 괄호 안이면 "3장"처럼 제 없는 표시도 인정
                size_t e = k + l2;
                size_t lim = std::min(n, e + 4);
                while (e < lim && t[e] != want) ++e;
                if (e < n && t[e] == want) { len = e + 1 - i; return true; }
            }
            return false;
        }
    }
    bool je = false;
    if (t[j] == 0xC81C /*제*/) { je = true; ++j; if (j < n && t[j] == ' ') ++j; }
    size_t d0 = j;
    while (j < n && isDigit(t[j]) && j - d0 < 5) ++j;
    if (j > d0) {
        if (j < n && t[j] == ' ') ++j;
        bool unitOk = t[j] == 0xD654 /*화*/ || t[j] == 0xC7A5 /*장*/ || t[j] == 0xAD8C /*권*/ || t[j] == 0xBD80 /*부*/ ||
                      t[j] == 0xD68C /*회*/ || t[j] == 0xD3B8 /*편*/ || t[j] == 0xB9C9 /*막*/;
        // 글 중간에서는 "2장 분량의", "3권을" 같은 수량 표현과 헷갈리므로 "제"가 없으면 "N화"만 회차로 봄
        if (mid && !je && j < n && t[j] != 0xD654) unitOk = false;
        if (j < n && unitOk) {
            ++j;
            if (j >= n || t[j] == ' ' || t[j] == '.' || t[j] == ':' || t[j] == ')' || t[j] == ']' || t[j] == 0x3011 || t[j] == '>' ||
                t[j] == 0x3009 || t[j] == 0x300B) { len = j - i; return true; }
        }
        return false;
    }
    if (je) return false;
    if (startsWithCI(t.substr(i, 8), "chapter ")) { len = 8; while (i + len < n && isDigit(t[i + len])) ++len; return len > 8; }
    for (const char32_t* k : {U"프롤로그", U"에필로그", U"외전"}) {
        size_t kl = std::char_traits<char32_t>::length(k);
        if (t.compare(i, kl, k) == 0) {
            C nx = i + kl < n ? t[i + kl] : ' ';
            if (k[0] != 0xC678 /*외*/ || nx == ' ' || isDigit(nx) || nx == ']' || nx == '>' || nx == ')' || nx == 0x3011 || nx == 0x3009 || nx == 0x300B) {
                len = kl; return true;
            }
        }
    }
    // 덧붙임 글: "PS:", "P.S.", "추신:", "작가의 말", "후기:"
    {
        S head = t.substr(i, 12);
        for (auto& c : head) if (c >= 'a' && c <= 'z') c -= 32;
        for (const char32_t* k : {U"PS:", U"PS.", U"P.S", U"PS ", U"추신:", U"추신 :", U"작가의 말", U"작가의말", U"후기:"}) {
            size_t kl = std::char_traits<char32_t>::length(k);
            if (head.compare(0, kl, k) == 0) { len = kl; return true; }
        }
    }
    return false;
}
std::vector<TM> splitChapters(const TM& x, int& count) {
    std::vector<TM> out;
    S t; std::vector<size_t> idx;
    visProject(x.t, t, idx);  // 판단은 보이는 글자로
    size_t n = t.size(), start = 0;
    for (size_t i = 1; i + 2 < n; ++i) {
        if (!(t[i - 1] == ' ' && i >= 2 && (isTermChar(t[i - 2]) || isCloseQuote(t[i - 2])))) continue;
        size_t len;
        if (!chapterAt(t, i, len, true)) continue;
        size_t oi = idx[i];
        out.push_back(x.sub(start, oi - start));
        start = oi;
        count++;
    }
    out.push_back(x.sub(start, x.t.size() - start));
    for (auto& p : out) trimTailWS(p);
    return out;
}

// ---------- 회차 제목 줄 알아보기 (v2.5.8) ----------
// 제목 묶음(번호 줄 + 다음 줄 부제)·제목 앞뒤 빈 줄·제목 규격화·제목 표시가 같이 씀.
// 보이는 글자(visText)로 판단. 번호가 있는 회차는 단위를 한국어 단위 글자로 맞춰 돌려줌

// 글 전체에서 "제N장 …"/"第N章 …"로 시작하는 줄의 서로 다른 번호 수 (TidyProcess가 나눠 정리하기 전에 셈, v2.5.9).
// 큰 글은 여러 조각으로 나눠 정리하므로, 마침표 없는 긴 회차 줄을 알아볼 때 조각이 아니라 글 전체로 판단하려고 씀
static thread_local int g_chapDistinct = 0;
// 글 전체에서 찾은 반복 회차 모양 (【古代修真】01 · 01｜제목 …, chapter_series.h). TidyProcess가 나눠 정리하기 전에 정함 (v2.6.1)
static thread_local const chapseries::Series* g_series = nullptr;
// [제목 규격화]에서 단위 글자 자리에 잠시 넣는 자리표 (글 전체를 본 뒤 TidyProcess가 실제 단위로 바꿈)
// 글의 언어마다 자리표 묶음이 다름: 한국어 0xF8E0, 중국어 0xF8C0, 일본어 0xF8A0 (+0x10 = 글자가 바뀐 제목, + 단위 번호 0~7)
static const C kUnitMark = 0xF8E0, kUnitMarkChanged = 0xF8F0;  // 한국어 (단위 번호: 화장회편막권부절 0~7)
static const C kUnitMarkCN = 0xF8C0, kUnitMarkJP = 0xF8A0;
static const char32_t* kUnitsKO = U"화장회편막권부절";
static const char32_t* kUnitsCN = U"话章回篇幕卷部节";
static const char32_t* kUnitsJP = U"話章回篇幕巻部節";
struct ChapMark {
    bool numeric = false;  // 번호가 있는 회차 (프롤로그·외전 등은 false)
    long num = -1;
    C unit = 0;            // 화 장 권 부 회 편 막 절 (번호 회차만)
    size_t sub = 0;        // 부제가 시작하는 곳 (없으면 subEnd와 같음)
    size_t subEnd = 0;     // 부제가 끝나는 곳 (제목 전체를 감싼 괄호의 닫는 괄호 앞)
};
static bool chapIn(C c, const char32_t* set) { for (; *set; ++set) if (*set == c) return true; return false; }
static int hanNumVal(C c) {
    static const char32_t* d = U"零一二三四五六七八九";
    for (int k = 0; d[k]; ++k) if (d[k] == c) return k;
    if (c == 0x3007 /*〇*/ || c == 0x25CB) return 0;
    if (c == 0x4E24 /*两*/ || c == 0x5169 /*兩*/) return 2;
    return -1;
}
// 한자 숫자 (第一百零三章 → 103). 못 읽으면 -1
static long hanNumber(const S& v, size_t a, size_t b) {
    long total = 0, sec = 0, cur = 0;
    bool any = false;
    for (size_t k = a; k < b; ++k) {
        C c = v[k];
        int d = hanNumVal(c);
        if (d >= 0) { cur = d; any = true; continue; }
        long mul = c == 0x5341 /*十*/ ? 10 : c == 0x767E /*百*/ ? 100 : c == 0x5343 /*千*/ ? 1000 : 0;
        if (mul) { sec += (cur ? cur : 1) * mul; cur = 0; any = true; continue; }
        if (c == 0x4E07 /*万*/ || c == 0x842C /*萬*/) { total += (sec + cur) * 10000; sec = cur = 0; any = true; continue; }
        return -1;
    }
    return any ? total + sec + cur : -1;
}
static long romanNumber(const S& v, size_t a, size_t b) {
    long r = 0, prev = 0;
    for (size_t k = b; k > a; --k) {
        C c = v[k - 1];
        long x = c == 'I' ? 1 : c == 'V' ? 5 : c == 'X' ? 10 : c == 'L' ? 50 : c == 'C' ? 100 : c == 'D' ? 500 : c == 'M' ? 1000 : 0;
        if (!x) return -1;
        if (x < prev) r -= x; else { r += x; prev = x; }
    }
    return r > 0 ? r : -1;
}
// 회차 표시 뒤: 줄 끝, 띄어쓰기, 구두점, 닫는 괄호
static bool chapEdge(const S& v, size_t j) {
    if (j >= v.size()) return true;
    C c = v[j];
    return isWS(c) || chapIn(c, U".:：．。、,，-–—―~～·・!！?？)）]］】>＞〉》」』〕|/");
}
static C chapCloseOf(C c) {
    switch (c) {
        case '[': return ']'; case 0xFF3B: return 0xFF3D; case 0x3010: return 0x3011; case '<': return '>';
        case 0x3008: return 0x3009; case 0x300A: return 0x300B; case 0xFF1C: return 0xFF1E; case 0x3014: return 0x3015;
        default: return 0;
    }
}
// v(보이는 글자) 맨 앞이 회차 표시인가. 번호 회차: 제1화 · 1화 · 第一章 · 第3話 · Chapter 4 · Ch. IV · EP 3 · Part 2 · [제1화] · 【3화】 …
// 번호 없는 회차: 프롤로그 · 에필로그 · 외전 · 서장 · 종장 · 序章 · Prologue …
bool parseChap(const S& v, ChapMark& cm) {
    size_t n = v.size(), i = 0;
    while (i < n && isWS(v[i])) ++i;
    if (i >= n) return false;
    C open = 0, close = chapCloseOf(v[i]);
    if (close) { open = v[i]; ++i; while (i < n && isWS(v[i])) ++i; }
    size_t j = i;
    bool ok = false;
    auto korUnit = [](C u) -> C {
        switch (u) {
            case 0xD654: case 0x8A71: case 0x8BDD: case 0x56DE: case 0x96C6: return 0xD654;  // 화 話 话 回 集
            case 0xC7A5: case 0x7AE0: return 0xC7A5;                                        // 장 章
            case 0xAD8C: case 0x5377: case 0x5DFB: return 0xAD8C;                           // 권 卷 巻
            case 0xBD80: case 0x90E8: return 0xBD80;                                        // 부 部
            case 0xD68C: return 0xD68C;                                                     // 회
            case 0xD3B8: case 0x7BC7: return 0xD3B8;                                        // 편 篇
            case 0xB9C9: case 0x5E55: return 0xB9C9;                                        // 막 幕
            case 0xC808: case 0x8282: case 0x7BC0: return 0xC808;                           // 절 节 節
            default: return 0;
        }
    };
    // 1) 제/第 + 숫자 + 단위, 또는 숫자 + 단위
    if (j < n && (v[j] == 0xC81C /*제*/ || v[j] == 0x7B2C /*第*/ || isDigit(v[j]))) {
        bool je = !isDigit(v[j]);
        bool di = je && v[j] == 0x7B2C;
        size_t k = je ? j + 1 : j;
        while (je && k < n && isWS(v[k])) ++k;
        size_t d = k;
        long num = 0;
        while (k < n && isDigit(v[k]) && k - d < 6) { num = num * 10 + (v[k] <= '9' ? v[k] - '0' : v[k] - 0xFF10); ++k; }
        bool han = false;
        if (k == d && je) {
            while (k < n && (hanNumVal(v[k]) >= 0 || chapIn(v[k], U"十百千万萬"))) ++k;
            num = k > d ? hanNumber(v, d, k) : -1;
            han = num >= 0;
        }
        if (k > d && num >= 0 && !(k < n && isDigit(v[k]))) {
            size_t u = k;
            while (u < n && isWS(v[u]) && u - k < 2) ++u;
            C ku = u < n ? korUnit(v[u]) : 0;
            bool cjkUnit = u < n && v[u] >= 0x4E00 && v[u] <= 0x9FFF;
            if (ku && (!han || cjkUnit)) {
                // 제 없이 "3장", "2부"는 수량 표현("3장 분량")과 헷갈리므로 화·話·回·章만 (제목 줄 안에서만 부르지만 한 번 더 막음)
                bool unitOk = je || chapIn(v[u], U"화話话回章장");
                // 第一章我… 처럼 단위 뒤에 바로 붙여 쓴 제목은 한자 단위만 허용
                // 붙여 쓴 제목은 章·話·话·回만: 第二節下課…·第一卷今天… 같은 본문 문장은 제목이 아님 (v2.6.1).
                // 第一卷天下大亂처럼 권 제목을 붙여 쓴 글은 같은 꼴이 차례로 되풀이되면 아래 반복 회차로 알아봄
                bool edge = chapEdge(v, u + 1) || (di && cjkUnit && chapIn(v[u], U"章話话回"));
                if (unitOk && edge) { cm.numeric = true; cm.num = num; cm.unit = ku; j = u + 1; ok = true; }
            }
        }
    }
    // 2) Chapter / Ch. / Episode / EP / Part / Volume / Vol. / Book + 숫자·로마 숫자
    if (!ok && j < n && isAsciiAlpha(v[j])) {
        static const char* kw[] = {"chapter", "chap.", "ch.", "episode", "ep.", "ep", "part", "volume", "vol.", "book", nullptr};
        static const C ku[] = {0xC7A5, 0xC7A5, 0xC7A5, 0xD654, 0xD654, 0xD654, 0xBD80, 0xAD8C, 0xAD8C, 0xAD8C};
        for (int q = 0; kw[q] && !ok; ++q) {
            size_t kl = 0; while (kw[q][kl]) ++kl;
            if (!startsWithCI(v.substr(j, kl), kw[q])) continue;
            size_t k = j + kl;
            bool dot = kw[q][kl - 1] == '.';
            if (!dot && k < n && !isWS(v[k]) && !isDigit(v[k]) && v[k] != '.' && v[k] != '#') continue;  // party, chapters, epic
            while (k < n && (isWS(v[k]) || v[k] == '.' || v[k] == '#')) ++k;
            size_t d = k;
            long num = 0;
            while (k < n && isDigit(v[k]) && k - d < 6) { num = num * 10 + (v[k] <= '9' ? v[k] - '0' : v[k] - 0xFF10); ++k; }
            if (k == d) { while (k < n && chapIn(v[k], U"IVXLCDM") && k - d < 8) ++k; num = k > d ? romanNumber(v, d, k) : -1; }
            if (k == d || num < 0 || !chapEdge(v, k)) continue;
            cm.numeric = true; cm.num = num; cm.unit = ku[q]; j = k; ok = true;
        }
    }
    // 3) 번호 없는 회차 낱말
    if (!ok) {
        for (const char32_t* w : {U"프롤로그", U"에필로그", U"외전", U"서장", U"종장", U"서막", U"번외", U"序章", U"楔子", U"尾声", U"尾聲",
                                  U"番外", U"终章", U"終章", U"プロローグ", U"エピローグ"}) {
            size_t wl = std::char_traits<char32_t>::length(w);
            if (j + wl <= n && v.compare(j, wl, w) == 0 && (chapEdge(v, j + wl) || isDigit(v[j + wl]))) { j += wl; ok = true; break; }
        }
        if (!ok) for (const char* w : {"prologue", "epilogue", "interlude"}) {
            size_t wl = 0; while (w[wl]) ++wl;
            if (startsWithCI(v.substr(j, wl), w) && chapEdge(v, j + wl)) { j += wl; ok = true; break; }
        }
        if (ok) { while (j < n && isDigit(v[j])) ++j; }  // 외전1
    }
    if (!ok) {
        // 4) 반복 회차 (v2.6.1): 【古代修真】01 · 01｜雪落他肩頭 · ［番外］3 — 글 전체에서 같은 꼴이 차례로 되풀이될 때만.
        //    번호 꼴을 맞출 단위가 없으므로 [제목 규격화]는 하지 않음 (numeric = false, num만 둠: 같은 회차의 두 줄 묶기에 씀)
        chapseries::Shape sh;
        if (g_series && g_series->match(v, &sh)) {
            cm.numeric = false; cm.num = sh.num; cm.unit = 0;
            cm.sub = sh.title; cm.subEnd = sh.end;
            return true;
        }
        return false;
    }
    size_t end = n;
    while (end > j && isWS(v[end - 1])) --end;
    if (open) {
        size_t k = j;
        while (k < n && isWS(v[k])) ++k;
        if (k < n && v[k] == close) j = k + 1;               // [제1화] 각성
        else if (end > j && v[end - 1] == close) --end;      // 【제1화 각성】
        else return false;
    }
    while (j < end && (isWS(v[j]) || chapIn(v[j], U".:：．-–—―~～|·・)）"))) ++j;  // 번호 뒤 구분 부호
    while (end > j && isWS(v[end - 1])) --end;
    cm.sub = j; cm.subEnd = end;
    return true;
}
// 줄이 번호 + 구분 부호로 시작하고 그 번호가 num인가: 회차 번호 줄 "【山河篇】02" 다음의 "02｜제목" (v2.6.1)
static bool echoesChapNo(const S& v, long num) {
    if (num < 0) return false;
    size_t a = 0; while (a < v.size() && isWS(v[a])) ++a;
    size_t j = a;
    long n = chapseries::readNum(v, a, j);
    if (n != num || j >= v.size()) return false;
    if (!isWS(v[j]) && !chapseries::sep(v[j])) return false;      // 02화·02人 등은 아님
    size_t k = j; while (k < v.size() && (isWS(v[k]) || chapseries::sep(v[k]))) ++k;
    return k < v.size() && !isDigit(v[k]);                         // 뒤에 제목 (02.5 같은 수가 아님)
}
// 받침 ㅆ + 다(했다·였다·갔다), 니다(합니다): 마침표가 빠진 본문 문장 끝으로 봄 (제목 끝으로 보지 않음)
static bool sentenceTail(const S& t) {
    size_t k = t.size();
    while (k > 0 && (isWS(t[k - 1]) || isInvisible(t[k - 1]))) --k;
    if (k < 2 || t[k - 1] != 0xB2E4 /*다*/) return false;
    C p = t[k - 2];
    return (isHangulSyl(p) && (p - 0xAC00) % 28 == 20) || p == 0xB2C8 /*니*/;
}

// 문장 조각 나누기: 보이는 글자로 판단하고, 조각 사이의 보이지 않는 글자는 앞 조각 끝에 붙여 보존
std::vector<TM> splitUnits(const TM& x, int startQ = 0) {
    S v; std::vector<size_t> idx;
    visProject(x.t, v, idx);
    std::vector<Range> rs = splitSentences(v, startQ);
    // "제2장. 두번째 이야기 …"처럼 회차 번호 뒤의 마침표·쌍점은 문장 끝이 아님 (제목과 본문의 경계를 모를 때 번호만 떨어지지 않게) (v2.5.8)
    if (rs.size() >= 2) {
        S first = v.substr(rs[0].a, rs[0].len);
        C e = lastVis(first);
        ChapMark cm;
        if ((e == '.' || e == ':' || e == 0xFF1A || e == 0xFF0E) && parseChap(first, cm) && cm.sub >= cm.subEnd) {
            rs[0].len = rs[1].a + rs[1].len - rs[0].a;
            rs.erase(rs.begin() + 1);
        }
    }
    std::vector<TM> units;
    if (rs.empty()) { units.push_back(x); return units; }
    size_t prevEnd = 0;
    for (size_t k = 0; k < rs.size(); ++k) {
        size_t a = idx[rs[k].a], b = idx[rs[k].a + rs[k].len - 1] + 1;
        if (k == 0) {
            TM u;
            for (size_t i = 0; i < a; ++i) if (isInvisible(x.t[i])) u.add(x.t[i], x.m[i]);
            u.add(x.sub(a, b - a));
            units.push_back(u);
        } else {
            for (size_t i = prevEnd; i < a; ++i) if (isInvisible(x.t[i])) units.back().add(x.t[i], x.m[i]);
            units.push_back(x.sub(a, b - a));
        }
        prevEnd = b;
    }
    for (size_t i = prevEnd; i < x.t.size(); ++i) if (isInvisible(x.t[i])) units.back().add(x.t[i], x.m[i]);
    return units;
}

// 줄 첫머리의 회차 표시 길이 (v2.5.9): "제N장"(chapterAt), "第N章"·"第三章"(중국어·일본어), "Chapter N"·"Chapter IV"(영어).
// strong: 중국어·영어 꼴 — 본문 문장이 이렇게 시작하는 일이 거의 없어 한 줄만 있어도 회차 제목으로 봄
// ("제2장 분량의 원고를…"처럼 한국어는 본문 문장도 이렇게 시작할 수 있어 회차 줄이 여럿일 때만)
static bool chapLead(const S& v, size_t a, size_t& mlen, bool& strong) {
    strong = false;
    if (a >= v.size()) return false;
    if (v[a] == 0xC81C /*제*/) return chapterAt(v, a, mlen);
    size_t k = a, n = v.size();
    if (v[a] == 0x7B2C /*第*/) {
        ++k; while (k < n && isWS(v[k]) && k - a < 2) ++k;
        size_t d = k;
        while (k < n && (isDigit(v[k]) || hanNumVal(v[k]) >= 0 || chapIn(v[k], U"十百千万萬"))) ++k;
        if (k == d || k - d > 8) return false;
        while (k < n && isWS(v[k]) && k - d < 12) ++k;
        if (k >= n || !chapIn(v[k], U"章話话回卷巻节節集幕部篇")) return false;
        mlen = k + 1 - a; strong = true; return true;
    }
    for (const char* w : {"chapter ", "chapter."}) {
        size_t wl = 8;
        if (!startsWithCI(v.substr(a, wl), w)) continue;
        k = a + wl; while (k < n && isWS(v[k])) ++k;
        size_t d = k;
        while (k < n && isDigit(v[k])) ++k;
        if (k == d) while (k < n && chapIn(v[k], U"IVXLCDM") && k - d < 8) ++k;
        if (k == d || !chapEdge(v, k)) return false;
        mlen = k - a; strong = true; return true;
    }
    return false;
}
// 회차 제목 뒤에 본문이 이어진 문단: "제1화 비 오는 밤 비가 내렸다. …" -> 제목 / 본문
// 제목 끝은 모르므로, 본문 첫 문장의 주어(…이/가/은/는/께서)가 나오기 직전까지를 제목으로 봄
bool splitTitleHead(const TM& x, TM& title, TM& rest, const std::vector<S>* known = nullptr) {
    S v; std::vector<size_t> idx;
    visProject(x.t, v, idx);
    size_t i = 0;
    while (i < v.size() && isWS(v[i])) ++i;
    size_t mlen;
    if (i >= v.size() || !chapterAt(v, i, mlen, true)) return false;  // "2장 분량의…" 같은 수량 표현은 제외
    S head = v.substr(i, std::min<size_t>(mlen, 4));
    if (head[0] == 'P' || head[0] == 'p' || head[0] == 0xCD94 /*추*/ || head[0] == 0xC791 /*작*/ || head[0] == 0xD6C4 /*후*/) return false;  // 덧붙임 글
    // 같은 글의 다른 곳(글 앞 목차, 자기 줄에 따로 쓴 회차 제목)에 이 제목이 그대로 있으면 그 끝이 제목 끝 (v2.5.8)
    if (known) {
        for (const S& k : *known) {
            if (k.size() + i >= v.size() || v.compare(i, k.size(), k) != 0 || !isWS(v[i + k.size()])) continue;
            size_t b = i + k.size();
            while (b < v.size() && isWS(v[b])) ++b;
            if (b >= v.size()) continue;
            size_t cut = idx[b];
            title = x.sub(0, cut);
            rest = x.sub(cut, x.t.size() - cut);
            trimTailWS(title);
            return !visText(title.t).empty() && !rest.t.empty();
        }
    }
    size_t j = i + mlen;
    // "제1장. 이것은…" "제1화: 시작…" 처럼 번호 바로 뒤의 마침표·쌍점은 문장 끝이 아니라 제목의 일부 (v2.5.8)
    while (j < v.size() && (v[j] == '.' || v[j] == ':' || v[j] == 0xFF1A || v[j] == 0xFF0E)) ++j;
    // 첫 문장 끝
    size_t end = j;
    while (end < v.size() && !isTermChar(v[end])) ++end;
    if (end >= v.size()) return false;
    // 제목 다음 낱말들을 살펴 본문이 시작되는 낱말을 찾음
    //  1) "그는", "그날" 같은 문장 첫머리 낱말
    //  2) 주격(…이/가/께서) 낱말  3) 목적격·부사격(…을/를/에게/에서/으로) 낱말  4) 주제(…은/는) 낱말
    //  단, 2~4는 그 앞(제목이 될 부분)에 "뜨자", "하고"처럼 문장을 잇는 말이나 목적어가 없을 때만
    //  (예: "[제1화] 각성 눈을 뜨자 낯선 천장이…" -> 제목 "각성", 본문 "눈을 뜨자…")
    struct Wd { size_t ws; int kind; bool conn; };  // kind: 0 보통, 1 첫머리, 2 주격, 3 목적·부사격, 4 주제
    std::vector<Wd> wds;
    size_t k = j;
    static const char32_t* startW[] = {U"그는", U"그가", U"그녀는", U"그녀가", U"나는", U"내가", U"우리는", U"우리가", U"그들은",
                                       U"그들이", U"그때", U"그날", U"그러나", U"하지만", U"그리고", U"그러자", U"이제", U"다시",
                                       U"한편", U"어느", U"갑자기", U"문득", U"마침내", U"결국", nullptr};
    while (k < end && wds.size() < 12) {
        while (k < end && isWS(v[k])) ++k;
        if (k >= end) break;
        size_t ws = k;
        while (k < end && !isWS(v[k])) ++k;
        size_t wl = k - ws;
        C last = v[k - 1], prev = wl >= 2 ? v[k - 2] : 0;
        Wd d{ws, 0, false};
        if (wl >= 2 && isHangulSyl(v[ws])) {
            for (int q = 0; startW[q]; ++q) {
                size_t ql = std::char_traits<char32_t>::length(startW[q]);
                if (wl == ql && v.compare(ws, ql, startW[q]) == 0) { d.kind = 1; break; }
            }
            if (!d.kind) {
                if (last == 0xC774 /*이*/ || last == 0xAC00 /*가*/ || (prev == 0xAED8 && last == 0xC11C) /*께서*/) d.kind = 2;
                else if (last == 0xC744 /*을*/ || last == 0xB97C /*를*/ || last == 0xC5D0 /*에*/ || (prev == 0xC5D0 && (last == 0xAC8C || last == 0xC11C)) /*에게 에서*/ ||
                         (prev == 0xC73C && last == 0xB85C) /*으로*/) d.kind = 3;
                else if (last == 0xC740 /*은*/ || last == 0xB294 /*는*/) d.kind = 4;
            }
            // 문장을 잇는 말: …자 …고 …며 …면 …니 …서 …여 …는데 …지만 …면서
            d.conn = last == 0xC790 || last == 0xACE0 || last == 0xBA70 || last == 0xBA74 || last == 0xB2C8 || last == 0xC11C || last == 0xC5EC ||
                     (prev == 0xB294 && last == 0xB370) || (prev == 0xC9C0 && last == 0xB9CC);
        }
        wds.push_back(d);
    }
    size_t ws = SIZE_MAX;
    int w = 0;
    for (size_t q = 0; q < wds.size() && ws == SIZE_MAX; ++q) if (wds[q].kind == 1) { ws = wds[q].ws; w = (int)q; }
    for (int want = 2; want <= 4 && ws == SIZE_MAX; ++want) {
        bool dirty = false;  // 앞에 이어 주는 말이나 목적어가 있었나
        for (size_t q = 0; q < wds.size(); ++q) {
            // 목적격·부사격(…을/를/에/에서/으로)은 부제 안에도 흔해("낯선 곳에서 눈을 뜨다") 번호 바로 뒤 낱말일 때만 본문 시작으로 봄 (v2.5.8)
            if (wds[q].kind == want && !dirty && (want != 3 || q == 0)) { ws = wds[q].ws; w = (int)q; break; }
            if (wds[q].conn || wds[q].kind == 3) dirty = true;
        }
    }
    if (ws == SIZE_MAX || w > 6) return false;
    // 제목이 될 부분이 "…했다", "…합니다"로 끝나면 부제가 아니라 마침표가 빠진 본문 첫 문장: 번호만 제목 (v2.5.8)
    if (w > 0) {
        size_t pe = ws;
        while (pe > j && isWS(v[pe - 1])) --pe;
        // 쉼표로 끝나면 제목 끝이 아니라 문장 중간 ("제1장. 일요일 오후, 그는 …" 처럼 문장으로 쓴 긴 제목): 나누지 않음
        if (pe > j && (v[pe - 1] == ',' || v[pe - 1] == 0xFF0C || v[pe - 1] == 0x3001)) return false;
        // 이어 주는 말(…하고, …하며, …했는데)로 끝나도 문장 중간: "제2장 분량의 원고를 넘겼다고 그는 말했다." (v2.5.9)
        if (w > 0 && wds[w - 1].conn) return false;
        if (sentenceTail(v.substr(j, pe - j))) {
            size_t b = j;
            while (b < v.size() && isWS(v[b])) ++b;
            ws = b; w = 0;
        }
    }
    size_t cut = idx[ws];  // 원래 글에서 본문 시작 위치
    title = x.sub(0, cut);
    rest = x.sub(cut, x.t.size() - cut);
    trimTailWS(title);
    return !visText(title.t).empty() && !rest.t.empty();
}


// ---------- 정규식 ----------
// u32 <-> wstring (Windows의 wchar_t는 16비트라 보조평면 글자는 두 칸). idx: wstring 각 칸이 원래 몇 번째 글자인지
std::wstring toW(const S& t, std::vector<int>* idx) {
    std::wstring w; w.reserve(t.size());
    for (size_t i = 0; i < t.size(); ++i) {
        C c = t[i];
        if (sizeof(wchar_t) == 2 && c >= 0x10000) {
            c -= 0x10000;
            w += (wchar_t)(0xD800 + (c >> 10)); w += (wchar_t)(0xDC00 + (c & 0x3FF));
            if (idx) { idx->push_back((int)i); idx->push_back((int)i); }
        } else { w += (wchar_t)c; if (idx) idx->push_back((int)i); }
    }
    return w;
}
S fromW(const std::wstring& w) {
    S r; r.reserve(w.size());
    for (size_t i = 0; i < w.size(); ++i) {
        unsigned c = (unsigned)w[i];
        if (sizeof(wchar_t) == 2 && c >= 0xD800 && c < 0xDC00 && i + 1 < w.size() && (unsigned)w[i + 1] >= 0xDC00 && (unsigned)w[i + 1] < 0xE000) {
            r += (C)(0x10000 + ((c - 0xD800) << 10) + ((unsigned)w[i + 1] - 0xDC00)); ++i;
        } else r += (C)c;
    }
    return r;
}
struct CompiledRegex { std::wregex re; std::wstring rep; };
std::vector<CompiledRegex> compileRegex(const std::vector<std::pair<std::wstring, std::wstring>>& rules) {
    std::vector<CompiledRegex> v;
    for (auto& r : rules) {
        try { v.push_back({std::wregex(r.first, std::regex::ECMAScript), r.second}); } catch (...) {}
    }
    return v;
}
static const size_t kRegexChunk = 2000;  // 긴 글은 이 길이 안팎으로 나눠 적용 (정규식 엔진의 깊은 되풀이 방지)
// 보이는 글자만 있는 TM에 정규식 바꾸기
TM applyRegexTM(const TM& in, const std::vector<CompiledRegex>& rx, int& hits) {
    TM cur = in;
    for (auto& r : rx) {
        TM out; out.t.reserve(cur.t.size()); out.m.reserve(cur.m.size());
        size_t pos = 0, n = cur.t.size();
        bool changed = false;
        while (pos < n) {
            size_t end = n;
            if (n - pos > kRegexChunk) {  // 공백에서 자름
                end = pos + kRegexChunk;
                size_t lim = std::min(n, pos + kRegexChunk + 500);
                while (end < lim && cur.t[end] != ' ') ++end;
            }
            TM piece = cur.sub(pos, end - pos);
            std::vector<int> idx;
            std::wstring w = toW(piece.t, &idx);
            try {
                auto it = std::wsregex_iterator(w.begin(), w.end(), r.re), last = std::wsregex_iterator();
                size_t prev = 0;
                bool any = false;
                for (; it != last; ++it) {
                    const std::wsmatch& m = *it;
                    size_t ms = (size_t)m.position(0), ml = (size_t)m.length(0);
                    if (ml == 0 && m.format(r.rep).empty()) continue;
                    any = true;
                    // 앞부분 그대로
                    for (size_t k = prev; k < ms; ++k) if (k == 0 || idx[k] != idx[k - 1]) out.add(piece.t[idx[k]], piece.m[idx[k]]);
                    S repl = fromW(m.format(r.rep));
                    // 바뀐 글자의 원래 위치: 맞은 부분 안에서 차례로 대응 (넘치면 마지막 글자)
                    int at = ms < idx.size() ? piece.m[idx[ms]] : (piece.m.empty() ? 0 : piece.m.back());
                    size_t a0 = ms < idx.size() ? (size_t)idx[ms] : piece.t.size();
                    size_t a1 = (ms + ml) <= idx.size() && ml > 0 ? (size_t)idx[ms + ml - 1] : a0;
                    for (size_t q = 0; q < repl.size(); ++q) {
                        size_t src = std::min(a0 + q, a1);
                        out.add(repl[q], src < piece.m.size() ? piece.m[src] : at);
                    }
                    hits++;
                    prev = ms + ml;
                }
                if (!any) { out.add(piece); pos = end; continue; }
                changed = true;
                for (size_t k = prev; k < w.size(); ++k) if (k == 0 || idx[k] != idx[k - 1]) out.add(piece.t[idx[k]], piece.m[idx[k]]);
            } catch (...) {
                out.add(piece);
            }
            pos = end;
        }
        if (changed) {
            TM c2 = collapseSpaces(out);
            size_t a = 0; while (a < c2.t.size() && c2.t[a] == ' ') ++a;
            size_t b = c2.t.size(); while (b > a && c2.t[b - 1] == ' ') --b;
            cur = c2.sub(a, b - a);
        }
    }
    return cur;
}

// ---------- 문장마다 나눌 때 따로 띄울 줄 ----------
// 시스템 메시지·알림처럼 대괄호로 감싼 줄: [레벨이 올랐습니다.] 【퀘스트 완료】
bool isBracketLine(const S& t) {
    S v = visText(t);
    size_t a = 0, b = v.size();
    while (a < b && isWS(v[a])) ++a;
    while (b > a && (isWS(v[b - 1]) || v[b - 1] == '.' || v[b - 1] == '!' || v[b - 1] == '?')) --b;
    if (b - a < 3) return false;
    C o = v[a], c = v[b - 1];
    return (o == '[' && c == ']') || (o == 0x3010 && c == 0x3011) || (o == 0x3014 && c == 0x3015) || (o == 0xFF3B && c == 0xFF3D);
}
// 줄표로 앞뒤를 감싼 줄(게임 시스템 문구 등): ——선택 성공—— / ———맵 입장 중: 거리——
bool isDashFramed(const S& t) {
    S v = visText(t);
    size_t a = 0, b = v.size();
    while (a < b && isWS(v[a])) ++a;
    while (b > a && isWS(v[b - 1])) --b;
    auto dash = [](C c) { return c == 0x2014 || c == 0x2015 || c == 0x2500 || c == 0x2501 || c == '-' || c == '='; };
    size_t l = a, r = b;
    while (l < b && dash(v[l])) ++l;
    while (r > l && dash(v[r - 1])) --r;
    if (l - a < 2 || b - r < 2 || r <= l) return false;
    for (size_t k = l; k < r; ++k) if (isLetterDigit(v[k])) return true;
    return false;
}
// 태그 줄 (v2.11.0): 판단은 tag_line.h (소리 내어 읽기와 함께 씀)
bool isTagLine(const S& t) { return tag_line::is(visText(t)); }
// 태그 값이 다음 줄로 이어진 것: 앞 줄이 쉼표로 끝났거나("…전쟁, 가족," / "먼치킨, 사이다"), 다음 줄도 짧은 낱말을 쉼표·#로 늘어놓은 줄
bool isTagMore(const S& prev, const S& t) {
    S p = visText(prev), v = visText(t);
    size_t a = 0, b = v.size();
    while (a < b && isWS(v[a])) ++a;
    while (b > a && isWS(v[b - 1])) --b;
    if (a == b || isOpenQuote(v[a]) || isBrOpen(v[a])) return false;
    for (size_t k = a; k < b; ++k) if (isTermChar(v[k]) || isOpenQuote(v[k]) || isCloseQuote(v[k]) || v[k] == ':' || v[k] == 0xFF1A) return false;
    auto comma = [](C c) { return c == ',' || c == 0xFF0C || c == 0x3001; };
    int items = 1, words = 1; size_t run = 0;
    for (size_t k = a; k < b; ++k) {
        if (comma(v[k])) { ++items; words = 1; run = 0; continue; }
        if (isWS(v[k])) { if (run) ++words; continue; }
        if (v[k] == '#') { if (run) ++items; words = 1; run = 0; continue; }
        if (++run > 14 || words > 3) return false;   // 낱말이 아니라 문장
    }
    size_t e = p.size(); while (e && isWS(p[e - 1])) --e;
    return v[a] == '#' || items >= 2 || (e && comma(p[e - 1]));
}
bool tagNameOnly(const S& t) { S v = visText(t); auto f = tag_line::look(v); return f.tag && !f.hash && tag_line::trim(std::u32string_view(tag_line::trim(v)).substr(std::min(f.value, tag_line::trim(v).size()))).empty(); }
// "이름: 값" 모양의 항목 줄(상태창·설정표 등): 성별: 여 / 레벨: LV.75 / 주요 스킬: 구두화사, 빙봉구
// 쌍점 앞 이름이 짧고(1~10자) 문장부호·따옴표가 없으며, 쌍점 뒤는 공백이거나 줄 끝 (12:30 같은 시각은 제외)
bool isFieldLine(const S& t) {
    if (isTagLine(t)) return true;
    S v = visText(t);
    size_t a = 0; while (a < v.size() && isWS(v[a])) ++a;
    size_t c = a;
    while (c < v.size() && v[c] != ':' && v[c] != 0xFF1A) ++c;
    if (c == v.size() || c == a || c - a > 10) return false;
    if (c + 1 < v.size() && !isWS(v[c + 1])) return false;
    for (size_t k = a; k < c; ++k) if (isTermChar(v[k]) || isOpenQuote(v[k]) || isCloseQuote(v[k]) || v[k] == ',' || isBrOpen(v[k]) || isBrClose(v[k])) return false;
    return isLetterDigit(v[c - 1]);
}
// 짧은 소리·외침 한 마디: "쾅!" "콰앙!!" "쿵!"
bool isSoundLine(const S& t) {
    S v = visText(t);
    size_t a = 0, b = v.size();
    while (a < b && isWS(v[a])) ++a;
    while (b > a && isWS(v[b - 1])) --b;
    size_t e = b;
    while (e > a && (v[e - 1] == '!' || v[e - 1] == '?' || v[e - 1] == '~')) --e;
    if (e == b || e == a || e - a > 3) return false;
    static const char32_t* notSfx[] = {U"뭐", U"왜", U"네", U"예", U"응", U"아니", U"그래", U"좋아", U"싫어", U"제발", U"잠깐", U"설마",
                                       U"정말", U"진짜", U"어서", U"빨리", U"그만", U"멈춰", U"가자", U"살려", U"아니야", U"안녕", nullptr};
    for (int q = 0; notSfx[q]; ++q) if (v.compare(a, e - a, notSfx[q]) == 0) return false;
    bool bang = false;
    for (size_t k = e; k < b; ++k) if (v[k] == '!') bang = true;
    if (!bang) return false;
    for (size_t k = a; k < e; ++k) if (!isHangulSyl(v[k])) return false;
    return true;
}
// 장면·시간이 바뀌는 첫머리: "한편," "다음 날" "그날 밤" "며칠 후" …
bool startsTransition(const S& t) {
    S v = visText(t);
    size_t a = 0; while (a < v.size() && isWS(v[a])) ++a;
    static const char32_t* kw[] = {U"한편", U"다음 날", U"다음날", U"이튿날", U"그날 밤", U"그날 저녁", U"그날 아침", U"그날 오후",
                                   U"며칠 후", U"며칠 뒤", U"몇 시간 후", U"몇 시간 뒤", U"몇 년 후", U"몇 년 뒤", U"수년 후", U"수년 뒤",
                                   U"얼마 후", U"얼마 뒤", U"그 무렵", U"같은 시각", U"그 시각", U"그로부터",
                                   U"시간이 흘러", U"세월이 흘러", nullptr};
    for (int i = 0; kw[i]; ++i) {
        size_t kl = std::char_traits<char32_t>::length(kw[i]);
        if (v.compare(a, kl, kw[i]) == 0) {
            C nx = a + kl < v.size() ? v[a + kl] : ' ';
            if (nx == ' ' || nx == ',' || nx == 0xFF0C) return true;
        }
    }
    return false;
}

// ---------- 긴 대사 ----------
// 따옴표 안의 대사가 길면 대사 안에서도 문장마다 줄을 바꿈. 짧은 대사는 한 줄로 둠.
// - 한국어 대사: 따옴표 안 120자 이상이면 나눔. 단, "응. 알았어. 빨리!"처럼 아주 짧은 문장이
//   잇달아 나오면 한 줄씩 떼지 않고 몇 개씩 한 줄로 묶음. 혼자 남은 한두 마디("아." "네.")는 옆 문장에 붙임.
//   200자 미만 대사는 묶은 뒤 세 줄 이상이 될 때만 나눔.
// - 다른 언어 대사: 따옴표 안 200자 이상이면서 세 문장 이상이면 나눔(예전 그대로)
// 빈 줄 없이 줄만 바꿔서 한 대사로 보이게 하고, 여는·닫는 따옴표는 첫 줄·끝 줄에 그대로 둠
static const size_t kLongSpeech = 200;    // 이보다 짧은 대사는 한 줄로 둔다 (한국어 외)
static const size_t kLongSpeechKo = 120;  // 한국어 대사 기준
static const size_t kShortPiece = 10;     // 이 글자 수(공백·따옴표 빼고) 이하의 문장은 "아주 짧은 문장"
static const size_t kPackMax = 30;
static const size_t kTinyPiece = 4;       // 이 글자 수 이하의 한두 마디는 혼자 한 줄을 차지하지 않음        // 짧은 문장을 묶을 때 한 줄의 최대 글자 수(공백·따옴표 빼고)
size_t solidLen(const S& t) {  // 공백·따옴표·보이지 않는 글자를 뺀 글자 수
    size_t n = 0;
    for (C c : t) if (!isWS(c) && !isInvisible(c) && !isOpenQuote(c) && !isCloseQuote(c)) ++n;
    return n;
}
std::vector<TM> splitLongSpeech(const TM& x, int startQ) {
    std::vector<TM> out;
    S v; std::vector<size_t> idx;
    visProject(x.t, v, idx);
    if (v.size() < kLongSpeechKo) { out.push_back(x); return out; }
    std::vector<char> role; int endQ = 0;
    encloseRoles(v, startQ, role, endQ);
    size_t a = 0, b = v.size();
    if (startQ) {  // 앞 문단에서 열린 대사가 이어지는 문단
        for (size_t i = 0; i < v.size(); ++i) if (role[i] == 2) { b = i; break; }
    } else {
        size_t i = 0;
        while (i < v.size() && isWS(v[i])) ++i;
        if (i < v.size() && isDashDialogue(v)) {  // "— 대사 … — сказал он. — 대사 …" 문단 전체가 대사
            a = i; b = v.size();
        } else {
        if (i >= v.size() || role[i] != 1 || isBrOpen(v[i])) { out.push_back(x); return out; }  // 따옴표로 시작하는 대사만
        int d = 0;
        size_t k = i;
        for (; k < v.size(); ++k) {
            if (role[k] == 1) d++;
            else if (role[k] == 2 && --d == 0) break;
        }
        a = i + 1; b = k;
        }
    }
    if (b <= a) { out.push_back(x); return out; }
    bool ko = false;  // 대사 안에 한글이 있으면 한국어 대사
    for (size_t k = a; k < b; ++k) if (isHangulSyl(v[k])) { ko = true; break; }
    size_t len = b - a;
    if (len < (ko ? kLongSpeechKo : kLongSpeech)) { out.push_back(x); return out; }
    S body = v.substr(a, b - a);
    std::vector<Range> rs = splitSentences(body, 0, true);
    {
        // 대사 안에 든 긴 인용('…서약합니다. …따르겠다. …' 같은 200자 넘는 글)도 그 안에서 문장마다 나눔
        // (짧은 인용은 지금처럼 한 덩어리로 둠). 인용을 여는 따옴표는 첫 조각, 닫는 따옴표와 뒤 서술은 끝 조각에 남음
        std::vector<char> r2; int e2 = 0;
        encloseRoles(body, 0, r2, e2);
        std::vector<Range> more;
        for (const Range& r : rs) {
            more.push_back(r);
            int d = 0; size_t o = 0;
            for (size_t k = r.a; k < r.a + r.len && k < body.size(); ++k) {
                if (r2[k] == 1) { if (d++ == 0) o = k; }
                else if (r2[k] == 2 && d > 0 && --d == 0) {
                    if (!isBrOpen(body[o]) && k - o - 1 >= kLongSpeech) {
                        std::vector<Range> in2 = splitSentences(body.substr(o + 1, k - o - 1), 0, true);
                        if (in2.size() >= 3)
                            for (size_t q = 1; q < in2.size(); ++q) more.push_back({o + 1 + in2[q].a, 0});
                    }
                }
            }
        }
        if (more.size() > rs.size()) {
            std::sort(more.begin(), more.end(), [](const Range& x1, const Range& x2) { return x1.a < x2.a; });
            rs.swap(more);
        }
    }
    if (!ko && !(len >= kLongSpeech && rs.size() >= 3)) { out.push_back(x); return out; }
    if (ko && rs.size() < 3) { out.push_back(x); return out; }
    size_t prev = 0;
    for (size_t k = 1; k < rs.size(); ++k) {
        size_t co = idx[a + rs[k].a];
        TM piece = x.sub(prev, co - prev);
        trimTailWS(piece);
        out.push_back(piece);
        prev = co;
    }
    TM last = x.sub(prev, x.t.size() - prev);
    trimTailWS(last);
    out.push_back(last);
    // 말줄임표로 끝난 조각은 다음 조각과 이어 둠 (영어·유럽어 글에서 다음 조각이 대문자로 시작하면 새 문장)
    bool westV = true;
    for (C c : v) if (isHangul(c) || isKanaHan(c)) { westV = false; break; }
    std::vector<TM> merged;
    for (auto& t : out) {
        if (!merged.empty()) {
            const S& pt = merged.back().t;
            size_t k = pt.size();
            while (k > 0 && (isWS(pt[k - 1]) || isInvisible(pt[k - 1]))) --k;
            bool ell = k > 0 && (pt[k - 1] == 0x2026 || pt[k - 1] == 0x2025 || (pt[k - 1] == '.' && k >= 2 && pt[k - 2] == '.'));
            if (ell && !(westV && isUpperWest(firstVis(t.t)))) { merged.back().add(U' ', t.first()); merged.back().add(t); continue; }
        }
        merged.push_back(t);
    }
    if (!ko) return merged;
    // 한국어: 아주 짧은 문장이 잇달아 나오면 몇 개씩 한 줄로 묶음
    std::vector<TM> packed;
    bool lastPack = false; size_t packLen = 0;
    for (auto& t : merged) {
        size_t n = solidLen(t.t);
        bool shortP = n <= kShortPiece;
        if (shortP && lastPack && !packed.empty() && packLen + n <= kPackMax) {
            packed.back().add(U' ', t.first());
            packed.back().add(t);
            packLen += n;
            continue;
        }
        packed.push_back(t);
        lastPack = shortP; packLen = n;
    }
    // 그래도 혼자 남은 한두 마디("아." "네." "왜?")는 다음 줄 앞에 붙임(끝 줄이면 앞 줄 뒤에)
    std::vector<TM> glued;
    for (size_t k = 0; k < packed.size(); ++k) {
        if (solidLen(packed[k].t) <= kTinyPiece && packed.size() > 1) {
            if (k + 1 < packed.size()) {
                TM t = packed[k];
                t.add(U' ', packed[k + 1].first());
                t.add(packed[k + 1]);
                packed[k + 1] = t;
                continue;
            }
            if (!glued.empty()) { glued.back().add(U' ', packed[k].first()); glued.back().add(packed[k]); continue; }
        }
        glued.push_back(packed[k]);
    }
    packed.swap(glued);
    // 묶고 나서 한 줄뿐이거나, 200자 미만인데 두 줄 이하면 나누지 않음
    if (packed.size() < 2 || (len < kLongSpeech && packed.size() < 3)) { out.clear(); out.push_back(x); return out; }
    return packed;
}
}  // namespace
static bool adnominalVerb(const S& w);
static bool clausePredicateWord(const S& word);
static bool particleHere(const S& l,const S& r,const S& yv,bool strongGap,int nl);

// Shared sentence layout; it never decides original paragraph spacing.
struct SentencePiece {
    TM x; int kind=0; int gap=0;
    bool cont=false,soft=false,fromLong=false,speechCont=false,speechEnd=false;
};
static std::vector<SentencePiece> formatSentencePieces(std::vector<TM>& units,
    const S& pv,int startQ,bool initialCont,bool initialSoft,std::vector<TM>& preSp,bool havePre){
    std::vector<SentencePiece> pieces;
            // 말줄임표로 끝난 조각("성해비치…… 수년 후……")은 다음 문장과 이어 두고,
            // 대사 바로 뒤의 짧은 말꼬리("수진이 물었다.")는 대사에 붙임
            TM cur; bool lastDlg = false; bool pushed = initialCont; bool firstSoft = initialSoft;
            bool srcLong = pv.size() > 400;  // 작가가 나눈 보통 문단이 아니라 뭉친 글
            bool westP = true;  // 한글·한자·가나가 없는 문단 (영어·유럽어)
            for (C c : pv) if (isHangul(c) || isKanaHan(c)) { westP = false; break; }
            auto endsEllipsis = [](const S& t) {
                size_t k = t.size();
                while (k > 0 && (isWS(t[k - 1]) || isInvisible(t[k - 1]))) --k;
                return k > 0 && (t[k - 1] == 0x2026 || t[k - 1] == 0x2025 || (t[k - 1] == '.' && k >= 2 && t[k - 2] == '.'));
            };
            for (size_t ui = 0; ui < units.size(); ++ui) {
                auto& u = units[ui];
                std::vector<TM> sp = (ui == 0 && havePre) ? std::move(preSp) : splitLongSpeech(u, ui == 0 ? startQ : 0);
                if (sp.size() > 1) {  // 긴 대사: 대사 안에서 줄만 바꿈
                    if (!cur.t.empty()) { SentencePiece q{cur, 0, 0}; q.cont = pushed; q.soft = firstSoft; q.fromLong = srcLong; firstSoft = false; pieces.push_back(q); pushed = true; cur = TM(); }
                    for (size_t k = 0; k < sp.size(); ++k) {
                        SentencePiece q{sp[k], 0, 0};
                        q.cont = k ? true : pushed; q.soft = k == 0 && firstSoft; q.fromLong = srcLong;
                        q.speechCont = k > 0; q.speechEnd = k + 1 == sp.size();
                        pieces.push_back(q);
                    }
                    firstSoft = false; pushed = true; lastDlg = false;
                    continue;
                }
                bool dlg = isDialogue(u.t);
                bool sym = isSymbolLine(u.t);
                bool glue = !cur.t.empty() && !dlg && !sym &&
                            (!lastDlg && endsEllipsis(cur.t)) && !(westP && isUpperWest(firstVis(u.t)));
                if (!glue && !cur.t.empty()) { SentencePiece q{cur, 0, 0}; q.cont = pushed; q.soft = firstSoft; q.fromLong = srcLong; firstSoft = false; pieces.push_back(q); pushed = true; cur = TM(); }
                if (sym) { pieces.push_back({u, 2, 0}); pushed = false; lastDlg = false; continue; }
                if (!cur.t.empty()) cur.add(U' ', u.first());
                cur.add(u);
                lastDlg = dlg;
            }
            if (!cur.t.empty()) { SentencePiece q{cur, 0, 0}; q.cont = pushed; q.soft = firstSoft; q.fromLong = srcLong; pieces.push_back(q); }
    return pieces;
}

// Source-coordinate joins travel through the existing quote/section maps.
// The core can consume them only after measuring the original physical lines.
struct SourceLayoutProfile {
    int rows=0,completed=0,padded=0,single=0,blank=0,inner=0;
    std::map<int,int> widths;
    bool established() const {
        if(rows<100||completed*100LL<rows*90LL||padded*100LL>rows*5LL||
           single*100LL<rows*10LL||blank*100LL<rows*10LL||inner*100LL>rows*20LL)return false;
        for(auto q:widths){
            int count=0;
            for(auto it=widths.lower_bound(q.first-2);it!=widths.end()&&it->first<=q.first+2;++it)count+=it->second;
            if(count*100LL>=rows*30LL)return false;
        }
        return true;
    }
};
static SourceLayoutProfile sourceLayoutProfile(const S& s){
    SourceLayoutProfile p;
    size_t previous=0;
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==S::npos)b=s.size();
        size_t x=a,y=b;
        while(x<y&&(isWS(s[x])||isInvisible(s[x])))++x;
        while(y>x&&(isWS(s[y-1])||isInvisible(s[y-1])||s[y-1]==U'\r'))--y;
        if(x<y){
            S t=visText(std::u32string_view(s).substr(x,y-x));
            if(!t.empty()&&!isSymbolLine(t)){
                if(p.rows){int n=std::count(s.begin()+previous,s.begin()+x,U'\n');
                    p.single+=n==1;p.blank+=n>=2;}
                ++p.rows;p.padded+=x!=a||y!=b;
                const S opens=U"([【〈《（",closes=U")]】〉》）";
                const auto q=opens.find(t.front());
                const bool bracketRow=isCloseBracket(t.back())&&
                    ((q!=S::npos&&closes[q]==t.back())||(t.size()>1&&isTermChar(t[t.size()-2])));
                p.completed+=endKind(t)==2||bracketRow;
                // Existing mixed source styles may contain unsplit sentences.
                // Only a layout compatible with sentence-line output can be
                // treated as established for that option.
                if(!bracketRow){
                    for(size_t k=0;k+2<t.size();++k){
                        if(!isTermChar(t[k]))continue;
                        size_t z=k+1;
                        if(isCloseQuote(t[z]))++z;
                        if(z+1<t.size()&&isWS(t[z])&&isLetterDigit(t[z+1])){++p.inner;break;}
                    }
                }
                ++p.widths[widthOf(t)];previous=y;
            }
        }
        a=b==s.size()?b:b+1;
    }
    return p;
}
struct CoreBoundaryHint : TidyJoin {bool exact=false;};
struct BoundaryContext {
    const BoundaryContext* parent=nullptr;
    const std::vector<int>* map=nullptr;
    size_t offset=0;
    const S* source=nullptr;
    const std::vector<CoreBoundaryHint>* hints=nullptr;
    bool establishedSource=false;
    bool established() const {return parent?parent->established():establishedSource;}
    int original(int pos) const {
        if(pos<0)return -1;
        size_t i=size_t(pos);
        if(map&&!map->empty()){
            if(i>=map->size()||(*map)[i]<0)return -1;
            i=size_t((*map)[i]);
        }
        i+=offset;if(i>INT_MAX)return -1;
        return parent?parent->original(int(i)):int(i);
    }
    const CoreBoundaryHint* match(const Line& a,const Line& b) const {
        if(a.m.empty()||b.m.empty())return nullptr;
        const BoundaryContext* root=this;while(root->parent)root=root->parent;
        if(!root->hints||root->hints->empty()||!root->source)return nullptr;
        int x=original(a.m.back()),y=original(b.m.front());
        if(x<0||y<=x||size_t(y)>=root->source->size()||
           a.t.back()!=(*root->source)[x]||b.t.front()!=(*root->source)[y])return nullptr;
        auto it=std::lower_bound(root->hints->begin(),root->hints->end(),size_t(x)+1,
            [](const auto& g,size_t p){return g.a<p;});
        return it!=root->hints->end()&&it->a==size_t(x)+1&&it->b==size_t(y)?&*it:nullptr;
    }
};
static std::u32string TidyCore(const std::u32string& in, const TidyOptions& opt, TidyReport* rep, std::vector<int>* outMap, const BoundaryContext* context) {
    TidyReport R;
    const bool preserve = opt.splitMode == 2;
    // 1) 정규화 + 줄 나누기
    std::vector<Line> lines;
    {
        S cur;
        std::vector<int> curM;
        int pendingGap = 0;
        S pendInv; std::vector<int> pendInvM;  // 빈 줄로 처리한 줄에 있던 보이지 않는 글자 (원문 보존)
        auto flush = [&]() {
            R.inLines++;
            // 줄 앞뒤 공백 정리: 공백 사이에 낀 보이지 않는 글자는 남기고 공백만 지움
            {
                size_t n = cur.size(), a0 = 0, b0 = n;
                while (a0 < n && (isWS(cur[a0]) || isInvisible(cur[a0]))) ++a0;
                while (b0 > a0 && (isWS(cur[b0 - 1]) || isInvisible(cur[b0 - 1]))) --b0;
                bool wsIn = false;
                for (size_t k = 0; k < a0 && !wsIn; ++k) if (isInvisible(cur[k])) wsIn = true;
                for (size_t k = b0; k < n && !wsIn; ++k) if (isInvisible(cur[k])) wsIn = true;
                if (wsIn && a0 < b0) {  // 앞쪽 보이지 않는 글자는 공백 뒤로, 뒤쪽은 공백 앞으로 모음
                    S t2; std::vector<int> m2;
                    for (size_t k = 0; k < a0; ++k) if (isWS(cur[k])) { t2 += cur[k]; m2.push_back(curM[k]); }
                    for (size_t k = 0; k < a0; ++k) if (isInvisible(cur[k])) { t2 += cur[k]; m2.push_back(curM[k]); }
                    for (size_t k = a0; k < b0; ++k) { t2 += cur[k]; m2.push_back(curM[k]); }
                    for (size_t k = b0; k < n; ++k) if (isInvisible(cur[k])) { t2 += cur[k]; m2.push_back(curM[k]); }
                    for (size_t k = b0; k < n; ++k) if (isWS(cur[k])) { t2 += cur[k]; m2.push_back(curM[k]); }
                    cur.swap(t2); curM.swap(m2);
                }
            }
            size_t a = 0, b = cur.size();
            int lead = 0;
            while (a < b && isWS(cur[a])) { lead += (cur[a] == '\t') ? 4 : cw(cur[a]); ++a; }
            while (b > a && isWS(cur[b - 1])) --b;
            bool onlyInvisible = true;  // 공백·보이지 않는 글자뿐인 줄은 화면상 빈 줄
            for (size_t k = a; k < b; ++k) if (!isWS(cur[k]) && !isInvisible(cur[k])) { onlyInvisible = false; break; }
            if (a == b || (onlyInvisible && !preserve)) {
                for (size_t k = a; k < b; ++k) if (isInvisible(cur[k])) {
                    if (!lines.empty()) { lines.back().t += cur[k]; lines.back().m.push_back(curM[k]); }
                    else { pendInv += cur[k]; pendInvM.push_back(curM[k]); }
                }
                pendingGap++; cur.clear(); curM.clear(); return;
            }
            Line L;
            L.t.reserve(b - a);
            for (size_t k = a; k < b; ++k) { C c = cur[k]; L.t += (isWS(c) && c != 0x3000) ? U' ' : c; }
            L.m.assign(curM.begin() + a, curM.begin() + b);
            if (!pendInv.empty()) {  // 글 맨 앞의 빈 줄에 있던 보이지 않는 글자
                L.t.insert(0, pendInv);
                L.m.insert(L.m.begin(), pendInvM.begin(), pendInvM.end());
                pendInv.clear(); pendInvM.clear();
            }
            L.lead = lead;
            L.trail = b < cur.size();
            L.gap = pendingGap;
            pendingGap = 0;
            L.w = widthOf(L.t);
            L.rw = L.w + lead + (L.trail ? 1 : 0);
            R.longestLine = std::max(R.longestLine, (int)L.t.size());
            lines.push_back(std::move(L));
            cur.clear();
            curM.clear();
        };
        // HTML 찌꺼기는 실제로 여러 번 나올 때만 처리 (본문에 우연히 "&lt;" 같은 글이 있는 경우 보호)
        bool doHtml = false;
        if (opt.removeJunk) {
            int hits = 0;
            for (size_t i = 0; i < in.size() && hits < 3; ++i) {
                if (in[i] == '&' || in[i] == '<') { C rp; bool nl; if (matchHtml(in, i, rp, nl)) hits++; }
            }
            doHtml = hits >= 3;
        }
        for (size_t i = 0; i < in.size(); ++i) {
            C c = in[i];
            if (c == '\r') { if (i + 1 < in.size() && in[i + 1] == '\n') ++i; flush(); continue; }
            if (c == '\n' || c == 0x2028 || c == 0x2029 || c == 0x85 || c == 0x0C) { flush(); continue; }
            if (doHtml && (c == '&' || c == '<')) {
                C rp; bool nl;
                size_t len = matchHtml(in, i, rp, nl);
                if (len) {
                    R.htmlFixes++;
                    if (nl) flush();
                    else if (rp) { cur += rp; curM.push_back((int)i); }
                    i += len - 1;
                    continue;
                }
            }
            if (c < 0x20 && c != '\t') continue;
            // 자모가 분리된 한글(맥에서 만든 파일 등): ᄒ+ᅡ+ᆫ -> 한
            if (c >= 0x1100 && c <= 0x1112 && i + 1 < in.size() && in[i + 1] >= 0x1161 && in[i + 1] <= 0x1175) {
                C syl = 0xAC00 + ((c - 0x1100) * 21 + (in[i + 1] - 0x1161)) * 28;
                size_t used = 2;
                if (i + 2 < in.size() && in[i + 2] >= 0x11A8 && in[i + 2] <= 0x11C2) { syl += in[i + 2] - 0x11A7; used = 3; }
                cur += syl; curM.push_back((int)i);
                R.jamoFixes++;
                i += used - 1;
                continue;
            }
            cur += c;
            curM.push_back((int)i);
        }
        if (!cur.empty()) flush();
        if (!pendInv.empty() && lines.empty()) {  // 글 전체가 보이지 않는 글자뿐
            Line L; L.t = pendInv; L.m = pendInvM; lines.push_back(std::move(L));
        }
    }
    // 지정 문구 / 주소만 있는 줄 / 반복되는 머리글 줄
    std::vector<std::wregex> delRx;
    for (auto& d : opt.regexDeleteLines) { try { delRx.emplace_back(d, std::regex::ECMAScript); } catch (...) {} }
    if (!opt.deleteLines.empty() || opt.removeJunk || !delRx.empty()) {
        std::map<S, int> freq;
        S invP; std::vector<int> invPm;
        if (opt.removeJunk) for (auto& L : lines) { S v = visText(L.t); if (v.size() >= 6 && v.size() <= 60) freq[v]++; }
        std::vector<Line> kept;
        kept.reserve(lines.size());
        int carryGap = -1;
        for (auto& L : lines) {
            bool kill = false;
            S vt = visText(L.t);  // 보이는 글자만으로 판단
            for (auto& d : opt.deleteLines) if (!d.empty() && vt.find(d) != S::npos) { kill = true; break; }
            if (!kill && !delRx.empty() && vt.size() <= kRegexChunk * 4) {
                std::wstring w = toW(vt, nullptr);
                for (auto& re : delRx) { try { if (std::regex_search(w, re)) { kill = true; break; } } catch (...) {} }
            }
            if (!kill && opt.removeJunk) {
                if (isUrlLine(vt) || isPromoLine(vt, (vt.size() >= 6 && vt.size() <= 60) ? freq[vt] : 0)) kill = true;
                else if (vt.size() >= 6 && vt.size() <= 60) {
                    int f = freq[vt];
                    bool letters = false;
                    for (C c : vt) if (isLetterDigit(c)) { letters = true; break; }
                    if (f >= 8 && (size_t)f * 200 >= lines.size() && letters && !isOpenQuote(vt[0]) && endKind(vt) == 0) kill = true;
                }
            }
            if (kill) { R.junkLines++; if (carryGap < 0) carryGap = L.gap; keepInvisible(L, kept, invP, invPm); continue; }
            takePending(L, invP, invPm);
            if (carryGap >= 0) {
                bool prevOpen = !kept.empty() && endKind(kept.back().t) == 0;
                L.gap = prevOpen ? 0 : std::max(carryGap, L.gap);
                L.afterJunk = true;
                carryGap = -1;
            }
            kept.push_back(std::move(L));
        }
        if (!invP.empty()) { Line L; L.t = invP; L.m = invPm; kept.push_back(std::move(L)); }  // 모든 줄이 지워진 경우
        lines.swap(kept);
    }
    if (opt.removeJunk && lines.size() >= 3) {
        int deco = 0, pure = 0;
        std::vector<char> pn(lines.size(), 0);
        for (size_t i = 0; i < lines.size(); ++i) {
            bool pd;
            if (isPageNumLine(visText(lines[i].t), pd)) { pn[i] = pd ? 1 : 2; if (pd) pure++; else deco++; }
        }
        bool killDeco = deco >= 3;
        bool killPure = pure >= 10 && (size_t)pure * 80 >= lines.size();
        if (killDeco || killPure) {
            std::vector<Line> kept;
            kept.reserve(lines.size());
            int carryGap = -1;
            S invP; std::vector<int> invPm;
            for (size_t i = 0; i < lines.size(); ++i) {
                if ((pn[i] == 2 && killDeco) || (pn[i] == 1 && killPure)) {
                    R.pageNumLines++;
                    keepInvisible(lines[i], kept, invP, invPm);
                    if (carryGap < 0) carryGap = lines[i].gap;
                    continue;
                }
                Line L = std::move(lines[i]);
                takePending(L, invP, invPm);
                if (carryGap >= 0) {
                    // 쪽이 넘어가며 끊긴 문장이면 이어 붙을 수 있게 빈 줄을 없앰
                    bool prevOpen = !kept.empty() && endKind(kept.back().t) == 0;
                    L.gap = prevOpen ? 0 : std::max(carryGap, L.gap);
                    L.afterJunk = true;
                    carryGap = -1;
                }
                kept.push_back(std::move(L));
            }
            if (!invP.empty()) { Line L; L.t = invP; L.m = invPm; kept.push_back(std::move(L)); }
            lines.swap(kept);
        }
    }
    R.textLines = (int)lines.size();
    auto lineBreak = [](C c) { return c == '\r' || c == '\n' || c == 0x2028 || c == 0x2029 || c == 0x85 || c == 0x0C; };
    auto addBreaks = [&](TM& out, size_t a, size_t b) {
        for (size_t i = a; i < b; ++i) if (lineBreak(in[i])) {
            if (in[i] == '\r' && i + 1 < b && in[i + 1] == '\n') ++i;
            out.add(U'\n', (int)i);
        }
    };
    if (lines.empty()) {
        TM out;
        if (preserve && R.junkLines == 0 && R.pageNumLines == 0 && R.htmlFixes == 0) addBreaks(out, 0, in.size());
        if (rep) *rep = R;
        if (outMap) outMap->swap(out.m);
        return out.t;
    }
    const int n = (int)lines.size();
    std::vector<std::pair<Line*, long>> longCand;  // 마침표 없이 쓴 긴 회차 줄 후보 (v2.5.9)
    for (auto& L : lines) {
        L.sym = isSymbolLine(L.t); L.head = !L.sym && (isHeading(L.t, L.w) || (g_series && L.w <= 100 && g_series->match(L.t)));  // 반복 회차 줄도 제목 (v2.6.1)
        // 문장으로 쓴 긴 회차 제목 한 줄: "제1장. 일요일 오후, 그는 …했다." (번호 바로 뒤에 마침표·쌍점) (v2.5.8)
        // 마침표 없이 "제1장 일요일 오후, …"로 쓴 것은 같은 꼴의 회차 줄이 글에 여럿(서로 다른 번호 2개 이상)일 때만 (v2.5.9)
        //  — "제2장 분량의 원고를 넘겼다." 같은 본문 한 줄을 제목으로 보지 않게
        if (!L.head && !L.sym && L.w <= 240) {
            S v = visText(L.t);
            size_t a = 0; while (a < v.size() && isWS(v[a])) ++a;
            size_t mlen; bool strong;
            if (chapLead(v, a, mlen, strong) && a + mlen + 1 < v.size()) {
                size_t p = a + mlen;
                bool punct = (v[p] == '.' || v[p] == ':' || v[p] == 0xFF1A || v[p] == 0x3002) && isWS(v[p + 1]);
                bool plain = isWS(v[p]) || (strong && isHan(v[p]) && chapIn(v[p - 1], U"章話话回"));  // "第1章周日午后…"처럼 붙여 쓴 중국어 제목 (第二節下課… 같은 본문 문장 제외, v2.6.1)
                if (punct || plain) {
                    // 제목 안에서 문장이 끝나고 다음 글이 이어지면 제목 줄이 아니라 본문이 붙은 줄 (한 줄로 이어진 글 등).
                    // 중국어·일본어는 띄어쓰기 없이 이어지므로 。！？ 뒤에 글이 더 있으면 (닫는 따옴표 제외)
                    bool inner = false;
                    for (size_t k = p + 1; k + 1 < v.size() && !inner; ++k) {
                        if (isTermChar(v[k]) && isWS(v[k + 1])) inner = true;
                        else if ((v[k] == 0x3002 || v[k] == 0xFF01 || v[k] == 0xFF1F) && !isWS(v[k + 1]) && !isCloseQuote(v[k + 1]) && !isTermChar(v[k + 1])) inner = true;
                    }
                    if (!inner) {
                        if (punct || strong) L.head = L.chapLong = true;
                        else { ChapMark cm; if (parseChap(v, cm) && cm.numeric) longCand.push_back({&L, cm.num}); }
                    }
                }
            }
        }
    }
    {   // 마침표 없는 긴 회차 줄: 서로 다른 번호가 2개 이상이면 회차 제목들로 봄
        std::vector<long> nums;
        for (auto& c : longCand) nums.push_back(c.second);
        std::sort(nums.begin(), nums.end());
        nums.erase(std::unique(nums.begin(), nums.end()), nums.end());
        if (nums.size() >= 2 || g_chapDistinct >= 2) for (auto& c : longCand) c.first->head = c.first->chapLong = true;
    }

    // 목록·기록형 글 (접속 기록, 표처럼 칸을 나눈 줄, 같은 말로 시작하는 줄이 이어지는 목록):
    // 한 줄이 한 항목이므로 줄을 합치거나 문장마다 나누지 않고 원문 줄 그대로 둠
    bool listLike = false;
    if (n >= 3) {
        auto firstTok = [&](const S& t) {
            S v = visText(t); size_t a = 0;
            while (a < v.size() && isWS(v[a])) ++a;
            size_t b = a; while (b < v.size() && !isWS(v[b])) ++b;
            return v.substr(a, b - a);
        };
        auto fields = [&](const S& t) {
            int f = 0;
            for (size_t k = 0; k < t.size(); ++k) {
                if (t[k] == '\t') f++;
                else if (k + 2 < t.size() && t[k] == ' ' && t[k + 2] == ' ' && (t[k + 1] == '/' || t[k + 1] == '|')) f++;
            }
            return f;
        };
        auto dateStart = [&](const S& t) {  // 2026-10-02 / 2026.10.02 / 12:30 으로 시작
            S v = visText(t); size_t a = 0;
            while (a < v.size() && isWS(v[a])) ++a;
            size_t d = a; while (d < v.size() && v[d] >= '0' && v[d] <= '9') ++d;
            if (d == a || d >= v.size()) return false;
            if ((d - a == 4) && (v[d] == '-' || v[d] == '.' || v[d] == '/')) return true;
            return d - a <= 2 && v[d] == ':' && d + 2 < v.size() && v[d + 1] >= '0' && v[d + 1] <= '9';
        };
        auto speaker = [&](const S& t) {  // 대본·대화 기록: "민수: 대사" "민수 : 대사"
            S v = visText(t); size_t a = 0;
            while (a < v.size() && isWS(v[a])) ++a;
            size_t k = a;
            while (k < v.size() && k - a <= 10 && (isHangulSyl(v[k]) || isAsciiAlpha(v[k]) || isDigit(v[k]))) ++k;
            if (k == a || k - a > 10) return false;
            if (k < v.size() && v[k] == ' ') ++k;
            return k + 1 < v.size() && (v[k] == ':' || v[k] == 0xFF1A) && (v[k + 1] == ' ' || !isDigit(v[k + 1]));
        };
        int rec = 0, same = 0;
        S prevTok;
        for (int i = 0; i < n; ++i) {
            if (fields(lines[i].t) >= 2 || dateStart(lines[i].t) || speaker(lines[i].t)) rec++;
            S tok = firstTok(lines[i].t);
            if (i > 0 && !tok.empty() && tok == prevTok && endKind(lines[i - 1].t) != 2) same++;
            prevTok = tok;
        }
        listLike = rec * 10 >= n * 6 || (same * 10 >= (n - 1) * 6 && same >= 3);
    }
    R.listLike = listLike;
    if (listLike) for (auto& L : lines) L.head = false;  // 목록의 "- 항목", "[항목]" 줄도 같은 항목으로
    for (int i = 0; i < n; ++i) {   // 태그 줄: 앞뒤 본문과 잇지 않고, 끊긴 태그 값만 이음 (v2.11.0)
        if (isTagLine(lines[i].t)) lines[i].tag = 1;   // 이름만 있는 줄("[태그]") 아래의 값은 한 줄로 합치지 않고 따로 둠
        else if (i && lines[i - 1].tag == 1 && lines[i].gap == 0 && tagNameOnly(lines[i - 1].t) && isTagMore(lines[i - 1].t, lines[i].t)) lines[i].tag = 1;
        else if (i && lines[i - 1].tag && lines[i].gap == 0 && isTagMore(lines[i - 1].t, lines[i].t)) lines[i].tag = 2;
    }

    // Completed, unpadded prose with heterogeneous lengths and existing
    // paragraph gaps is not a double-spaced physical wrap. Require positive
    // damage evidence before inferring missing paragraph boundaries.
    int completedRows=0, plainRows=0, paddedRows=0;
    std::map<int,int> rowWidths;
    for(const auto& L:lines){
        if(L.head||L.sym)continue;
        ++plainRows; completedRows+=endKind(L.t)==2;
        paddedRows+=L.lead>0||L.trail;
        ++rowWidths[L.w];
    }
    int concentrated=0;
    for(const auto& q:rowWidths){
        int count=0;for(auto it=rowWidths.lower_bound(q.first-2);it!=rowWidths.end()&&it->first<=q.first+2;++it)count+=it->second;
        concentrated=std::max(concentrated,count);
    }
    const bool establishedSource=context&&context->established();
    const bool establishedLayout=establishedSource||(opt.joinMode==0&&opt.spaceMode==0&&opt.collapseSp&&plainRows>=40&&completedRows*100>=plainRows*90&&
        paddedRows*100<=plainRows*5&&concentrated*100<plainRows*30);
    // 2) 빈 줄 구조
    int c0 = 0, c1 = 0;
    for (int i = 1; i < n; ++i) { if (lines[i].gap == 0) c0++; else if (lines[i].gap == 1) c1++; }
    int tot = n - 1;
    bool dbl = false;
    if (!preserve && opt.blankMode == 2) dbl = !establishedLayout;
    else if (!preserve && opt.blankMode == 0 && !establishedSource) dbl = tot >= 6 && c1 >= tot * 0.6 && c0 * 10 <= tot;  // 거의 모든 줄 사이가 빈 줄 (빈 줄 없는 줄바꿈이 섞여 있으면 아님)
    std::vector<char> brk(n, 1);  // i번 줄 앞이 문단 경계인가
    for (int i = 1; i < n; ++i) brk[i] = dbl ? (lines[i].gap >= 2) : (lines[i].gap >= 1);
    // 글 일부만 "줄마다 빈 줄"로 끊긴 경우: 글 전체로는 판정되지 않으므로 구간별로 찾음.
    // 빈 줄을 사이에 둔 줄들이 이어지는 구간에서, 둘레(앞뒤 12줄)의 줄 끝이 문장 중간에서 끊긴 것이 많으면
    // 그 구간의 빈 줄 1개는 문단 구분이 아니라 끊긴 줄 사이로 봄 (끝난 문장 뒤의 빈 줄은 그대로 문단 구분)
    int zoneGaps = 0;
    if (!preserve && !dbl && opt.blankMode == 0 && opt.joinMode == 0 && !listLike && !establishedSource) {
        const int K = 12;
        int s = 0;
        while (s < n) {
            int e = s;
            while (e + 1 < n && lines[e + 1].gap >= 1) ++e;
            if (e - s + 1 >= 6) {
                // k줄 뒤가 빈 줄 1개인 후보와 그중 끝나지 않은 줄의 누적 수
                std::vector<int> pc(e - s + 2, 0), pu(e - s + 2, 0);
                for (int k = s; k <= e; ++k) {
                    bool c = k < e && lines[k + 1].gap == 1 && !lines[k].head && !lines[k].sym;
                    pc[k - s + 1] = pc[k - s] + (c ? 1 : 0);
                    pu[k - s + 1] = pu[k - s] + (c && endKind(lines[k].t) == 0 ? 1 : 0);
                }
                for (int k = s; k < e; ++k) {
                    if (lines[k + 1].gap != 1) continue;
                    int a = std::max(s, k - K) - s, b = std::min(e, k + K + 1) - s;
                    int c = pc[b] - pc[a], u = pu[b] - pu[a];
                    if (c >= 4 && u >= 3 && u * 10 >= c * 3) lines[k].dz = true;
                }
            }
            s = e + 1;
        }
    }
    // 빈 줄 없이 이어진 줄 묶음의 크기
    for (int i = 0; i < n;) {
        int j = i + 1;
        while (j < n && lines[j].gap == 0) ++j;
        for (int k = i; k < j; ++k) lines[k].run = j - i;
        i = j;
    }
    // 같은 짧은 줄이 두 번 잇달아 나오면 제목 ("내 몸과의 생소한 만남" / "내 몸과의 생소한 만남")
    // 끊긴 구간의 첫 줄이 짧고 문장이 끝나지 않았으며 조사·쉼표로 끝나지도 않으면 제목
    if (!listLike) {
        static const S contEnd = U"게서로를을이가은는의와과고며면도만께에한인된던할및든나랑";
        for (int i = 0; i + 1 < n; ++i) {
            const Line &a = lines[i], &b = lines[i + 1];
            if (a.sym || b.sym || a.w > 40 || endKind(a.t) != 0 || isOpenQuote(firstVis(a.t))) continue;
            if (visText(a.t) == visText(b.t)) { lines[i].head = lines[i + 1].head = true; continue; }
            bool zoneStart = a.dz && (i == 0 || !(lines[i - 1].dz && a.gap == 1));
            C x = lastVis(a.t);
            if (zoneStart && !a.head && x != ',' && x != 0xFF0C && !(isHangulSyl(x) && contEnd.find(x) != S::npos) &&
                (i == 0 || endKind(lines[i - 1].t) != 0 || lines[i - 1].head || lines[i - 1].sym))
                lines[i].head = true;
        }
    }
    // 끊긴 줄 구간 확정: 끝나지 않은 줄들이 이어지다 문장부호로 끝나는 줄(~다. ~가? 등)에서 마무리되어야 끊긴 글.
    // 끝내 문장이 끝나지 않는 짧은 줄들(빈 줄 사이에 쓴 시·노래 가사 등)은 그대로 둠
    for (int i = 0; i < n; ++i) {
        if (!lines[i].dz) continue;
        auto open = [&](int k) { return lines[k].dz && !lines[k].head && !lines[k].sym && endKind(lines[k].t) == 0 && k + 1 < n && lines[k + 1].gap == 1; };
        if (!open(i)) { lines[i].dz = false; continue; }
        int j = i;
        while (j < n && open(j)) ++j;  // j: 사슬의 마지막 줄 (여기서 문장이 끝나야 함)
        bool ok = j < n && j - i <= 10 && !lines[j].head && !lines[j].sym && endKind(lines[j].t) == 2;
        for (int k = i; k < j; ++k) lines[k].dz = ok;
        if (j < n) lines[j].dz = false;
        i = j;
    }
    for (int i = 1; i < n; ++i) if (lines[i - 1].dz && lines[i].gap == 1) { brk[i] = 0; zoneGaps++; }
    // 빈 줄로 문단을 나누고, 문단 안에서는 줄만 바꾼 글: 문단 안의 줄바꿈은 결과에서도 줄바꿈만 (빈 줄 없이)
    // (끊긴 줄 사이로 본 빈 줄은 문단 구분으로 세지 않음)
    int blankSeps = 0;
    for (int i = 1; i < n; ++i) if (lines[i].gap >= 1 && brk[i]) blankSeps++;
    bool blockStyle = establishedSource||(!dbl && blankSeps >= 2 && blankSeps >= (tot - zoneGaps) * 0.15 && c0 >= 2);
    // A document can contain corrupted and already sentence-formatted
    // regions together. Measure the local original layout once, instead of
    // letting the document-wide wrap policy turn existing sentence lines
    // into paragraph separators on the next invocation.
    std::vector<char> localSentenceLine(n,0);
    if(!preserve&&opt.splitMode==1&&opt.joinMode==0&&opt.spaceMode==0&&opt.collapseSp&&n>=40&&!establishedLayout){
        struct LayoutCount{int plain=0,complete=0,pad=0,single=0,blank=0;};
        std::vector<LayoutCount> prefix(n+1);
        for(int k=0;k<n;++k){
            prefix[k+1]=prefix[k];auto& p=prefix[k+1];const auto& l=lines[k];
            if(l.head||l.sym)continue;
            ++p.plain;p.complete+=endKind(l.t)==2;p.pad+=l.lead>0||l.trail;
            p.single+=l.gap==0;p.blank+=l.gap>=1;
        }
        for(int k=1;k<n;++k){
            if(lines[k].gap||lines[k-1].head||lines[k].head||lines[k-1].sym||lines[k].sym||
               endKind(lines[k-1].t)!=2||endKind(lines[k].t)!=2)continue;
            auto a=prefix[std::max(0,k-12)],b=prefix[std::min(n,k+13)];
            int count=b.plain-a.plain;
            if(count>=12&&(b.complete-a.complete)*100>=count*80&&b.pad==a.pad&&
               b.single-a.single>=3&&b.blank-a.blank>=3)localSentenceLine[k]=1;
        }
    }

    // 3) 고정폭 줄바꿈 감지
    std::vector<int> ws;
    for (int i = 0; i + 1 < n; ++i) if (!brk[i + 1]) ws.push_back(lines[i].rw);
    int N = (int)ws.size();
    bool cut = false, ragged = false;
    int W = 0;
    int CW = 0;  // 글자 수로 자른 글의 한 줄 글자 수 (0 = 폭으로 자른 글)
    auto ccOf = [](const Line& L) {  // 줄의 글자 수 (보이지 않는 글자는 빼고, 앞뒤 공백 포함)
        int c = 0;
        for (C x : L.t) if (!isInvisible(x)) c++;
        return c + (L.lead > 0 ? L.lead : 0) + (L.trail ? 1 : 0);
    };
    auto atLimit = [&](const Line& L, int slack) { return CW ? ccOf(L) >= CW - slack : L.rw >= W - slack; };
    // 한글·한자·가나가 (거의) 없는 글(영어·유럽어)은 낱말 단위로 넘기므로 줄이 적어도 글자 단위로 보지 않음
    bool westText = false;
    {
        size_t cjk = 0, lat = 0;
        for (int i = 0; i + 1 < n; ++i) {
            if (brk[i + 1]) continue;
            for (C c : lines[i].t) { if (isHangul(c) || isKanaHan(c)) cjk++; else if (isUpperWest(c) || isLowerWest(c)) lat++; }
        }
        westText = lat >= 100 && cjk * 50 < lat;
    }
    if (N >= 8) {
        std::map<int, int> hist;
        for (int w : ws) if (w >= 16) hist[w]++;
        int best = 0, bestM = 0;
        for (auto& kv : hist) {
            int s = kv.second + (hist.count(kv.first - 1) ? hist[kv.first - 1] : 0);
            if (s > best || (s == best && kv.first > bestM)) { best = s; bestM = kv.first; }
        }
        if (bestM >= 16 && best >= N * 0.35) {
            cut = true; W = bestM;
            // 글자 단위로 자른 글(옛 모바일 txt)은 꽉 찬 줄이 거의 모두 W 또는 W-1에서 끝나지만,
            // 낱말 단위로 넘긴 글(영문 소설 등)은 W 근처에 넓게 퍼짐. 넓게 퍼졌으면 낱말 단위로 봄
            // (글자 단위로 보면 줄을 이을 때 띄어쓰기 없이 붙여 낱말이 붙어 버림: "the" + "foreman" -> "theforeman")
            int big = 0, tightN = 0;
            for (int w : ws) if (w * 4 >= W * 3) { big++; if (w == W || w == W - 1) tightN++; }
            if ((big >= 10 && tightN * 4 < big * 3) || westText) {
                cut = false; ragged = true;
                std::vector<int> sw = ws; std::sort(sw.begin(), sw.end());
                W = std::max(W, sw[(size_t)((sw.size() - 1) * 0.95)]);  // 낱말 단위 글의 한계 폭은 가장 흔한 폭보다 조금 넓음
            }
        }
        else {
            std::vector<int> sw = ws; std::sort(sw.begin(), sw.end());
            int W95 = sw[(size_t)((sw.size() - 1) * 0.95)];
            if (W95 >= 30 && W95 <= 260) {
                int tol = std::max(8, W95 / 5), cnt = 0;
                for (int w : ws) if (w >= W95 - tol) cnt++;
                if (cnt >= N * 0.55) { ragged = true; W = W95; }
            }
        }
        // 글자 수로 자른 글: 한글은 2칸, 공백·숫자·영문은 1칸이라 폭은 퍼지지만 글자 수는 거의 모든 줄이 같음.
        // 이런 글은 낱말 중간에서도 잘리므로 띄어쓰기 없이 이어야 함 ("수" / "진은" -> "수진은")
        if (!cut && !westText) {
            std::map<int, int> hc;
            for (int i = 0; i + 1 < n; ++i) if (!brk[i + 1]) { int c = ccOf(lines[i]); if (c >= 8) hc[c]++; }
            int bs = 0, bc = 0;
            for (auto& kv : hc) {
                int s = kv.second + (hc.count(kv.first - 1) ? hc[kv.first - 1] : 0);
                if (s > bs || (s == bs && kv.first > bc)) { bs = s; bc = kv.first; }
            }
            if (bc >= 10 && bs >= N * 0.35) {
                int big = 0, tightN = 0;
                for (int i = 0; i + 1 < n; ++i) {
                    if (brk[i + 1]) continue;
                    int c = ccOf(lines[i]);
                    if (c * 4 >= bc * 3) { big++; if (c == bc || c == bc - 1) tightN++; }
                }
                if (big >= 10 && tightN * 4 >= big * 3) { cut = true; ragged = false; CW = bc; W = 0; }
            }
        }
    }
    // 폭으로 자른 글로 봤어도, 글자 수로 세었을 때 같은 길이의 줄이 더 많으면 글자 수로 자른 글
    // (일본어·중국어처럼 전각 글자와 반각 공백이 섞인 글을 글자 수로 끊으면 폭이 조금씩 달라짐)
    if (cut && !CW && !westText) {
        std::map<int, int> hc, hw;
        for (int i = 0; i + 1 < n; ++i) if (!brk[i + 1]) { hc[ccOf(lines[i])]++; hw[lines[i].rw]++; }
        int bc = 0, bs = 0;
        for (auto& kv : hc) { if (kv.first < 10) continue; int s2 = kv.second + (hc.count(kv.first - 1) ? hc[kv.first - 1] : 0); if (s2 > bs) { bs = s2; bc = kv.first; } }
        int ws2 = hw[W] + (hw.count(W - 1) ? hw[W - 1] : 0);
        if (bc && bs > ws2 && bs >= 8) { CW = bc; W = 0; }
    }
    // 문단마다 따로 끊은 글(옛 모바일 txt에서 흔함): 짧은 문단이 많아 꽉 찬 줄의 비율은 낮지만,
    // 가장 긴 줄 길이(±1)에 서로 다른 여러 줄이 몰려 있고 그보다 긴 줄은 하나도 없음 — 저절로 쓴 글에서는 드문 모양.
    // 목차·구분 줄처럼 길이를 맞춘 줄과 헷갈리지 않게, 그 줄들 상당수가 한글 낱말 중간(한글 글자)에서 끝나야 함
    int untermN = 0;  // 문장이 끝나지 않은 채 다음 줄로 넘어간 줄 수 (끊긴 글이면 많음 — 적으면 아래 판단을 건너뜀)
    if (!cut && !ragged && !westText && N >= 8)
        for (int i = 0; i + 1 < n && untermN < 3; ++i) if (!brk[i + 1] && !lines[i].sym && endKind(lines[i].t) == 0) untermN++;
    if (!cut && !ragged && !westText && N >= 8 && untermN >= 3) {
        std::vector<int> ccv(n, 0);  // 줄마다 글자 수 (한 번만 셈)
        for (int i = 0; i + 1 < n; ++i) if (!brk[i + 1] && !lines[i].sym) ccv[i] = ccOf(lines[i]);
        auto tryTop = [&](bool byW, int minV, int& top) {
            top = 0;
            for (int i = 0; i + 1 < n; ++i) if (!brk[i + 1] && !lines[i].sym) top = std::max(top, byW ? lines[i].rw : ccv[i]);
            if (top < minV) return 0;
            int cnt = 0, hgEnd = 0;
            for (int i = 0; i + 1 < n; ++i) {
                if (brk[i + 1] || lines[i].sym) continue;
                if ((byW ? lines[i].rw : ccv[i]) < top - 1) continue;
                cnt++;
                if (isHangulSyl(lastVis(lines[i].t))) hgEnd++;
            }
            if (cnt < 8 || cnt * 100 < N * 4 || hgEnd * 10 < cnt * 3) return 0;
            std::vector<const S*> seen;  // 서로 다른 줄인가 (같은 구분 줄이 되풀이된 것이 아님)
            for (int i = 0; i + 1 < n && seen.size() < 6; ++i) {
                if (brk[i + 1] || lines[i].sym) continue;
                if ((byW ? lines[i].rw : ccv[i]) < top - 1) continue;
                bool dup = false;
                for (const S* q : seen) if (*q == lines[i].t) { dup = true; break; }
                if (!dup) seen.push_back(&lines[i].t);
            }
            return (cnt >= 8 && seen.size() >= 6 && cnt * 100 >= N * 4 && hgEnd * 10 >= cnt * 3) ? cnt : 0;
        };
        int topW, topC;
        int nW = tryTop(true, 16, topW), nC = tryTop(false, 10, topC);
        if (nW && nW >= nC) { cut = true; W = topW; }
        else if (nC) { cut = true; CW = topC; W = 0; }
    }
    // 글자 단위로 자른 글로 봤어도, 실제로는 낱말 단위로 넘긴 좁은 글이면 띄어쓰기를 넣어 이음
    if (cut && !westText) {
        int top = 0, topW = 0; WrapVote v;
        for (int i = 0; i + 1 < n; ++i) if (!brk[i + 1] && !lines[i].sym && !lines[i].head) { top = std::max(top, CW ? ccOf(lines[i]) : lines[i].rw); topW = std::max(topW, lines[i].rw); }
        int lim = CW ? CW : W;
        if (top <= lim + 1) for (int i = 0; i + 1 < n; ++i) {
            if (brk[i + 1] || lines[i].sym || lines[i].head || endKind(lines[i].t) != 0 || !isHangulSyl(lastVis(lines[i].t))) continue;
            int f = 0; for (C c : lines[i + 1].t) { if (isWS(c)) break; if (!isInvisible(c)) f += CW ? 1 : cw(c); }
            v.add(CW ? ccOf(lines[i]) : lines[i].rw, f, top);
        }
        if (v.word()) { cut = false; ragged = true; W = topW; CW = 0; }
    }
    // 폭이 같은 줄이 많아도 그 줄들이 대부분 문장 끝(~다.)에서 끝나면 잘린 글이 아니라 이미 정리된 글
    if (cut || ragged) {
        int full = 0, ended = 0;
        for (int i = 0; i + 1 < n; ++i) {
            if (brk[i + 1] || !atLimit(lines[i], 1)) continue;
            full++;
            if (endKind(lines[i].t) == 2) ended++;
        }
        if (full >= 4 && ended * 10 >= full * 6) { cut = ragged = false; W = 0; CW = 0; }
    }
    if (listLike) { cut = ragged = false; W = 0; CW = 0; }
    bool wrap = cut || ragged;
    // a 줄이 "꽉 찬" 줄인가: 다음 줄 첫 글자/첫 단어가 a 뒤에 들어갈 자리가 없었으면 강제로 넘어간 것
    auto isFull = [&](const Line& a, const Line* b) {
        if (cut) {
            if (CW) return ccOf(a) >= CW - 1;
            if (a.rw >= W - 1) return true;
            if (b && !b->t.empty()) return a.rw + cw(b->t[0]) + (b->lead > 0 ? 1 : 0) > W;
            return false;
        }
        if (ragged) {
            if (a.rw >= W - 1) return true;
            if (b) {
                int fw = 0;
                for (C c : b->t) { if (c == ' ') break; fw += cw(c); }
                return a.rw + 1 + fw > W;
            }
            return false;
        }
        return false;
    };

    // 고정폭으로 꽉 찬 줄은 제목이 아니라 잘린 본문
    // (문장으로 쓴 긴 회차 제목이 줄바꿈 폭보다 길면 잘린 줄일 수 없으므로 제목 그대로: v2.5.8)
    //  문장 끝(…했다.)으로 끝난 제목 줄도 그 뒤에서 끊긴 것이 아니므로 제목 그대로)
    auto overWidth = [&](const Line& L) { return L.chapLong && (endKind(L.t) == 2 || (CW ? ccOf(L) > CW + 2 : L.rw > W + 2)); };
    if (wrap) for (int i = 0; i + 1 < n; ++i) if (lines[i].head && !brk[i + 1] && atLimit(lines[i], 2) && !overWidth(lines[i])) lines[i].head = false;
    // 꽉 찬 줄에서 문장이 끝나지 않고 넘어온 줄도 제목이 아니라 문단의 뒷부분
    // ("…like you the best of the" / "party.\"", "…for the observer" / "--excellent for…", "…in the year" / "1887 I …")
    if (wrap)
        for (int i = 1; i < n; ++i) {
            const Line& a = lines[i - 1];
            if (lines[i].head && !brk[i] && !a.head && !a.sym && endKind(a.t) == 0 && isFull(a, &lines[i])) lines[i].head = false;
        }
    bool firstGuessHead = false;
    // 첫 줄이 짧고 끝나지 않은 글이면 제목으로 봄 (단, 고정폭으로 꽉 찬 줄은 본문이 잘린 것)
    if (n > 1 && !lines[0].sym && !lines[0].head && lines[0].w <= 40 && endKind(lines[0].t) == 0 &&
        !isOpenQuote(firstVis(lines[0].t)) && lastVis(lines[0].t) != ',' && lastVis(lines[0].t) != 0xFF0C &&  // 대사 첫 줄·쉼표로 끝난 줄은 제목 아님
        !(wrap && isFull(lines[0], &lines[1])) && (lines[0].w <= 30 || lines[1].gap >= 1))
        lines[0].head = firstGuessHead = true;
    // 회차 번호만 있는 줄("제2장", "3화", "[Chapter 4]") 다음 줄의 짧은 부제: 본문에 이어 붙이지 않고 제목으로 묶음 (v2.5.8)
    // 부제로 보는 줄: 짧고(30자 안), 문장부호로 끝나지 않고, 대사·목록·조사로 끝난 줄·"…했다"로 끝난 줄이 아님.
    // 번호 줄과 빈 줄 없이 붙어 있거나(줄마다 빈 줄인 글 포함), 빈 줄을 사이에 두고 그 뒤도 빈 줄로 떨어져 있어야 함
    if (!listLike) {
        static const S contEnd = U"게서로를을이가은는의와과고며면도만께에한인된던할및든나랑";
        for (int i = 0; i + 1 < n; ++i) {
            const Line &a = lines[i], &b = lines[i + 1];
            if (!a.head || a.sym || b.sym || a.subT) continue;
            S av = visText(a.t);
            ChapMark ca;
            if (!parseChap(av, ca) || ca.sub < ca.subEnd) continue;  // 번호(와 괄호·부호)만 있는 줄
            S bv = visText(b.t);
            ChapMark cb;
            if (parseChap(bv, cb)) continue;                          // 다음 줄도 회차 (목차)
            if (!ca.numeric && echoesChapNo(bv, ca.num)) continue;    // "【山河篇】02" 다음 "02｜제목": 자기 번호를 가진 제목 줄 (합치지 않음, v2.6.1)
            size_t vis = 0;
            for (C c : bv) if (!isWS(c)) vis++;
            C x = lastVis(bv);
            bool apart = i + 2 >= n || lines[i + 2].gap >= 1;  // 부제 줄 뒤가 빈 줄: 문장이 이어지는 줄이 아님 ("낯선 곳에서" 같은 부제도 됨)
            if (vis == 0 || vis > 30 || b.w > 60 || endKind(bv) != 0 || isOpenQuote(firstVis(bv)) || x == ',' || x == 0xFF0C ||
                (!apart && isHangulSyl(x) && contEnd.find(x) != S::npos) || sentenceTail(bv) || isListItemStart(b.t) || isTableRow(b.t))
                continue;
            bool near = !brk[i + 1] || (b.gap == 1 && (i + 2 >= n || lines[i + 2].gap >= 1));
            if (!near) continue;
            if (wrap && (atLimit(b, 2) || (i + 2 < n && !brk[i + 2] && isFull(b, &lines[i + 2])))) continue;  // 고정폭으로 잘린 본문
            lines[i + 1].head = true;
            lines[i + 1].subT = true;
        }
    }

    // 4) 들여쓰기 = 문단 시작?
    int indentMin = cut ? 2 : 1, ci = 0;
    for (int i = 1; i < n; ++i) if (lines[i].lead >= indentMin) ci++;
    bool indentMarks = ci >= 3 && ci >= tot * 0.03 && ci <= tot * 0.7;
    if (cut && indentMarks) {
        // 고정폭 글에서 들여쓴 줄 바로 앞 줄이 꽉 차 있으면 들여쓰기가 아니라 잘림 공백
        int shortBefore = 0, cnt = 0;
        for (int i = 1; i < n; ++i) if (lines[i].lead >= indentMin && !brk[i]) { cnt++; if (!isFull(lines[i - 1], &lines[i])) shortBefore++; }
        if (cnt > 0 && shortBefore < cnt * 0.4) indentMarks = false;
    }
    // 들여쓰기가 문단 시작인지는 그 줄 둘레(앞뒤 30줄)로 판단 (v2.9.1): 같은 글을 일부만 붙여넣어도 파일 속과 같은 판단.
    // (글 전체 비율로 정하면 망가진 글의 일부분과 전체에서 판정이 뒤집혀 줄 잇기 결과가 달라졌음)
    std::vector<char> indentAt(n, 0);
    if (!cut) {
        std::vector<int> pi(n + 1, 0);
        for (int i = 0; i < n; ++i) pi[i + 1] = pi[i] + (i > 0 && lines[i].lead >= indentMin ? 1 : 0);
        const int W = 30;
        for (int i = 1; i < n; ++i) {
            int a = std::max(1, i - W), b = std::min(n, i + W + 1);
            int c = pi[b] - pi[a], t = b - a;
            indentAt[i] = c >= 3 && c >= t * 0.03 && c <= t * 0.7;
        }
    } else for (int i = 1; i < n; ++i) indentAt[i] = indentMarks;

    // 5) 끊긴 줄이 많은가
    int cand = 0, unterm = 0;
    for (int i = 0; i + 1 < n; ++i) {
        if (brk[i + 1] || lines[i].head || lines[i].sym) continue;
        cand++;
        if (endKind(lines[i].t) == 0) unterm++;
    }
    bool joinAllowed = opt.joinMode == 0 && (cand < 10 || unterm >= cand * 0.15);
    // 글 전체로는 끊긴 줄이 적어도, 끊긴 줄이 몰려 있는 구간(앞뒤 15줄 안팎)은 이음
    if (opt.joinMode == 0 && !listLike) {
        std::vector<int> ci2;
        for (int i = 0; i + 1 < n; ++i) if (!brk[i + 1] && !lines[i].head && !lines[i].sym) ci2.push_back(i);
        int m = (int)ci2.size();
        std::vector<int> pu(m + 1, 0);
        for (int k = 0; k < m; ++k) pu[k + 1] = pu[k] + (endKind(lines[ci2[k]].t) == 0 ? 1 : 0);
        const int K = 15;
        for (int k = 0; k < m; ++k) {
            int a = std::max(0, k - K), b = std::min(m, k + K + 1);
            int c = b - a, u = pu[b] - pu[a];
            if (u >= 3 && u * 10 >= c * 3) lines[ci2[k]].lj = true;
        }
    }

    // 머리글·출처처럼 문장이 아닌 줄: "제목 - 작가" 줄, 주소(URL)로 끝나는 줄
    auto notSentence = [&](const Line& L) {
        if (L.w > 60) return false;
        S v = visText(L.t);
        if (endKind(v) == 2) return false;
        if (v.find(U" - ") != S::npos || v.find(U" – ") != S::npos || v.find(U" — ") != S::npos) return true;
        size_t sp = v.find_last_of(U' ');
        S last = sp == S::npos ? v : v.substr(sp + 1);
        return startsWithCI(last, "http") || startsWithCI(last, "www.");
    };
    auto shouldJoin = [&](const Line& a, const Line& b) {
        if (opt.joinMode == 1 || listLike) return false;
        {   // 줄 전체가 문장부호 하나뿐: "뻗었다\n." / "안녕\n?"
            bool allP = !b.t.empty() && b.t.size() <= 3;
            for (C c : b.t) if (!(c == '.' || c == '!' || c == '?' || c == 0x201D || c == 0x2019 || c == '"' || c == 0x300D || c == 0x300F)) allP = false;
            if (allP && !a.sym && !(b.t.size() >= 2 && b.t[0] == '.' && b.t[1] == '.')) return true;
        }
        if (a.sym && b.sym) {  // "* *" / "*" 처럼 쪼개진 구분선만 이음 (v2.5.8: 온전한 구분선 두 줄 "-----" / "-----"은 따로 둠)
            // Vertical box strokes and corners occupy distinct physical
            // rows, not fragments of a decorative horizontal divider.
            auto frame=[](const S& t){return std::any_of(t.begin(),t.end(),[](C c){
                return (c>=0x2502&&c<=0x2503)||(c>=0x2506&&c<=0x2507)||
                       (c>=0x250a&&c<=0x254b)||(c>=0x2551&&c<=0x256c)||
                       (c>=0x256d&&c<=0x2570)||c==0x2575||c==0x2577||c==0x2579||c==0x257b||c==0x257d||c==0x257f;
            });};
            if(frame(a.t)||frame(b.t))return false;
            auto marks = [](const S& t) { int k = 0; for (C c : t) if (!isWS(c) && !isInvisible(c)) k++; return k; };
            return marks(a.t) <= 2 || marks(b.t) <= 2;
        }
        if (a.sym || b.sym || a.head || b.head) return false;
        if (isTableRow(a.t) || isTableRow(b.t)) return false;  // 표 줄은 잇지 않음
        // 새 목록 항목은 앞 줄에 잇지 않음. 숫자 번호("1. ")는 끊긴 문장 속 숫자일 수 있으니
        // 앞 줄도 목록 항목이거나 문장이 끝났을 때만
        if (isListItemStart(b.t) && (!isDigit(firstVis(visText(b.t))) || isListItemStart(a.t) || endKind(a.t) != 0)) return false;
        if (!wrap && (notSentence(a) || notSentence(b))) return false;
        if (!wrap) {
            // 줄표로 감싼 시스템 문구, 쌍점으로 끝난 줄(…선택해 주세요: / 사우), "이름: 값" 항목 줄끼리는 작가가 일부러 나눈 줄
            if (isDashFramed(a.t) || isDashFramed(b.t)) return false;
            C xa = lastVis(a.t);
            if (xa == ':' || xa == 0xFF1A) return false;
            if (isFieldLine(a.t) && isFieldLine(b.t)) return false;
        }
        // 가운데 정렬로 쓴 머리말·경고문 등: 둘 다 크게 들여쓴 줄이고 앞 줄이 조사·연결 어미로 끝나면
        // 한 문장이 줄바꿈된 것 ("수험생에게 / 판매, 대여…", "인한 / 결석이…")
        // 그 밖의 글에서도 조사·연결 어미로 끝난 줄은 문장 중간에서 바뀐 것으로 보고 이음
        // (한 줄 = 한 문단인 글, 들여쓰기로 문단을 나눈 글에서도). 짧은 줄(제목 등)은 제외
        if (endKind(a.t) == 0) {
            static const S cont = U"게서로를을이가은는의와과고며면도만께에한인된던할및든나랑";
            C x = lastVis(a.t);
            size_t vis = 0; int words = 1;
            for (size_t k = 0; k < a.t.size(); ++k) {
                C c = a.t[k];
                if (!isInvisible(c) && !isWS(c)) vis++;
                if (isWS(c) && k + 1 < a.t.size() && !isWS(a.t[k + 1])) words++;
            }
            bool centered = a.lead >= 6 && b.lead >= 6;
            S bv = visText(b.t); size_t bl = 0;
            bool bTitle = !bv.empty() && chapterAt(bv, 0, bl);
            if (isHangulSyl(x) && cont.find(x) != S::npos && isLetterDigit(firstVis(b.t)) && !bTitle &&
                (centered ? vis >= 8 : (vis >= 12 && words >= 3)))
                return true;
        }
        if (indentAt[&b - &lines[0]] && b.lead >= indentMin) return false;
        C x = lastVis(a.t), y = firstVis(b.t);
        if (x == ',' || x == 0xFF0C || x == 0x3001) return true;
        // 줄 첫머리가 문장부호: "했다\n." / "그래\n?" / "안녕\n”"
        bool yPunct = y == ',' || y == '!' || y == '?' || y == ')' || y == ']' || y == 0x201D || y == 0x2019 ||
                      y == 0x300D || y == 0x300F || y == 0xFF0C || y == 0x3001 || (y == '.' && (b.t.size() < 2 || b.t[1] != '.'));
        if (yPunct && !b.sym) return true;
        // 여는 따옴표/괄호로 끝난 줄: "“\n안녕"
        if (x == 0x201C || x == 0x2018 || x == 0x300C || x == 0x300E || x == '(' || x == '[') return true;
        // 글 일부만 "줄마다 빈 줄"로 끊긴 구간: 문장이 끝나지 않은 줄은 이음
        if (a.dz && b.gap == 1) return endKind(a.t) == 0;
        if (wrap) {
            if (isFull(a, &b)) return true;
            // 낱말 단위로 넘긴 글은 줄 폭이 고르지 않아(손으로 다듬은 줄, 최대 폭보다 조금 일찍 넘긴 줄) 꽉 찬 줄 검사만으로는
            // 놓치는 곳이 많음: 문장이 끝나지 않은 줄이 거의 꽉 찼거나, 다음 줄이 영문 소문자로 이어지면 이음
            // ("…and sat about" / "ten minutes with him…"). 짧은 줄(시·주소 등)은 그대로 둠
            if (ragged && endKind(a.t) == 0 && !a.head && !b.head) {
                int fw = 0;
                for (C c : b.t) { if (c == ' ') break; fw += cw(c); }
                if (a.rw + 1 + fw > W - std::max(2, W / 12)) return true;
                if (isLowerWest(y) && a.rw * 2 >= W && (isLowerWest(x) || x == ';' || x == ':' || x == '-' || isDashC(x))) return true;
            }
            return false;
        }
        // 빈 줄로 문단을 나눈 글에서 문단 안의 줄바꿈은 작가가 일부러 한 것 (시·노래 가사·편지 등):
        // 조사·연결 어미로 끝난 줄(위에서 처리)만 잇고 나머지는 그대로 둠
        if (blockStyle) {
            // 한 글자만 다음 줄로 넘어간 것("뻗었 / 다.")은 이음
            S bv = visText(b.t); size_t k = 0;
            while (k < bv.size() && isHangulSyl(bv[k])) ++k;
            bool rest = true;
            for (size_t q = k; q < bv.size(); ++q) if (!isTermChar(bv[q]) && !isCloseQuote(bv[q])) rest = false;
            if ((joinAllowed || a.lj) && k == 1 && rest && isHangulSyl(lastVis(a.t)) && endKind(a.t) == 0) return true;
            // 긴 줄(또는 줄 안에서 문장이 끝난 줄)이 문장 중간에서 끊긴 것은 이음 — 짧은 줄만 이어진 시·편지는 그대로
            // 빈 줄 없이 길게(8줄 이상) 이어진 묶음에 끊긴 줄이 몰려 있으면 시·편지가 아니라 끊긴 글
            if (a.lj && a.run >= 8 && b.gap == 0) return endKind(a.t) == 0;
            bool innerEnd = false;
            for (size_t q = 0; q + 1 < a.t.size(); ++q) if (isTermChar(a.t[q]) && isWS(a.t[q + 1])) { innerEnd = true; break; }
            return (joinAllowed || a.lj) && endKind(a.t) == 0 && (a.w >= 30 || innerEnd);
        }
        return (joinAllowed || a.lj) && endKind(a.t) == 0;
    };
    // 다른 언어의 보완은 한글이 없는 텍스트에서만 활성화한다.
    // 한국어(혼합 문서 포함)의 확정된 엔진 경계와 공백 규칙은 그대로 유지.
    const bool foreignDoc = std::none_of(in.begin(), in.end(), [](C c){return isHangul(c);});
    // 줄마다 호흡을 둔 시·노래·목차의 짧은 행을 산문으로 오인하지 않도록
    // 문서 안에 부호로 끝난 충분한 산문 줄이 실제로 있는지 확인.
    int foreignProse=0;
    if(foreignDoc) for(const auto& L:lines) {
        if(L.head||L.sym||L.w<16) continue;
        size_t k=L.t.size();
        while(k&&(isWS(L.t[k-1])||isInvisible(L.t[k-1])||isCloseQuote(L.t[k-1])||isCloseBracket(L.t[k-1]))) --k;
        if(k && isTermChar(L.t[k-1])) ++foreignProse;
    }
    auto foreignSpeaker = [](const Line& L) {
        S t=visText(L.t); size_t k=0;
        while(k<t.size()&&k<12&&(isAsciiAlpha(t[k])||isKanaHan(t[k])||t[k]==U' ')) ++k;
        return k>0 && k<t.size() && (t[k]==U':'||t[k]==0xFF1A);
    };
    auto cjkCommaBoundary = [&](const Line& a,const Line& b) {
        if(foreignProse<2 || foreignSpeaker(a)||foreignSpeaker(b)) return false;
        C x=lastVis(a.t), y=firstVis(b.t);
        if((x!=0xFF0C && x!=0x3001) || !isKanaHan(y)) return false;
        size_t k=a.t.size();
        while(k && (isInvisible(a.t[k-1])||isWS(a.t[k-1]))) --k;
        if(k) --k;
        while(k && (isInvisible(a.t[k-1])||isWS(a.t[k-1]))) --k;
        return k && isKanaHan(a.t[k-1]);
    };
    auto joinSep = [&](const Line& a, const Line& b) -> S {
        if (opt.spaceMode == 1) return U" ";
        if (opt.spaceMode == 2) return U"";
        C x = lastVis(a.t), y = firstVis(b.t);
        if (foreignDoc && cjkCommaBoundary(a,b)) return U"";
        if (x == ',' || x == 0xFF0C || x == 0x3001) return U" ";
        if (y == ',' || y == '.' || y == '!' || y == '?' || y == ')' || y == ']' || y == 0x201D || y == 0x2019 ||
            y == 0x300D || y == 0x300F || y == 0xFF0C || y == 0x3001 ||
            y == 0x3002 || y == 0xFF01 || y == 0xFF1F || y == 0xFF09 || y == 0x3011) return U"";  // 。！？）】
        if ((x == 0x201C || x == 0xAB) && endKind(a.t) == 2) return U" ";  // 닫는 „…“ »…«
        if (x == 0x201C || x == 0x2018 || x == 0x300C || x == 0x300E || x == '(' || x == '[') return U"";
        if (isHangulSyl(x) && isHangulSyl(y) && endKind(a.t) == 0) {
            // 다음 줄이 한 글자(+문장부호)뿐이면 단어가 쪼개진 것: "뻗었\n다."
            size_t k = 0; while (k < b.t.size() && isHangulSyl(b.t[k])) ++k;
            bool rest = true; for (size_t q = k; q < b.t.size(); ++q) if (!isTermChar(b.t[q]) && !isCloseQuote(b.t[q])) rest = false;
            if (k == 1 && rest) return U"";
        }
        if (x == '-' && a.t.size() >= 2 && isAsciiAlpha(a.t[a.t.size() - 2]) && isAsciiAlpha(y)) return U"";
        if (isKanaHan(x) && isKanaHan(y)) return U"";
        if (a.sym && b.sym) return U" ";
        if (a.trail || b.lead > 0) return U" ";
        if (cut) return U"";
        return U" ";
    };

    // 원문 문단 유지에서 짧은 낱말 조각을 보조 판정: 원문 다른 곳의 실제 표기를 참고.
    // 후보 경계만 기록하고 문서 전체 낱말 사전을 만들지 않는다(대용량 메모리 제한).
    std::unordered_map<S, int> together, apart;
    auto edgeWords = [](const Line& a, const Line& b) {
        S av = visText(a.t), bv = visText(b.t);
        size_t start = av.size(), e = 0;
        while (start > 0 && isHangulSyl(av[start - 1])) --start;
        while (e < bv.size() && isHangulSyl(bv[e])) ++e;
        return std::make_pair(av.substr(start), bv.substr(0, e));
    };
    if (preserve && opt.joinMode == 0 && !listLike && !cut) {
        for (int i = 1; i < n && together.size() < 4096; ++i) {
            const Line& a = lines[i - 1]; const Line& b = lines[i];
            if (b.gap || a.trail || b.lead || a.head || b.head || a.sym || b.sym ||
                !isHangulSyl(lastVis(a.t)) || !isHangulSyl(firstVis(b.t))) continue;
            auto [left, right] = edgeWords(a, b);
            if (std::min(left.size(), right.size()) != 1 || left.size() + right.size() > 10) continue;
            together.emplace(left + right, 0);
            apart.emplace(left + U" " + right, 0);
        }
        if (!together.empty()) for (const auto& L : lines) {
            S v = visText(L.t), prev;
            for (size_t i = 0; i < v.size();) {
                if (!isHangulSyl(v[i])) {
                    if (!isWS(v[i])) prev.clear();
                    ++i; continue;
                }
                size_t e = i + 1;
                while (e < v.size() && isHangulSyl(v[e])) ++e;
                if (e - i <= 10) {
                    S word = v.substr(i, e - i);
                    auto it = together.find(word);
                    if (it != together.end() && it->second < 2) ++it->second;
                    if (!prev.empty()) {
                        auto jt = apart.find(prev + U" " + word);
                        if (jt != apart.end()) jt->second = 1;
                    }
                    prev = std::move(word);
                } else prev.clear();
                i = e;
            }
        }
    }
    // 원문 문단 유지에서는 빈 줄과 완료된 문장은 절대 자동 접합하지 않는다.
    // 자동 띄어쓰기: 양쪽에 원래 공백이 없고 낱말 내부라는 근거가 명확할 때만 붙인다.
    auto strongAttach = [&](const Line& a, const Line& b, bool previousJoined) {
        if (a.trail || b.lead || !isHangulSyl(lastVis(a.t)) || !isHangulSyl(firstVis(b.t))) return false;
        S av = visText(a.t), bv = visText(b.t);
        size_t start = av.size();
        while (start > 0 && isHangulSyl(av[start - 1])) --start;
        size_t e = 0; while (e < bv.size() && isHangulSyl(bv[e])) ++e;
        S left = av.substr(start), right = bv.substr(0, e), both = left + right;
        // 같은 원문에서 온전한 표기가 두 번 이상 있고, 떨어진 표기는 없으면 낱말 조각이라는 근거.
        if (preserve && !together.empty()) {
            auto it = together.find(both), jt = apart.find(left + U" " + right);
            if (it != together.end() && it->second >= 2 && jt != apart.end() && jt->second == 0) return true;
        }
        // 흔한 접속 부사 내부 / 활용 어미가 잘린 경우. 임의의 두 낱말을 사전 없이 붙이지 않는다.
        static const S connectives[] = {U"그리고", U"그리곤", U"그러나", U"그런데", U"그러자", U"그러면", U"그러므로",
            U"그렇지만", U"그럼에도", U"하지만", U"따라서", U"더구나", U"게다가", U"그리하여"};
        for (const auto& word : connectives) if (both == word) return true;
        static const S endings[] = {U"았다", U"었다", U"였다", U"았고", U"었고", U"였고",
            U"았으며", U"었으며", U"였으며", U"습니다", U"습니까", U"었지만", U"았지만"};
        if (left.size() >= 2 && e < bv.size() && (a.w >= 24 || previousJoined))
            for (const auto& word : endings) if (right == word) return true;
        // 활용형/명사형 + 조사: 같은 표현이라도 어느 글자에서 줄이 깨졌는지는 제각각이다.
        // 조사 뒤의 서술어까지 확인하고, 독립 낱말(기도, 함 등)과 구별할 근거가 있을 때만 붙임.
        size_t q = e; while (q < bv.size() && isWS(bv[q])) ++q;
        size_t qe = q; while (qe < bv.size() && isHangulSyl(bv[qe])) ++qe;
        S next = bv.substr(q, qe - q);
        static const S doPredicates[] = {U"하다", U"하고", U"하는", U"하며", U"하여", U"하니", U"하면", U"하지",
            U"하자", U"하였", U"합니다", U"한다", U"했", U"해서", U"해도", U"해야", U"해요", U"해보",
            U"되다", U"되고", U"되는", U"되었", U"되어", U"되면", U"되지", U"된다", U"됐"};
        bool doPredicate = next == U"해";
        for (const auto& prefix : doPredicates) if (next.compare(0, prefix.size(), prefix) == 0) { doPredicate = true; break; }
        if ((a.w >= 24 || previousJoined) && doPredicate) {
            if (left.back() == U'기' && (right == U"도" || right == U"만")) return true;
            static const S stems[] = {U"주", U"하", U"보", U"가", U"오", U"되", U"쓰", U"먹", U"읽",
                U"걷", U"듣", U"울", U"웃", U"살", U"앉", U"서", U"쉬", U"타", U"자", U"뛰", U"알",
                U"받", U"맡", U"열", U"닫", U"느끼", U"풍기", U"바라보", U"기다리", U"모르", U"떠오르"};
            if (right == U"기도" || right == U"기만")
                for (const auto& stem : stems) if (left == stem) return true;
        }
        static const S nominalPredicates[] = {U"묻", U"있", U"없", U"남아", U"남았", U"남는", U"남지", U"남고", U"느껴", U"느끼", U"드러", U"나타",
            U"감돌", U"보이", U"보였", U"흐르", U"흘렀", U"전해", U"전하", U"깃들", U"숨겨", U"가득"};
        bool nominalPredicate = false;
        for (const auto& prefix : nominalPredicates) if (next.compare(0, prefix.size(), prefix) == 0) { nominalPredicate = true; break; }
        if ((a.w >= 24 || previousJoined) && nominalPredicate) {
            if ((left.back() == U'함' || left.back() == U'음') &&
                (right == U"이" || right == U"가" || right == U"은" || right == U"는" || right == U"도")) return true;
            static const S adjectiveStems[] = {U"소박", U"담백", U"조용", U"평온", U"안락", U"편안", U"특별",
                U"고요", U"아늑", U"신선", U"명확", U"순수", U"강렬", U"유연", U"어색", U"따뜻", U"단정",
                U"깨끗", U"정갈", U"섬세", U"세련", U"화려", U"섹시", U"상쾌", U"답답", U"수수", U"평범",
                U"기묘", U"불안", U"안정", U"익숙"};
            if (right == U"함이" || right == U"함은" || right == U"함도")
                for (const auto& stem : adjectiveStems) if (left == stem) return true;
        }
        // 긴 서술에서 한 글자만 넘긴 줄(연속해서 잘린 경우도 포함).
        static const S suffix = U"다요기함음";
        bool singleTail = e == 1 && suffix.find(bv[0]) != S::npos;
        for (size_t k = e; k < bv.size() && singleTail; ++k)
            if (!isTermChar(bv[k]) && !isCloseQuote(bv[k])) singleTail = false;
        if (singleTail && (a.w >= 24 || previousJoined)) return true;
        // ~았/었/였/겠 + 다. 는 짧은 문장에서도 확실한 활용 어미.
        if (singleTail && bv[0] == U'다' && bv.size() > 1 && (lastVis(a.t) - 0xAC00) % 28 == 20) return true;
        // 앞의 한 글자 조각이 이미 긴 낱말에 합쳐졌다면 뒤의 조사도 이어지는 경우.
        static const S particles[] = {U"이", U"가", U"은", U"는", U"을", U"를", U"도", U"만", U"에", U"의", U"과", U"와", U"로", U"에서", U"에게", U"으로"};
        if (previousJoined && av.size() == 1 && suffix.find(av[0]) != S::npos)
            for (const auto& word : particles) if (right == word) return true;
        return false;
    };
    auto preserveJoin = [&](const Line& a, const Line& b, bool attach) {
        bool cutLeadingSpace = cut && !indentMarks && b.lead == 1 && isFull(a, &b);
        if (opt.joinMode == 1 || listLike || b.gap || (b.lead && !cutLeadingSpace) || a.head || b.head || a.sym ||
            isTableRow(a.t) || isTableRow(b.t) || isListItemStart(b.t) ||
            isDashFramed(a.t) || isDashFramed(b.t) || isFieldLine(a.t) || isFieldLine(b.t) ||
            notSentence(a) || notSentence(b)) return false;
        C x = lastVis(a.t), y = firstVis(b.t);
        // 실제 구두점 하나가 다음 줄로 넘어간 경우 외에는 끝난 문장/새 대사를 보존.
        if (b.sym) {
            S bv = visText(b.t);
            if (bv.size() != 1) return false;
            if ((y == '.' || y == '!' || y == '?') && !isTermChar(x) && isLetterDigit(x)) return true;
            // 닫는 따옴표 하나만 잘려 나갔고 바로 앞 줄에 짝이 열린 채 남은 경우에만 복원.
            if (y == '"' || y == 0x201D || y == 0x2019 || y == 0x300D || y == 0x300F) {
                int depth = 0;
                for (C c : a.t) {
                    if (y == '"') { if (c == y) depth ^= 1; }
                    else if (qCloseOf(c) == y) ++depth;
                    else if (c == y && depth > 0) --depth;
                }
                return depth > 0;
            }
            return false;
        }
        if (endKind(a.t) == 2 || sentenceTail(a.t) || isOpenQuote(y)) return false;
        if (attach) return true;
        // 줄 폭 자동 판정 및 문장 중간의 명백한 연속을 기존 검출기로 확인.
        if (wrap && isFull(a, &b)) return shouldJoin(a, b);
        if (a.w >= 24 && (x == ',' || x == 0xFF0C || x == 0x3001)) return shouldJoin(a, b);
        // 문장 중간에서 끊긴 긴 줄 + 뒤에서 문장이 마무리되는 조각.
        return a.w >= 40 && endKind(a.t) == 0 && endKind(b.t) == 2 && shouldJoin(a, b);
    };

    // 빈 줄로 문단을 나눈 글이라도 빈 줄 없이 길게(8줄 이상) 이어진 덩어리의 줄이 대부분 문장으로 끝나면
    // 한 문단이 아니라 문단 경계(빈 줄)를 빠뜨린 것 — 그 줄들은 각각 문단으로 봄 (짧은 덩어리·시·가사는 그대로)
    std::vector<char> longBlock(n, 0);
    if (blockStyle && opt.blankMode == 0 && !establishedLayout) {  // [빈 줄]을 직접 고른 경우는 그대로
        for (int i = 0; i < n;) {
            int j = i + 1;
            while (j < n && lines[j].gap == 0) ++j;
            if (j - i >= 8) {
                int ended = 0;
                for (int k = i; k < j; ++k) if (endKind(lines[k].t) == 2) ended++;
                if (ended * 10 >= (j - i) * 7) for (int k = i; k < j; ++k) longBlock[k] = 1;
            }
            i = j;
        }
    }
    // 추가 복원은 기존 옵션을 따르며 글자 경계·문맥 근거가 있는 한글 줄에만 적용.
    // 한 칸씩 공통 들여쓴 글은 줄마다 들여쓰기가 문단 경계라는 뜻이 아님.
    int leadOne=0, longKo=0, unfinishedKo=0, endedKo=0, shortKo=0;
    for(const auto& L:lines) {
        if(L.lead==1) ++leadOne;
        if(L.head||L.sym) continue;
        if(L.w>=26 && (isHangulSyl(firstVis(L.t))||isHangulSyl(lastVis(L.t)))) {
            ++longKo; if(endKind(L.t)==2) ++endedKo; else ++unfinishedKo;
        }
        if(L.t.size()<=3 && isHangulSyl(firstVis(L.t))) ++shortKo;
    }
    bool proseWrap = n>=12 && longKo*5>=n*3 && unfinishedKo>=4 && endedKo>=4 &&
        (leadOne*5>=n*4 || (shortKo>=3 && unfinishedKo*5>=longKo));
    auto quotePending = [](const S& t) -> bool {
        // 마지막 짝만 근거로 삼고 글 전체의 단락을 강제로 합치지 않음.
        std::vector<C> q;
        size_t a=t.size()>2048?t.size()-2048:0;
        for(size_t i=a;i<t.size();++i) {
            C c=t[i], close=qCloseOf(c);
            if(c=='"'||c=='\'') {
                if(c=='\'' && i+1<t.size() && (isDigit(t[i+1])||(i>0 && isAsciiAlpha(t[i-1])&&isAsciiAlpha(t[i+1])))) continue;
                if(!q.empty()&&q.back()==c) q.pop_back(); else q.push_back(c);
            } else if(close) q.push_back(close);
            else if(!q.empty()&&q.back()==c) q.pop_back();
        }
        return !q.empty();
    };
    auto pendingAcross = [&](int i,const S& current) {
        if(quotePending(current)) return true;
        // A completed earlier sentence may still be inside the same quotation.
        // Inspect only a small preceding window; never cross a chapter/scene marker.
        S prev;
        for(int k=i-2;k>=0 && k>=i-5;--k) {
            if(lines[k].head||lines[k].sym||lines[k].afterJunk||lines[k+1].gap>=4) break;
            prev=lines[k].t+U" "+prev;
            if(prev.size()>1024) break;
        }
        return !prev.empty() && quotePending(prev+U" "+current);
    };
    auto closesSoon = [&](int i) {
        for(int k=i;k<n&&k<i+4;++k) {
            if(lines[k].head||lines[k].afterJunk) break;
            for(size_t j=0;j<lines[k].t.size();++j) {
                C c=lines[k].t[j];
                if(isQClose(c) || ((c=='"'||c=='\'') && j>0 && !isWS(lines[k].t[j-1]) &&
                    !(c=='\''&&j+1<lines[k].t.size()&&isAsciiAlpha(lines[k].t[j-1])&&isAsciiAlpha(lines[k].t[j+1])) &&
                    straightSide(lines[k].t,j)==2)) return true;
            }
        }
        return false;
    };
    auto definiteQuoteSentenceEnd = [](const S& t) {
        size_t e=t.size();
        while(e&&(isWS(t[e-1])||isInvisible(t[e-1])||isCloseQuote(t[e-1])||isCloseBracket(t[e-1]))) --e;
        if(!e) return false;
        return isTermChar(t[e-1]) || sentenceTail(t.substr(0,e));
    };
    auto plainShort = [](const Line& L) {
        return L.t.size()<=3 && !L.t.empty() && std::all_of(L.t.begin(),L.t.end(),[](C c){return isHangulSyl(c);});
    };
    // 반환값: 0 기존 판정, 1 한 칸 결합, 2 낱말 내부 결합.
    auto repairBoundary = [&](int i, TM& current, int parts) {
        const Line& a=lines[i-1]; const Line& b=lines[i];
        if(opt.joinMode!=0 || opt.spaceMode!=0 || listLike || (a.head && !(i==1 && firstGuessHead)) || b.head || a.sym ||
           isTableRow(a.t)||isTableRow(b.t)||isListItemStart(b.t)||isDashFramed(a.t)||isDashFramed(b.t)||
           isFieldLine(a.t)||isFieldLine(b.t)||notSentence(a)||notSentence(b) || b.afterJunk ||
           (!preserve && opt.blankMode==1 && b.gap)) return 0;
        // 기존 고정폭 검출로 확정된 접합은 기존 띄어쓰기/따옴표 규칙에 맡긴다.
        // 이 추가 판정은 고정폭에 해당하지 않는 복원 구간에서만 보조한다.
        if(cut && !brk[i] && isFull(a,&b)) return 0;
        C x=lastVis(current.t), y=firstVis(b.t);
        bool unfinished=endKind(current.t)!=2 && !sentenceTail(current.t);
        if(!unfinished) return 0;
        bool open=quotePending(current.t);
        if(!open && parts==1 && (b.gap || a.w<40) && closesSoon(i)) open=pendingAcross(i,current.t);
        // 대사 끝의 구두점 조각도 복원하되, 끝난 문장 뒤의 빈 줄/새 대사는 보호.
        if (unfinished && b.sym && b.t.size()<=3 && open &&
            (y=='.'||y=='?'||y=='!'||y==0xFF01||y==0xFF1F) &&
            std::all_of(b.t.begin(),b.t.end(),[](C c){return isTermChar(c)||isCloseQuote(c);})) return 2;
        if(!unfinished || b.sym || isOpenQuote(y)) return 0;
        S l=repairLast(current.t), r=repairFirst(b.t);
        if(l.empty()||r.empty()) {
            if(!b.gap && proseWrap && a.w>=28 && (isHangulSyl(y)||isHangulSyl(x)) && !b.head) return 1;
            return 0;
        }
        bool frag = plainShort(a)||plainShort(b)||parts>1||l.size()==1||r.size()==1;
        bool naturalLead = b.lead==0 || (proseWrap && b.lead==1) || plainShort(b) || b.w<=12;
        // 문장 안의 "그 러"처럼 쪼개진 한 음절들을 같은 접속부사로 확인한 경우만
        // 접합할 때 경계 바로 앞의 잘못된 내부 공백까지 제거.
        if(l.size()==1 && current.t.size()>=3) {
            size_t e=current.t.size()-1, k=e;
            while(k&&isWS(current.t[k-1])) --k;
            if(k<e && k && isHangulSyl(current.t[k-1]) && (k==1 || !isHangulSyl(current.t[k-2]))) {
                S w=S(1,current.t[k-1])+l+r;
                if(repairConnective(w)) {
                    current.t.erase(k,e-k); current.m.erase(current.m.begin()+k,current.m.begin()+e);
                    return 2;
                }
            }
        }
        // 끊긴 글에서 1~3음절 조각이 여러 줄 연속으로 나타나면 다음 조각까지 합쳐
        // 실제 어휘가 되는지 먼저 확인한다.
        // 조사와 모양이 같은 새 문장의 첫머리("이 소설은 …")는 앞 낱말에 붙이지 않음 (v2.11.0)
        const bool lead=repairParticle(r)&&!particleHere(l,r,visText(b.t),false,b.gap+1);
        if(lead&&b.gap) return 0;
        bool strict=!lead&&repairStrictCross(l,r);
        bool lexical=!lead&&repairLexicalCross(l,r);
        if(!lead && !lexical && plainShort(b) && i+1<n && !lines[i+1].head && !lines[i+1].sym && !lines[i+1].afterJunk) {
            S rr=repairFirst(lines[i+1].t);
            if(!rr.empty()&&rr.size()+r.size()<=12) {
                strict = strict || repairStrictCross(l,r+rr);
                lexical=repairLexicalCross(l,r+rr);
            }
        }
        // 정확한 어형이 성립하는 경우도 실제 본문에서만 사용. 제목이나
        // 의도적 줄배치를 오인하지 않도록 문장 정황 및 들여쓰기 확인.
        bool proseContext = (a.w>=26 && (a.t.find(U' ')!=S::npos)) ||
            (parts>1 && current.t.size()>=12) ||
            (b.w>=26 && b.t.find(U' ')!=S::npos && (plainShort(a)||a.w>=12));
        bool commonLead = b.lead==0 || (b.lead==1 && (a.lead==1 || leadOne*5>=n*4)) || plainShort(b);
        if(strict && proseContext && commonLead && (!b.gap || frag || !repairWordShape(l) || !repairWordShape(r))) return 2;
        bool attach=!lead&&(repairConnective(l+r) || lexical);
        if(!lead && !attach && (frag||proseWrap||open)) attach=repairBoundEnding(l,r,frag,proseWrap||open);
        // 원문에서 대사 안에 한 음절짜리 조각이 연속된 경우 기존 문자 결합을 존중.
        // "안\n했\n다"처럼 본래 붙여 썼던 표기는 일반 맞춤법 교정 대상으로 바꾸지 않음.
        if(!attach&&open&&l==U"안" && repairOneOf(r,{U"하",U"해",U"했",U"되",U"됐",U"했다",U"한다",U"됐다",U"된다"})) attach=true;
        if(!attach && open && r==U"야" && repairOneOf(l,{U"가",U"와",U"서",U"해",U"봐",U"되",U"자",U"나",U"주"})) attach=true;
        if(attach && (frag||proseWrap||open) && (naturalLead||proseWrap) &&
           (!b.gap || proseWrap || open || frag)) return 2;
        if(b.gap) {
            // 미완성 대사 내부의 끊김만 복원. 완성 문장의 빈 줄은 그대로.
            if(open && closesSoon(i) && naturalLead && (!preserve || proseWrap || parts>1) && (a.w>=18 || parts>1 || a.t.find(U' ')!=S::npos) &&
                (definiteQuoteSentenceEnd(b.t) || a.w>=28)) return 1;
            return 0;
        }
        if(open && closesSoon(i) && naturalLead && a.t.find(U' ')!=S::npos &&
            (definiteQuoteSentenceEnd(b.t) || a.w>=24)) return 1;
        // 앞 줄의 짧은 조각을 이미 복원했다면 다음 정상 어절을 띄어서 잇는다.
        if(parts>1 && plainShort(a) && !plainShort(b) && endKind(b.t)==2 && naturalLead) return 1;
        // 다음 한 음절 자체가 별도 낱말의 시작이고 그 뒤에 어미가 붙는 경우: ... 대해 / 주 / 어 ...
        if(plainShort(b)&&i+1<n && lines[i+1].gap==0 && !lines[i+1].head && !lines[i+1].sym &&
           endKind(lines[i+1].t)==2 && a.t.find(U' ')!=S::npos) {
            S rr=repairFirst(lines[i+1].t);
            if(repairLexicalCross(r,rr)||repairBoundEnding(r,rr,true,false)) return 1;
        }
        if(proseWrap && naturalLead && (a.w>=24 || parts>1) && !cut) return 1;
        return 0;
    };

    // 별도 외국어 경계 복원: 한글과 섞인 문서, 명시 옵션, 실제 빈 줄,
    // 제목·표·목록·장면 경계에는 개입하지 않음.
    auto foreignRepair = [&](int i) {
        if(!foreignDoc || opt.joinMode!=0 || opt.spaceMode!=0 || listLike) return 0;
        const Line &a=lines[i-1], &b=lines[i];
        if(b.gap || a.head || b.head || a.sym || b.afterJunk || b.lead ||
            isTableRow(a.t)||isTableRow(b.t)||isListItemStart(b.t)||isDashFramed(a.t)||isDashFramed(b.t)||
            isFieldLine(a.t)||isFieldLine(b.t)||notSentence(a)||notSentence(b)||foreignSpeaker(a)||foreignSpeaker(b)) return 0;
        C x=lastVis(a.t), y=firstVis(b.t);
        // 중문·일문 쉼표 바로 다음은 서구식 공백을 추가하지 않음.
        if(cjkCommaBoundary(a,b) && a.w>=12) return 2;
        // 마침표/느낌표/물음표 및 그에 붙은 닫는 인용부호가 다음 줄로 밀린 경우.
        if(isKanaHan(x) && b.sym && b.t.size()<=3 && (y==0x3002||y==0xFF01||y==0xFF1F) &&
           std::all_of(b.t.begin(),b.t.end(),[](C c){return c==0x3002||c==0xFF01||c==0xFF1F||isCloseQuote(c);})) return 2;
        if(foreignProse<2 || !isAsciiAlpha(y) || y<'a'||y>'z') return 0;
        // 영어 하이픈 자체는 원문 글자이므로 삭제하지 않고 다음 조각만 붙임.
        if(x=='-' && a.t.size()>=8 && isAsciiAlpha(a.t[a.t.size()-2]) &&
           std::all_of(a.t.begin(),a.t.end(),[](C c){return !isKanaHan(c);})) return 2;
        // 관사·전치사 뒤의 확실한 연속 줄만 한 칸으로 잇는다.
        // 단어 자체가 중간에서 잘린 경우는 사전 없이 추측하지 않는다.
        if(!isAsciiAlpha(x) || a.w<20 || endKind(a.t)==2) return 0;
        S last; size_t k=a.t.size();
        while(k&&isAsciiAlpha(a.t[k-1])) --k;
        last=a.t.substr(k);
        int words=0;bool inWord=false;int latin=0;
        for(C c:a.t) {
            if(isKanaHan(c)) return 0;
            if(isAsciiAlpha(c)) {++latin; if(!inWord){++words;inWord=true;}} else inWord=false;
        }
        if(words<4 || latin<14 || !repairOneOf(last,{U"the",U"a",U"an",U"of",U"to",U"from",U"with",U"for",U"by",U"into",U"upon",U"under",U"between",U"through",U"at",U"on",U"in"})) return 0;
        return 1;
    };

    // 6) 문단 만들기
    struct Para { TM x; int kind; int gap = 0; bool scene = false; bool noScene = false; bool cont = false; bool soft = false; int startQ = 0; bool fromLong = false; bool inQuote = false; bool speechCont = false; bool speechEnd = false; bool fromBlock = false; bool subT = false; };  // fromBlock: 빈 줄 없이 길게 이어진 문장 줄 덩어리에서 문단으로 뗀 줄 (원문 간격 0 — 장면 전환 판정에서 뺌)  // speechCont/End: 긴 대사를 나눈 둘째 줄부터 / 마지막 줄  // inQuote: 문단 전체가 대사 속(닫는 따옴표는 뒤 문단에)  // fromLong: 원래 400자가 넘던 문단(한 줄 글 등)에서 나온 조각  // soft: 빈 줄로 문단을 나눈 글의 문단 안 줄바꿈  // cont: 앞 조각과 같은 원문 문단(문장마다 나눈 것)  // kind: 0 본문, 1 제목, 2 구분선
    auto lineTM = [&](const Line& L) { TM r; r.t = L.t; r.m = L.m; return r; };
    std::vector<Para> paras;
    {
        Para cur{lineTM(lines[0]), lines[0].sym ? 2 : lines[0].head ? 1 : 0, preserve ? lines[0].gap : 0};
        int parts = 1;
        for (int i = 1; i < n; ++i) {
            bool attach = preserve && !brk[i] && strongAttach(lines[i - 1], lines[i], parts > 1);
            int repair = repairBoundary(i, cur.x, parts);
            if (!repair) repair = foreignRepair(i);
            const bool tagMore=lines[i].tag==2,tagWall=!tagMore&&(lines[i].tag||lines[i-1].tag);
            const bool ordinaryJoin=tagMore?opt.joinMode!=1:!tagWall&&(repair||(!brk[i]&&(preserve?preserveJoin(lines[i-1],lines[i],attach):shouldJoin(lines[i-1],lines[i]))));
            const auto* hint=context&&!tagWall&&!tagMore?context->match(lines[i-1],lines[i]):nullptr;
            if (ordinaryJoin||(hint&&(hint->exact||preserve))) {
                S sep = repair == 2 ? S() : repair == 1 ? S(U" ") : joinSep(lines[i - 1], lines[i]);
                if (preserve && opt.spaceMode == 0 && lines[i].sym && visText(lines[i].t) == U"\"") sep.clear();
                // 기존 나누기 모드도 이미 접합하는 경계에서만 확실한 낱말 내부 공백을 막는다.
                // 사용자가 직접 선택한 띄어쓰기, 실제 원문 공백, 문단 경계는 바꾸지 않는다.
                if (!repair && opt.spaceMode == 0 && !sep.empty() && lines[i].gap == 0 &&
                    (attach || (!preserve && strongAttach(lines[i - 1], lines[i], parts > 1)))) sep.clear();
                // A gap-only hint closes a residual break; it must not
                // undo an already decided word-internal join.
                if(hint&&(!ordinaryJoin||(!hint->space&&!hint->breakOnly))){
                    S want=hint->space?S(U" "):S();
                    if(sep!=want)++R.spaceFixes;
                    sep=std::move(want);
                }
                cur.x.add(sep, lines[i].m[0]);
                cur.x.add(lineTM(lines[i]));
                parts++;
                R.joined = true;
            } else {
                if (parts > 1) cur.kind = 0;
                paras.push_back(std::move(cur));
                cur = Para{lineTM(lines[i]), lines[i].sym ? 2 : lines[i].head ? 1 : 0, lines[i].gap};
                cur.soft = (listLike || (blockStyle && !longBlock[i]) || localSentenceLine[i]) && lines[i].gap == 0;
                cur.fromBlock = blockStyle && longBlock[i] && lines[i].gap == 0;
                cur.noScene = lines[i].afterJunk;
                cur.subT = lines[i].subT;
                parts = 1;
            }
        }
        if (parts > 1) cur.kind = 0;
        paras.push_back(std::move(cur));
    }
    // 회차 번호 줄 + 부제 줄 → 한 줄 ("제2장" / "두번째 이야기" → "제2장 두번째 이야기") (v2.5.8)
    if (!preserve) {
        std::vector<Para> tmp;
        tmp.reserve(paras.size());
        for (auto& p : paras) {
            if (p.subT && p.kind == 1 && !tmp.empty() && tmp.back().kind == 1) {
                tmp.back().x.add(U' ', p.x.first());
                tmp.back().x.add(p.x);
                continue;
            }
            p.subT = false;
            tmp.push_back(std::move(p));
        }
        paras.swap(tmp);
    }
    std::vector<Line>().swap(lines);  // 큰 파일 메모리 절약: 줄 정보는 더 쓰지 않음

    // 7) 문장/대사 나누기
    // 장면 전환 판정: 문단 사이 간격(빈 줄 수) 중 가장 흔한 값보다 넓은 곳이 "드물게" 있으면 의도된 장면 전환
    if (!preserve && paras.size() >= 4) {
        int hist[4] = {0, 0, 0, 0};
        int total = 0;
        // 원문 간격이 아닌 곳(문단 안 줄바꿈, 긴 덩어리에서 뗀 줄)은 세지 않음 — 원래 빈 줄 하나인 곳이 "넓은 간격"으로 보이지 않게
        auto gapLess = [](const Para& q) { return q.noScene || q.soft || q.fromBlock; };
        for (size_t i = 1; i < paras.size(); ++i) if (!gapLess(paras[i])) { hist[std::min(paras[i].gap, 3)]++; total++; }
        int base = 0;
        for (int g = 1; g < 4; ++g) if (hist[g] > hist[base]) base = g;
        // 빈 줄 없이 쓴 글(평소 간격 0)에 군데군데 있는 빈 줄 하나는 장면 전환으로 보지 않음:
        // 결과에서도 문단 사이 빈 줄 하나 그대로 (빈 줄 두 개 이상만 장면 전환). v2.5.3
        int sceneMin = base == 0 ? 2 : base + 1;
        int wider = 0;
        for (size_t i = 1; i < paras.size(); ++i) if (!gapLess(paras[i]) && std::min(paras[i].gap, 3) >= sceneMin) wider++;
        if (wider > 0) {
            // 의도된 장면 전환: 넓은 간격이 드물고(1/3 이하), 넓은 간격의 크기가 한 가지로 일정하며,
            // 평소보다 좁은 간격도 거의 없을 때. 간격이 여러 크기로 뒤섞이면 제각각인 글로 보고 통일함
            int widerKinds = 0, narrower = 0;
            for (int g = sceneMin; g < 4; ++g) if (hist[g]) widerKinds++;
            for (int g = 0; g < base; ++g) narrower += hist[g];
            bool intentional = wider * 3 <= total && widerKinds == 1 && narrower * 10 <= total;
            if (intentional) {
                for (size_t i = 1; i < paras.size(); ++i) {
                    if (gapLess(paras[i]) || std::min(paras[i].gap, 3) < sceneMin) continue;
                    // 이미 구분선(* * *)이나 제목이 있는 곳은 따로 표시하지 않음
                    if (paras[i].kind != 0 || paras[i - 1].kind != 0) continue;
                    paras[i].scene = true;
                    R.sceneBreaks++;
                }
            } else {
                R.unevenGaps = true;
            }
        }
        // 간격 종류가 여러 가지인데 장면 전환이 아니면 "제각각"
        int kinds = 0;
        for (int g = 0; g < 4; ++g) if (hist[g]) kinds++;
        if (kinds >= 2 && R.sceneBreaks == 0 && hist[base] < total) R.unevenGaps = true;
    }

    // 두 칸 공백 문단 나누기 (긴 문단만)
    if (!preserve) {
        // 자기 줄에 따로 쓴 회차 제목(글 앞 목차 포함): 본문과 한 줄에 붙은 같은 제목의 끝을 정확히 찾는 데 씀 (v2.5.8)
        std::vector<S> known;
        for (auto& p : paras) {
            if (p.kind != 1 || known.size() >= 4000) continue;
            S v = visText(p.x.t);
            size_t a = 0; while (a < v.size() && isWS(v[a])) ++a;
            size_t b = v.size(); while (b > a && isWS(v[b - 1])) --b;
            if (b - a > 80) continue;
            v = v.substr(a, b - a);
            ChapMark cm;
            if (parseChap(v, cm) && cm.sub < cm.subEnd) known.push_back(v);
        }
        std::sort(known.begin(), known.end(), [](const S& x, const S& y) { return x.size() != y.size() ? x.size() > y.size() : x < y; });
        known.erase(std::unique(known.begin(), known.end()), known.end());
        const std::vector<S>* kp = known.empty() ? nullptr : &known;
        std::vector<Para> tmp;
        for (auto& p : paras) {
            if (p.kind == 0 && !listLike && (int)p.x.t.size() > 30) {
                auto parts = splitWideGaps(p.x, R.wideGapBreaks);
                bool first = true;
                for (auto& q : parts) {
                    if (q.t.empty()) continue;
                    std::vector<TM> cs;
                    if ((int)q.t.size() > 30) cs = splitChapters(q, R.chapterBreaks); else cs.push_back(q);
                    for (auto& c : cs) {
                        if (c.t.empty()) continue;
                        Para np{c, 0, first ? p.gap : 0, first && p.scene};
                        np.cont = first && p.cont;
                        np.soft = first && p.soft;
                        np.startQ = first ? p.startQ : 0;
                        first = false;
                        TM tt, rr;
                        if (splitTitleHead(np.x, tt, rr, kp)) {  // 제목과 본문을 나눔
                            Para tp = np; tp.x = tt; tp.kind = 1;
                            tmp.push_back(tp);
                            Para bp{rr, 0, 0};
                            tmp.push_back(bp);
                            continue;
                        }
                        tmp.push_back(np);
                    }
                }
            } else {
                TM tt, rr;
                if (p.kind == 0 && splitTitleHead(p.x, tt, rr, kp)) {  // 짧은 문단도 "제2화 만남 아침이 밝았다." 이면 제목과 본문을 나눔
                    Para tp = p; tp.x = tt; tp.kind = 1;
                    Para bp{rr, 0, 0};
                    tmp.push_back(tp);
                    tmp.push_back(bp);
                } else tmp.push_back(std::move(p));
            }
        }
        paras.swap(tmp);
    }
    // 이 글이 대사를 따로 줄에 두는 스타일인가: 대사로 시작하는 문단 수 vs 서술 중간에 대사가 박힌 문단 수
    // (근거가 적으면 한국 웹소설 관례대로 따로 줄로 봄)
    auto hasInlineDialogue = [](const S& t) {
        int dq = 0;  // 곧은 따옴표는 짝수 번째 뒤가 여는 따옴표
        for (size_t i = 0; i < t.size(); ++i) {
            C c = t[i];
            bool opening = c == 0x201C || c == 0x300C || c == 0x300E;
            if (c == '"') { opening = dq % 2 == 0; dq++; }
            if (!opening || i < 2) continue;
            if (!isWS(t[i - 1])) continue;
            size_t k = i - 1;
            while (k > 0 && isWS(t[k - 1])) --k;
            if (k > 0 && (isTermChar(t[k - 1]) || isCloseQuote(t[k - 1]))) return true;
        }
        return false;
    };
    // 여러 줄에 걸친 대사: 앞 문단 끝에서 열린 따옴표가 이 문단에서 닫히면 이어진 대사로 봄
    if (!preserve) {
        // 따옴표 수 세기: 곧은 따옴표 수, 여는 둥근 따옴표 수, 닫는 둥근 따옴표 수
        // 둥근·낫표 따옴표는 문단 안에서 짝이 맞는 것(대사 속 인용 ‘침대 시중 도구’ 등)은 세지 않음 —
        // 여러 줄 대사 중간 줄에 짧은 인용이 있어도 대사가 이어지게
        auto qcount = [](const S& v, int& dq, int& qo, int& qc) {
            dq = qo = qc = 0;
            std::vector<C> st;
            for (C c : v) {
                if (c == '"') dq++;
                else if (qCloseOf(c)) st.push_back(qCloseOf(c));
                else if (isQClose(c)) { if (!st.empty() && st.back() == c) st.pop_back(); else qc++; }
            }
            qo = (int)st.size();
        };
        std::vector<S> vis(paras.size());
        for (size_t i = 0; i < paras.size(); ++i) if (paras[i].kind == 0) vis[i] = visText(paras[i].x.t);
        std::vector<char> dead(paras.size(), 0);
        int carry = 0;
        size_t openIdx = 0;  // 지금 열린 대사가 시작된 문단
        for (size_t i = 0; i < paras.size(); ++i) {
            auto& p = paras[i];
            if (p.kind != 0) { carry = 0; continue; }
            // 영문 소설 관례: 대사가 여러 문단에 걸치면 앞 문단은 따옴표를 닫지 않고 다음 문단을 다시 " 로 엶.
            // 이때 다음 문단은 새로 여는 따옴표로 시작하므로 앞 문단과 합치지 않음 (합치면 따옴표 짝이 거꾸로 맞음)
            if (carry == 1 && firstVis(vis[i]) == '"') {
                bool west = true;
                for (C c : vis[i]) if (isHangul(c) || isKanaHan(c)) { west = false; break; }
                if (west) carry = 0;
                else {
                    // 번역 소설에도 같은 관례가 있음: 앞 대사가 문장으로 끝났고(…있습니다.) 이 문단이 " 바로 뒤에 글자가 붙어
                    // 시작하며 이 문단 안의 곧은 따옴표가 홀수(여는 것 하나가 남음)면 앞 대사를 닫는 따옴표가 아니라 새로 여는 것
                    const S& pv = vis[openIdx];
                    C lx = lastVis(pv);
                    size_t f = 0; while (f < vis[i].size() && isWS(vis[i][f])) ++f;
                    C nx = f + 1 < vis[i].size() ? vis[i][f + 1] : 0;
                    int dq = 0; for (C c : vis[i]) if (c == '"') dq++;
                    if ((isTermChar(lx) || lx == 0x2026) && nx && !isWS(nx) && nx != '"' && !isTermChar(nx) && dq % 2 == 1) carry = 0;
                }
            }
            if (carry) {
                // 뒤에서 대사가 닫히는 문단 찾기 (그 사이 문단에는 따옴표가 없어야 함)
                size_t k = i, chars = 0;
                bool found = false;
                for (; k < paras.size() && k < i + 20 && chars < 3000; ++k) {
                    if (paras[k].kind != 0) break;
                    int d2, o2, c2;
                    qcount(vis[k], d2, o2, c2);
                    // 곧은 따옴표가 짝수여도, 첫 따옴표가 자리로 보아 닫는 것이면(…못하다!" "게다가…) 앞 대사가 여기서 닫힘
                    // (한 줄 안에서 대사가 닫히고 바로 다음 대사가 열린 문단 — 고정폭으로 끊긴 글에서는 줄을 미리 나누지 않으므로)
                    bool firstClose = false;
                    if (carry == 1 && d2 >= 2 && d2 % 2 == 0) {
                        size_t fq = vis[k].find('"');
                        bool before = false;
                        for (size_t t = 0; t < fq; ++t) if (isLetterDigit(vis[k][t])) { before = true; break; }
                        firstClose = before && straightSide(vis[k], fq) == 2;
                    }
                    if (carry == 1 ? (d2 % 2 == 1 || firstClose) : (c2 > o2)) { found = true; break; }
                    if (d2 || o2 || c2) break;
                    chars += vis[k].size();
                }
                if (found) {
                    // 여러 줄에 걸친 대사는 한 문단으로 합침: 짧으면 한 줄, 길면 나중에 대사 안에서 줄만 바꿈
                    Para& op = paras[openIdx];
                    for (size_t q = i; q <= k; ++q) {
                        // 중국어·일본어 대사는 띄어쓰기 없이 이음 (你来了？快进来。)
                        C lx = lastVis(op.x.t), fy = firstVis(paras[q].x.t);
                        bool cjk = (isKanaHan(lx) || (lx >= 0x3000 && lx <= 0x303F) || (lx >= 0xFF01 && lx <= 0xFF1F)) && isKanaHan(fy);
                        if (!cjk) op.x.add(U' ', paras[q].x.first());
                        op.x.add(paras[q].x);
                        dead[q] = 1;
                    }
                    vis[openIdx] = visText(op.x.t);
                    std::vector<char> role; int endQ = 0;
                    encloseRoles(vis[openIdx], op.startQ, role, endQ);
                    carry = endQ;
                    i = k;
                    continue;
                }
            }
            std::vector<char> role; int endQ = 0;
            encloseRoles(vis[i], p.startQ, role, endQ);
            carry = endQ;
            openIdx = i;
        }
        std::vector<Para> kept;
        kept.reserve(paras.size());
        for (size_t i = 0; i < paras.size(); ++i) if (!dead[i]) kept.push_back(std::move(paras[i]));
        paras.swap(kept);
    }
    bool autoDialogue;
    {
        int standalone = 0, inlineCnt = 0;
        for (auto& p : paras) {
            if (p.kind != 0) continue;
            if (isDialogue(p.x.t)) standalone++;
            else if (hasInlineDialogue(visText(p.x.t))) inlineCnt++;
        }
        autoDialogue = standalone >= inlineCnt || standalone + inlineCnt < 5;
    }
    // 짧고 문단 구분이 거의 없는 글(줄거리·작품 소개 등): 대사가 박힌 문단은 문장마다 나눔
    bool shortDoc;
    {
        size_t chars = 0; int cnt = 0;
        for (auto& p : paras) if (p.kind == 0) { cnt++; chars += visText(p.x.t).size(); }
        shortDoc = cnt <= 3 && chars <= 800;
    }
    // 첫 회차 제목 앞의 머리글(줄거리·작품 소개): 본문과 달리 문장마다 나눔
    size_t frontEnd = 0;
    {
        size_t firstTitle = paras.size();
        for (size_t i = 0; i < paras.size(); ++i) {
            if (paras[i].kind != 1) continue;
            S vt = visText(paras[i].x.t);
            while (!vt.empty() && isWS(vt[0])) vt.erase(0, 1);
            size_t len;
            if (!vt.empty() && chapterAt(vt, 0, len)) { firstTitle = i; break; }  // 회차 제목만 (쪽 번호·구분 줄 제외)
        }
        int frontCnt = 0;
        for (size_t i = 0; i < firstTitle; ++i) if (paras[i].kind == 0) frontCnt++;
        if (firstTitle < paras.size() && frontCnt >= 1 && frontCnt <= 5) frontEnd = firstTitle;
    }
    size_t paraIdx = 0;

    std::vector<CompiledRegex> rx = compileRegex(opt.regexReplaces);
    std::vector<Para> outP;
    for (auto& p : paras) {
        bool front = paraIdx++ < frontEnd;
        size_t firstOut = outP.size();
        struct SceneFix { std::vector<Para>& v; size_t at; bool scene; ~SceneFix() { if (scene && at < v.size()) v[at].scene = true; } } sf{outP, firstOut, p.scene};
        struct Release { TM& x; ~Release() { S().swap(x.t); std::vector<int>().swap(x.m); } } rel{p.x};  // 다 쓴 문단은 바로 비움
        if (opt.collapseSp)
            p.x = (p.kind == 0) ? visApply(p.x, [&](const TM& v) { return fixSpacing(v, R.spaceFixes, R.letterSpaced, p.startQ, preserve, opt.joinMode == 0 && opt.spaceMode == 0 && !listLike); })
                                : visApply(p.x, [](const TM& v) { return collapseSpaces(v); });
        if (opt.removeJunk && p.kind != 2) p.x = stripBold(p.x, R.mdFixes);
        if (opt.quoteMode || opt.ellipsisMode || opt.stripHanja || opt.fullToHalf) p.x = charStyle(p.x, opt, R.charFixes);
        if (!opt.replaces.empty()) p.x = visApply(p.x, [&](const TM& v) { return applyReplaces(v, opt, R.replaceHits); });
        if (!rx.empty()) p.x = visApply(p.x, [&](const TM& v) { return applyRegexTM(v, rx, R.replaceHits); });
        if (p.x.t.empty()) continue;
        if (p.kind != 0 || opt.splitMode == 2 || listLike || isTableRow(p.x.t)) { outP.push_back(std::move(p)); continue; }
        S pv = visText(p.x.t);
        bool isLong = (int)pv.size() > opt.longLen;
        bool embedded = autoDialogue && hasInlineDialogue(pv);  // 서술 중간에 박힌 대사
        if (opt.splitMode == 0 && !isLong && !embedded && !front) { outP.push_back(std::move(p)); continue; }
        std::vector<TM> units = splitUnits(p.x, p.startQ);
        bool firstPara = paraIdx == 1 && (!isLong || paras.size() > 1);  // 글 맨 앞의 문단(제목보다도 앞): 줄거리·소개글 자리
        bool sentencePath = opt.splitMode == 1 || (embedded && (shortDoc || firstPara)) || front;
        // 한 덩어리 문단(대사 하나)이 120~199자 한국어 긴 대사인지 미리 확인하고, 나눈 결과는 아래에서 다시 씀
        std::vector<TM> preSp; bool havePre = false;
        if (units.size() == 1 && sentencePath && pv.size() >= kLongSpeechKo && pv.size() < kLongSpeech) {
            preSp = splitLongSpeech(units[0], p.startQ); havePre = true;
        }
        if (units.size() <= 1 && !(sentencePath && (pv.size() >= kLongSpeech || (havePre && preSp.size() > 1)))) {
            outP.push_back(std::move(p)); continue;
        }
        // 짧은 글에서 서술 속에 대사가 박힌 문단(줄바꿈이 사라진 줄거리·소개글)은 문장마다 나눔.
        // 말줄임표(…… ...)는 문장 끝으로 보지 않으므로 "성해비치…… 수년 후……" 는 이어짐
        if (sentencePath) {
            auto pieces=formatSentencePieces(units,pv,p.startQ,p.cont,p.soft,preSp,havePre);
            for(auto& piece:pieces){
                Para q{std::move(piece.x),piece.kind,0};
                q.cont=piece.cont;q.soft=piece.soft;q.fromLong=piece.fromLong;
                q.speechCont=piece.speechCont;q.speechEnd=piece.speechEnd;
                outP.push_back(std::move(q));
            }
            continue;
        }
        // 나누는 기준(longLen)보다 조각은 작게(약 60%): 작가가 쓴 조금 긴 문단은 그대로 두면서,
        // 한 줄로 뭉친 글은 읽기 좋은 길이로 나뉘게 함
        size_t limit = isLong ? (size_t)std::max(40, opt.longLen * 6 / 10) : 0;
        TM chunk;
        bool firstChunk = true;
        auto flushChunk = [&]() {
            if (chunk.t.empty()) return;
            Para q{chunk, 0, 0}; q.cont = firstChunk && p.cont; q.soft = firstChunk && p.soft; firstChunk = false;
            outP.push_back(q); chunk = TM();
        };
        for (auto& u : units) {
            if (isSymbolLine(u.t)) { flushChunk(); outP.push_back({u, 2, 0}); continue; }
            // 대사는 새 문단에서 시작 (대사 뒤에 붙는 "그가 말했다." 같은 서술은 그대로 이어 붙임)
            if (autoDialogue && isDialogue(u.t) && !chunk.t.empty()) flushChunk();
            else if (!chunk.t.empty() && limit && visText(chunk.t).size() + 1 + visText(u.t).size() > limit) flushChunk();
            if (!chunk.t.empty()) chunk.add(U' ', u.first());
            chunk.add(u);
        }
        flushChunk();
    }

    // 8) 출력
    TM out;
    out.t.reserve(in.size() + in.size() / 8);
    out.m.reserve(in.size() + in.size() / 8);
    int prevKind = -1;
    bool prevDlg = false, prevSpecial = false;
    auto special = [](const Para& q) {  // 짧은 줄만 검사 (긴 문단은 해당 없음)
        return q.kind == 0 && q.x.t.size() < 300 && (isBracketLine(q.x.t) || isSoundLine(q.x.t));
    };
    // 꾸밈 제목: 원문에서 빈 줄 없이 붙어 있던 "구분선 / 제목 / 구분선"은 한 덩어리로 (사이에 빈 줄을 넣지 않음)
    auto titleish = [&](size_t i) {
        const Para& q = outP[i];
        if (q.kind == 1) return true;
        return q.kind == 0 && !q.cont && !q.fromLong && visText(q.x.t).size() <= 40 && q.x.t.find(U'\n') == S::npos;
    };
    auto tight = [&](size_t i) { return i < outP.size() && outP[i].gap == 0 && !outP[i].scene; };
    // 구분선으로 위아래를 감싼 짧은 안내 상자(v2.5.8): "-----" / 짧은 줄 1~6개 / "-----" 가 원문에서 빈 줄 없이 붙어 있으면
    // 상자 안은 줄만 바꾸고(빈 줄을 넣지 않음), 상자가 잇달아 있으면 상자 사이는 빈 줄로 띄움
    std::vector<char> inBox(outP.size(), 0), boxEnd(outP.size(), 0);
    for (size_t i = 0; i < outP.size(); ++i) {
        if (outP[i].kind != 2) continue;
        size_t j = i + 1, cnt = 0;
        while (j < outP.size() && outP[j].kind != 2 && cnt < 6 && outP[j].gap == 0 && !outP[j].scene &&
               outP[j].x.t.find(U'\n') == S::npos && visText(outP[j].x.t).size() <= 80) { ++j; ++cnt; }
        if (cnt >= 1 && j < outP.size() && outP[j].kind == 2 && outP[j].gap == 0 && !outP[j].scene) {
            for (size_t k = i + 1; k <= j; ++k) inBox[k] = 1;
            boxEnd[j] = 1;
            i = j;
        }
    }
    auto frameLink = [&](size_t i) {  // outP[i-1]과 outP[i] 사이
        if (i == 0 || !tight(i)) return false;
        const Para &a = outP[i - 1], &b = outP[i];
        if (a.kind == 2 && b.kind != 2 && titleish(i))  // 구분선 → 제목: 제목 뒤에도 구분선이 붙어 있거나, 제목으로 알아본 줄
            return b.kind == 1 || (i + 1 < outP.size() && outP[i + 1].kind == 2 && tight(i + 1));
        if (b.kind == 2 && a.kind != 2 && titleish(i - 1))  // 제목 → 구분선
            return a.kind == 1 || (i >= 2 && outP[i - 2].kind == 2 && tight(i - 1));
        return false;
    };
    // 회차 제목 (v2.5.8): 앞뒤 본문과는 늘 빈 줄로 띄움, [제목 규격화]·[제목 표시]
    std::vector<char> chap(outP.size(), 0);
    std::vector<long> chapNo(outP.size(), -1);  // 회차 번호 (같은 회차의 두 줄 "【古代修真】01" / "01｜雪落他肩頭" 묶기, v2.6.1)
    std::vector<C> chapUnit(outP.size(), 0);    // 단위 (반복 회차 줄은 0)
    // [번호 통일]은 글의 언어에 맞는 꼴로: 한국어 "제N화", 중국어 "第N章", 일본어 "第N話", 영어 "Chapter N"
    int chapScript = 0;  // 0 한국어, 1 중국어, 2 일본어, 3 영어 등 라틴 문자
    if (opt.chapNorm) {
        size_t hg = 0, kana = 0, han = 0, lat = 0;
        for (size_t k = 0; k < in.size(); k += (in.size() > 400000 ? 7 : 1)) {  // 큰 글은 띄엄띄엄 세어도 충분
            C c = in[k];
            if (isHangulSyl(c)) hg++; else if (c >= 0x3040 && c <= 0x30FF) kana++; else if (isHan(c)) han++; else if (isAsciiAlpha(c)) lat++;
        }
        size_t total = hg + kana + han + lat;
        if (hg * 3 >= total) chapScript = 0;
        else if (han + kana >= lat) chapScript = (kana * 20 >= han + kana) ? 2 : 1;
        else chapScript = 3;
    }
    for (size_t i = 0; i < outP.size(); ++i) {
        if (outP[i].kind != 1 || outP[i].x.t.size() > 400) continue;
        S v = visText(outP[i].x.t);
        ChapMark cm;
        if (!parseChap(v, cm) || chapseries::endMarker(v)) continue;  // 권 끝 표시 "（第一卷…・完）"는 제목 아님 (v2.6.1)
        chap[i] = 1;
        chapNo[i] = cm.num;
        chapUnit[i] = cm.numeric ? cm.unit : 0;
        // 반복 회차 번호만 있는 줄 다음의 "02｜제목" 줄도 같은 회차의 제목 줄 (그 꼴이 글 전체에서 되풀이되지 않아도, v2.6.1)
        if (!cm.numeric && cm.sub >= cm.subEnd && i + 1 < outP.size() && outP[i + 1].kind == 1 && outP[i + 1].x.t.size() <= 400) {
            S nv = visText(outP[i + 1].x.t);
            ChapMark cn;
            if (!parseChap(nv, cn) && echoesChapNo(nv, cm.num)) { chap[i + 1] = 1; chapNo[i + 1] = cm.num; ++i; }
        }
        if (!opt.chapNorm || !cm.numeric || cm.num < 0) continue;
        // "제"/"第" + 번호 + 단위(자리표 글자: 글 전체를 본 뒤 TidyProcess가 단위를 맞춰 넣음) + " " + 부제. 영어는 "Chapter N 부제"
        int ui = 0; while (kUnitsKO[ui] && kUnitsKO[ui] != cm.unit) ++ui;
        if (!kUnitsKO[ui]) continue;
        S sub = v.substr(cm.sub, cm.subEnd - cm.sub);
        S num; for (char c : std::to_string(cm.num)) num += (C)c;
        static const char32_t* kEnWord[] = {U"Chapter", U"Chapter", U"Chapter", U"Chapter", U"Chapter", U"Volume", U"Part", U"Section"};
        const char32_t* units = chapScript == 1 ? kUnitsCN : chapScript == 2 ? kUnitsJP : kUnitsKO;
        S head = chapScript == 3 ? S(kEnWord[ui]) + U" " + num : (chapScript == 0 ? S(U"제") : S(U"第")) + num + units[ui];
        S want = head + (sub.empty() ? S() : U" " + sub);
        S old = v; { size_t a = 0; while (a < old.size() && isWS(old[a])) ++a; size_t b = old.size(); while (b > a && isWS(old[b - 1])) --b; old = old.substr(a, b - a); }
        bool changed = want != old;
        if (changed) R.titleFixes++;
        C base = chapScript == 1 ? kUnitMarkCN : chapScript == 2 ? kUnitMarkJP : kUnitMark;
        C mark = chapScript == 3 ? 0 : base + (changed ? 0x10 : 0) + ui;  // 영어는 단위 낱말이 따로 없어 맞출 것이 없음
        outP[i].x = visApply(outP[i].x, [&](const TM& x) {
            // x: 보이는 글자만. 번호 부분(앞 꾸밈·괄호 포함)은 새 글자로, 부제는 원래 글자(위치 그대로)로
            S xv = x.t;
            size_t lead = 0; while (lead < xv.size() && isWS(xv[lead])) ++lead;
            int pos = lead < x.m.size() ? x.m[lead] : x.first();
            TM r;
            S pre = want.substr(0, want.size() - sub.size() - (sub.empty() ? 0 : 1));
            for (size_t k = 0; k < pre.size(); ++k) r.add((mark && k + 1 == pre.size()) ? mark : pre[k], pos);
            if (!sub.empty()) {
                r.add(U' ', x.m[cm.sub]);
                r.add(x.sub(cm.sub, cm.subEnd - cm.sub));
            }
            return r;
        });
    }
    // 같은 회차를 나타내는 두 줄 (v2.6.1): 번호가 같은 회차 줄 둘이 잇달아 있고 그 앞뒤에는 회차 줄이 없음.
    // "【古代修真】01" / "01｜雪落他肩頭", "【古代宅鬥】02" / "第二章｜素手添香" — 합치지 않고 한 묶음으로 꾸밈
    std::vector<char> pairTop(outP.size(), 0);
    for (size_t i = 0; i + 1 < outP.size(); ++i) {
        if (!chap[i] || !chap[i + 1] || chapNo[i] < 0 || chapNo[i] != chapNo[i + 1]) continue;
        if (chapUnit[i] && chapUnit[i + 1] && chapUnit[i] != chapUnit[i + 1]) continue;  // "제1부 끝" / "제1장 새 시작"은 다른 회차
        if ((i > 0 && chap[i - 1]) || (i + 2 < outP.size() && chap[i + 2])) continue;
        pairTop[i] = 1;
        ++i;
    }
    auto pairBottom = [&](size_t i) { return i > 0 && pairTop[i - 1]; };
    auto standaloneChap = [&](size_t i) {  // 목차처럼 회차 제목이 잇달아 있지 않고, 원문에서 이미 구분선으로 꾸민 제목도 아님
        if (!chap[i]) return false;
        size_t top = pairBottom(i) ? i - 1 : i, bot = pairTop[i] ? i + 1 : i;  // 두 줄 묶음은 묶음 전체로 봄
        if ((top > 0 && chap[top - 1]) || (bot + 1 < outP.size() && chap[bot + 1])) return false;
        if (top > 0 && outP[top - 1].kind == 2 && tight(top)) return false;
        if (bot + 1 < outP.size() && outP[bot + 1].kind == 2 && tight(bot + 1)) return false;
        return true;
    };
    // 제목 위아래 점선: 길이 고정 ┈ ruleLen개 (기본 12, v2.6.0). 모바일 등 좁은 화면에서 ┈가 한글 한 글자 폭으로 보여도
    // 한 줄 안에 들어가게 짧게 둠 (제목 길이에 맞추면 긴 제목에서 점선이 두 줄로 꺾여 보임)
    const size_t ruleN = (size_t)std::min(30, std::max(4, opt.ruleLen));
    auto titleRule = [&](const TM&) { return S(ruleN, (C)0x2508); };
    for (size_t pi = 0; pi < outP.size(); ++pi) {
        auto& p = outP[pi];
        int f = p.x.first();
        if (preserve) {
            for (int k = 0; k < p.gap + (prevKind >= 0 ? 1 : 0); ++k) out.add(U'\n', f);
        } else if (prevKind >= 0 && (frameLink(pi) || inBox[pi])) {
            out.add(U"\n", f);
        } else if (prevKind >= 0 && boxEnd[pi - 1] && p.kind == 2) {
            out.add(U"\n\n", f);  // 안내 상자 다음에 바로 다음 상자
        } else if (prevKind >= 0) {
            // 원문 한 문단을 문장마다 나눈 줄 사이는 줄바꿈만, 원문 문단 사이는 빈 줄
            // 대사 앞뒤는 빈 줄로 띄움
            bool dlgNear = isDialogue(p.x.t) || prevDlg;
            // 원문에서 이미 줄만 바꾼 곳(soft)은 그대로. 우리가 문장마다 나눈 곳(cont)은 줄만 바꾸되,
            // 대사·시스템 메시지·소리 한 마디 앞뒤와 장면·시간이 바뀌는 첫머리("한편," "다음 날")는 빈 줄로 띄움
            // 장면 전환·알림 줄·소리 줄 띄우기는 뭉친 글(400자 넘는 문단)을 나눌 때만: 작가가 나눈 보통 문단은 건드리지 않음
            bool extra = p.fromLong && (prevSpecial || special(p) || startsTransition(p.x.t));
            bool joinLine = p.soft || p.speechCont || (p.cont && !dlgNear && !extra);
            // 제목·구분선 앞뒤는 빈 줄로 띄우되, 원문에서 빈 줄 없이 붙여 쓴 곳(soft)은 원문대로 줄만 바꿈
            bool blank = (opt.paraSep == 0 && !joinLine) || ((p.kind != 0 || prevKind != 0) && !p.soft);
            if ((chap[pi] && prevKind == 0) || (chap[pi - 1] && p.kind == 0)) blank = true;  // 회차 제목과 본문 사이는 늘 빈 줄 (v2.5.8)
            if (pairBottom(pi) && opt.titleMark != 0 && standaloneChap(pi)) {  // 꾸민 두 줄 회차 묶음 안은 줄바꿈만 (v2.6.1)
                out.add(U"\n", f);
            } else if (p.scene && opt.sceneMode == 1) {
                out.add(U"\n\n", f); out.add(opt.sceneMark.empty() ? S(U"* * *") : opt.sceneMark, f); out.add(U"\n\n", f);  // 장면 전환 표시
            } else {
                out.add(blank ? U"\n\n" : U"\n", f);
                if (p.scene && opt.sceneMode == 0) out.add(U'\n', f);  // 빈 줄 하나 더
            }
        }
        if (p.kind == 0) {
            if (opt.indent == 1) out.add(U" ", f);
            else if (opt.indent == 2) out.add(U"  ", f);
            else if (opt.indent == 3) out.add(U"　", f);
        }
        // 두 줄 회차 묶음(v2.6.1)은 첫 줄 위와 둘째 줄 아래에만 꾸밈
        bool top = !pairBottom(pi), bot = !pairTop[pi];
        const TM& headLine = top ? p.x : outP[pi - 1].x;
        bool mark1 = opt.titleMark == 1 && standaloneChap(pi);
        bool mark2 = opt.titleMark == 2 && standaloneChap(pi) && !chapCloseOf(firstVis(headLine.t));  // 이미 괄호로 시작하는 제목은 그대로
        int lastPos = p.x.m.empty() ? f : p.x.m.back();
        S rule = mark1 ? titleRule(p.x) : S();
        if (mark1 && top) { out.add(rule, f); out.add(U'\n', f); }
        if (mark2 && top) out.add(U"【 ", f);
        out.add(p.x);
        if (mark2 && bot) out.add(U" 】", lastPos);
        if (mark1 && bot) { out.add(U'\n', lastPos); out.add(rule, lastPos); }
        prevKind = p.kind;
        prevDlg = p.kind == 0 && (isDialogue(p.x.t) || p.speechEnd);
        prevSpecial = pi + 1 < outP.size() && outP[pi + 1].cont && outP[pi + 1].fromLong && special(p);  // 다음 줄이 이어진 줄일 때만 필요
    }
    if (preserve) {
        size_t tail = in.size();
        while (tail > 0 && (isWS(in[tail - 1]) || lineBreak(in[tail - 1]))) --tail;
        addBreaks(out, tail, in.size());
    } else out.add(U'\n', (int)in.size());

    R.outParas = (int)outP.size();
    R.doubleSpaced = dbl && opt.blankMode == 0;
    R.wrapWidth = wrap ? (CW ? CW : W) : 0;
    R.wrapCut = cut;
    R.indentMarks = indentMarks;
    if (rep) *rep = R;
    if (outMap) outMap->swap(out.m);
    return out.t;
}

// 일정한 폭(글자 수)마다 기계적으로 끊긴 줄인가 (옛 모바일 txt 등) — 줄 번호마다 비트: 1 끝이 잘린 줄, 2 첫머리가 잘린 줄
// 이런 줄의 끝·첫머리는 글 내용과 상관없는 자리라, 줄 단위로 따옴표를 옮기거나 줄을 미리 나누면
// 줄 길이가 달라져 뒤에서 끊긴 줄을 다시 이을 수 없게 됨(낱말·대사가 중간에서 끊김).
// 그래서 아래의 줄 단위 바로잡기는 이 줄들을 건드리지 않고, 줄을 이은 뒤 문단 안에서 처리하게 둠.
// 판단 기준은 정리 엔진의 고정폭 감지와 같은 방식(가장 흔한 줄 길이 ±1에 꽉 찬 줄이 몰려 있음)
static std::vector<char> fixedWidthLines(const std::u32string& in) {
    struct LI { size_t a, b; int cc, w; bool blank, cjk; };
    std::vector<LI> L;
    size_t a = 0, n = in.size();
    while (a <= n) {
        size_t b = in.find('\n', a); if (b == std::u32string::npos) b = n;
        size_t e = b; if (e > a && in[e - 1] == '\r') --e;
        LI li{a, e, 0, 0, true, false};
        for (size_t k = a; k < e; ++k) {
            C c = in[k];
            if (isInvisible(c)) continue;
            li.cc++; li.w += c == '\t' ? 4 : cw(c);
            if (!isWS(c)) li.blank = false;
            if (isHangul(c) || isKanaHan(c)) li.cjk = true;
        }
        L.push_back(li);
        if (b >= n) break;
        a = b + 1;
    }
    size_t m = L.size();
    std::vector<char> res(m, 0);
    // 다음 줄이 이어지는 줄(빈 줄 앞이 아닌 줄)의 길이만 셈
    std::vector<size_t> cont;
    for (size_t i = 0; i + 1 < m; ++i) if (!L[i].blank && !L[i + 1].blank && L[i].cjk) cont.push_back(i);
    if (cont.size() < 8) return res;
    auto pick = [&](bool byWidth, int minV, int& best) {
        std::vector<int> h;  // 길이별 줄 수 (줄 길이는 한정되어 있어 표로 셈)
        for (size_t i : cont) { int v = byWidth ? L[i].w : L[i].cc; if (v >= minV && v < 100000) { if ((size_t)v >= h.size()) h.resize(v + 1, 0); h[v]++; } }
        int bs = 0; best = 0;
        for (int v = minV; v < (int)h.size(); ++v) {
            if (!h[v]) continue;
            int s2 = h[v] + h[v - 1];
            if (s2 > bs || (s2 == bs && v > best)) { bs = s2; best = v; }
        }
        if (best < minV || bs < (int)(cont.size() * 0.35) || bs < 8) return false;
        int big = 0, tight = 0;
        for (size_t i : cont) {
            int v = byWidth ? L[i].w : L[i].cc;
            if (v * 4 >= best * 3) { big++; if (v == best || v == best - 1) tight++; }
        }
        return big >= 8 && tight * 4 >= big * 3;
    };
    int W = 0, CW = 0;
    bool byW = pick(true, 16, W);
    bool byC = !byW && pick(false, 10, CW);
    if (byW) {  // 글자 수로 세었을 때 같은 길이의 줄이 뚜렷이 더 많으면 글자 수로 자른 글 (엔진과 같은 기준)
        std::map<int, int> hc, hw;
        for (size_t i : cont) { hc[L[i].cc]++; hw[L[i].w]++; }
        int bc = 0, bs = 0;
        for (auto& kv : hc) { if (kv.first < 10) continue; int s2 = kv.second + (hc.count(kv.first - 1) ? hc[kv.first - 1] : 0); if (s2 > bs) { bs = s2; bc = kv.first; } }
        int ws2 = hw[W] + (hw.count(W - 1) ? hw[W - 1] : 0);
        if (bc && bs > ws2 && bs >= 8) { byW = false; byC = true; CW = bc; }
    }
    if (!byW && !byC) {  // 문단마다 따로 끊은 글: 가장 긴 줄 길이(±1)에 서로 다른 여러 줄이 몰림 (엔진과 같은 기준)
        auto tryTop = [&](bool byWidth, int minV, int& top) {
            top = 0;
            for (size_t i : cont) top = std::max(top, byWidth ? L[i].w : L[i].cc);
            if (top < minV) return 0;
            int cnt = 0, hgEnd = 0;
            std::vector<S> seen;
            for (size_t i : cont) {
                if ((byWidth ? L[i].w : L[i].cc) < top - 1) continue;
                cnt++;
                size_t e = L[i].b; while (e > L[i].a && (isWS(in[e - 1]) || isInvisible(in[e - 1]))) --e;
                if (e > L[i].a && isHangulSyl(in[e - 1])) hgEnd++;
            }
            if (cnt < 8 || cnt * 100 < (int)cont.size() * 4 || hgEnd * 10 < cnt * 3) return 0;
            for (size_t i : cont) {
                if (seen.size() >= 6) break;
                if ((byWidth ? L[i].w : L[i].cc) < top - 1) continue;
                S t = in.substr(L[i].a, L[i].b - L[i].a);
                if (std::find(seen.begin(), seen.end(), t) == seen.end()) seen.push_back(t);
            }
            return (cnt >= 8 && seen.size() >= 6 && cnt * 100 >= (int)cont.size() * 4 && hgEnd * 10 >= cnt * 3) ? cnt : 0;
        };
        int tW, tC;
        int nW = tryTop(true, 16, tW), nC = tryTop(false, 10, tC);
        if (nW && nW >= nC) { byW = true; W = tW; }
        else if (nC) { byC = true; CW = tC; }
        else return res;
    }
    {   // 낱말 단위로 넘긴 좁은 글은 기계적으로 끊긴 줄로 보지 않음 (엔진과 같은 기준)
        int top = 0; for (size_t i : cont) top = std::max(top, byW ? L[i].w : L[i].cc);
        WrapVote v;
        if (top <= (byW ? W : CW) + 1) for (size_t i : cont) {
            S t = in.substr(L[i].a, L[i].b - L[i].a);
            if (endKind(t) != 0 || !isHangulSyl(lastVis(t))) continue;
            size_t q = L[i + 1].a; while (q < L[i + 1].b && isWS(in[q])) ++q;
            int f = 0; for (; q < L[i + 1].b && !isWS(in[q]); ++q) if (!isInvisible(in[q])) f += byW ? cw(in[q]) : 1;
            v.add(byW ? L[i].w : L[i].cc, f, top);
        }
        if (v.word()) return res;
    }
    auto full = [&](size_t i) { return !L[i].blank && (byW ? L[i].w >= W - 1 : L[i].cc >= CW - 1); };
    // 꽉 찬 줄이 대부분 문장 끝에서 끝나면 끊긴 글이 아니라 이미 정리된 글 (엔진과 같은 기준)
    int fullN = 0, ended = 0;
    for (size_t i : cont) {
        if (!full(i)) continue;
        fullN++;
        S t = in.substr(L[i].a, L[i].b - L[i].a);
        if (endKind(t) == 2) ended++;
    }
    if (fullN >= 4 && ended * 10 >= fullN * 6) return res;
    for (size_t i = 0; i < m; ++i) {
        if (L[i].blank) continue;
        if (full(i) && i + 1 < m && !L[i + 1].blank) res[i] |= 1;         // 끝이 잘린 줄 (나누면 뒤 조각이 짧아져 다음 줄과 못 이음)
        if (i > 0 && full(i - 1) && !L[i - 1].blank) res[i] |= 2;          // 앞 줄에서 넘어온 줄 (첫머리가 잘린 자리)
    }
    return res;
}

// 대사를 닫는 곧은 따옴표가 다음 줄 첫머리로 밀려난 글 바로잡기
//   넌 죽었어...            →   넌 죽었어..."
//   "고소림의 포효에 …           고소림의 포효에 …
//   ""안 돼, 가지 마.        →   (앞 대사 끝에 ") "안 돼, 가지 마.
// 이런 글은 대사 안 문장이 한 줄씩 떨어진 채 남는다. 줄 첫머리 따옴표를 앞 줄 끝으로 옮기기만 하므로
// (사이의 줄바꿈·공백만 자리가 바뀜) 공백을 뺀 글자 차례는 원문과 같다.
// - 대상: 한글이 있는 줄. 따옴표 차례로 보아 대사가 열린 채로 줄이 따옴표로 시작하는 경우(밀려난 닫는 따옴표 후보)
// - 그 줄의 나머지 따옴표가 "앞 대사는 이미 닫혔다"고 볼 때 자연스러워야 함(여는 것은 글자 앞, 닫는 것은 글자 뒤)
// - 이렇게 볼 때만 설명되는 줄(""대사, "서술…말했다."대사)이 가까이에 둘 이상 있어야 함
//   (영문식으로 여러 문단 대사를 다시 " 로 여는 글, 짝이 하나 어긋난 보통 글은 건드리지 않음)
static const size_t kShiftWin = 400;  // 증거를 찾는 범위 (줄 수, 앞뒤)
// qc: 다룰 곧은 따옴표 (" 또는 ') — 두 가지 모두 같은 규칙. 바꿀 곳이 없으면 perm이 비고 빈 글을 돌려줌(큰 글 복사 없음)
static std::u32string fixShiftedQuotes(const std::u32string& in, std::vector<int>& perm, C qc = '"') {
    perm.clear();
    size_t n = in.size();
    if (in.find(qc) == std::u32string::npos) return {};
    {   // 후보는 줄 첫머리 따옴표뿐 — 그런 줄이 없으면 할 일이 없음 (대부분의 글은 여기서 끝남)
        bool lead = false;
        int lastOdd = 0;  // 홑따옴표: 따옴표가 든 바로 앞 줄의 따옴표 수가 홀수(열린 채)일 때만 후보 — 생각 문장('…')이 많은 보통 글은 빨리 끝냄
        for (size_t a = 0; a < in.size() && !lead;) {
            size_t f = a;
            while (f < in.size() && (isWS(in[f]) || in[f] == '\r' || isInvisible(in[f]))) ++f;
            size_t b = in.find('\n', f);
            if (f < in.size() && in[f] == qc && (qc != '\'' || lastOdd == 1)) lead = true;
            if (qc == '\'') {
                int cnt = 0;
                for (size_t k = f; k < (b == std::u32string::npos ? in.size() : b); ++k) if (in[k] == qc) cnt++;
                if (cnt) lastOdd = cnt % 2;
            }
            if (b == std::u32string::npos) break;
            a = b + 1;
        }
        if (!lead) return {};
    }
    auto blank = [](C c) { return isWS(c) || c == '\r' || c == '\n'; };
    struct Cand { size_t line, q; bool plausible, strong; };
    std::vector<Cand> cands;
    // 따옴표 안에 든 말이 서술("~물었다." "~있었다.")로 끝나는가: 짝이 하나 어긋난 글은 대사와 서술이 뒤바뀌어 보임
    std::vector<std::pair<size_t, char>> spans;  // (닫힌 줄, 서술로 끝남)
    size_t openAt = 0;
    auto narrEnd = [&](size_t a0, size_t close) {
        size_t k = close; bool dot = false;
        while (k > a0 && (blank(in[k - 1]) || isInvisible(in[k - 1]))) --k;
        while (k > a0 && (in[k - 1] == '.' || in[k - 1] == '!' || in[k - 1] == 0x2026 || in[k - 1] == '~')) { if (in[k - 1] == '.') dot = true; --k; }
        if (!dot || k < a0 + 2 || in[k - 1] != U'다') return false;
        C s2 = in[k - 2];
        return isHangulSyl(s2) && (s2 - 0xAC00) % 28 == 20;  // 받침 ㅆ: 었다·았다·였다·했다
    };
    auto closeSpan = [&](size_t i, size_t line) { spans.push_back({line, (char)narrEnd(openAt, i)}); };
    // [a0, e) 안의 문장 수와 그중 "~ㅆ다."(었다·았다·였다·했다)로 끝나는 문장 수
    auto narrCount = [&](size_t a0, size_t e, int& narr, int& total) {
        narr = total = 0;
        for (size_t k = a0; k < e; ++k) {
            C c = in[k];
            if (!(c == '.' || c == '!' || c == '?' || c == 0x2026)) continue;
            if (k + 1 < e && (in[k + 1] == '.' || in[k + 1] == '!' || in[k + 1] == '?' || in[k + 1] == 0x2026)) continue;  // 문장부호 덩어리의 끝에서 셈
            size_t q = k; while (q > a0 && (in[q - 1] == '.' || in[q - 1] == '!' || in[q - 1] == '?' || in[q - 1] == 0x2026)) --q;
            if (q == a0 || !isHangulSyl(in[q - 1])) continue;
            total++;
            if (c == '.' && in[q - 1] == U'다' && q >= a0 + 2 && isHangulSyl(in[q - 2]) && (in[q - 2] - 0xAC00) % 28 == 20) narr++;
        }
    };
    std::vector<size_t> lineStart;  // 줄 시작 위치
    bool open = false;
    size_t ln = 0, a = 0;
    while (a <= n) {
        size_t b = in.find('\n', a);
        if (b == std::u32string::npos) b = n;
        lineStart.push_back(a);
        size_t fv = a;
        while (fv < b && (blank(in[fv]) || isInvisible(in[fv]))) ++fv;
        bool hg = false;
        for (size_t i = fv; i < b; ++i) if (isHangul(in[i])) { hg = true; break; }
        // 둥근 따옴표가 섞인 줄("대사…”)은 곧은 따옴표가 둥근 것과 짝인 경우라 후보에서 뺌
        if (hg) for (size_t i = fv; i < b; ++i) {
            C x = in[i];
            if (qc == '"' ? (x == 0x201C || x == 0x201D) : (x == 0x2018 || x == 0x2019)) { hg = false; break; }
        }
        int ci = -1;          // 이 줄이 후보면 cands 번호
        int rest = 0;         // 후보 줄의 나머지 따옴표 수
        bool bad = false;     // 후보 줄의 나머지가 어색함
        for (size_t i = fv; i < b; ++i) {
            if (in[i] != qc) continue;
            if (qc == '\'') {  // 홑따옴표: 영문 줄임(It's)·숫자 앞('90년대)은 따옴표가 아님
                C pa = i > fv ? in[i - 1] : 0, na = i + 1 < b ? in[i + 1] : 0;
                if ((isAsciiAlpha(pa) && isAsciiAlpha(na)) || (isDigit(na) && (i == fv || blank(pa)))) continue;
            }
            if (i == fv) {
                // 열린 대사가 서술("~했다.")로 끝난다면 짝이 어긋난 것: 이 따옴표는 새로 여는 것으로 보고 다시 맞춤
                // 단, 이 따옴표 뒤(줄 끝까지, 다른 따옴표 없이)도 서술로 끝나면 그쪽이 서술 — 앞 대사를 닫는 밀린 따옴표로 봄
                //   "자, 다들 앉아. 오늘은 전학생이 왔다.   /   "교실이 술렁였다. … 얼굴.   (대사가 "~왔다."로 끝나는 경우)
                // (서술다운 정도 = 문장 가운데 "~ㅆ다."로 끝나는 문장의 비율, 뒤쪽이 앞 대사보다 서술다우면 닫는 것으로)
                bool afterNarr = false;
                {
                    size_t k = i + 1; while (k < b && in[k] != qc) ++k;
                    if (k >= b) {
                        int an = 0, at = 0, pn = 0, pt = 0;
                        narrCount(i + 1, b, an, at);
                        narrCount(openAt, i, pn, pt);
                        afterNarr = at > 0 && an > 0 && (pt == 0 || an * pt >= pn * at);
                    }
                }
                if (open && hg && narrEnd(openAt, i) && !afterNarr) { openAt = i + 1; }
                else if (open && hg) { ci = (int)cands.size(); cands.push_back({ln, i, false, false}); open = false; closeSpan(i, ln); }
                else if (open) { open = false; closeSpan(i, ln); }
                else { open = true; openAt = i + 1; }
                continue;
            }
            size_t p = i; while (p > fv && isInvisible(in[p - 1])) --p;
            C pc = p > fv ? in[p - 1] : 0;
            size_t q = i + 1; while (q < b && isInvisible(in[q])) ++q;
            C nc = q < b ? in[q] : 0;
            bool prevSp = pc == 0 || blank(pc), nextSp = nc == 0 || blank(nc);
            if (ci >= 0) rest++;
            bool cl;
            if (!prevSp && nextSp) { if (!open && ci >= 0) bad = true; cl = true; }        // 닫는 자리
            else if (prevSp && !nextSp) { if (open && ci >= 0) bad = true; cl = false; }   // 여는 자리
            else cl = open;
            if (cl) { if (open) closeSpan(i, ln); open = false; }
            else { open = true; openAt = i + 1; }
        }
        if (ci >= 0) {
            // 줄 첫머리 따옴표 바로 뒤가 공백이면(" 그는 말을 마치고…) 여는 따옴표일 수 없음 — 앞 대사를 닫는 것
            size_t q0 = cands[ci].q + 1;
            bool spaceAfter = q0 < b && (in[q0] == ' ' || in[q0] == 0x3000);
            cands[ci].plausible = !bad; cands[ci].strong = !bad && (rest > 0 || spaceAfter);
        }
        if (b >= n) break;
        a = b + 1; ++ln;
    }
    if (cands.empty()) return {};
    {   // 고정폭으로 끊긴 줄의 첫머리는 글 내용과 상관없는 자리 — 거기 놓인 따옴표는 밀린 것이 아님
        std::vector<char> fw = fixedWidthLines(in);
        cands.erase(std::remove_if(cands.begin(), cands.end(), [&](const Cand& cd) { return cd.line < fw.size() && (fw[cd.line] & 2); }), cands.end());
        if (cands.empty()) return {};
    }
    // 가까이에 이 방식으로만 설명되는 줄이 둘 이상 있고, 어색한 후보보다 충분히 많을 때만 옮김
    std::vector<char> take(cands.size(), 0);
    bool any = false;
    for (size_t k = 0; k < cands.size(); ++k) {
        if (!cands[k].plausible) continue;
        size_t L = cands[k].line, lo = L > kShiftWin ? L - kShiftWin : 0, hi = L + kShiftWin;
        int strong = 0, badc = 0;
        for (size_t j = k; j-- > 0 && cands[j].line >= lo;) { if (cands[j].strong) strong++; else if (!cands[j].plausible) badc++; }
        for (size_t j = k; j < cands.size() && cands[j].line <= hi; ++j) { if (cands[j].strong) strong++; else if (!cands[j].plausible) badc++; }
        int sp = 0, narr = 0;
        {
            auto it = std::lower_bound(spans.begin(), spans.end(), std::make_pair(lo, (char)0));
            for (; it != spans.end() && it->first <= hi; ++it) { sp++; if (it->second) narr++; }
        }
        // 따옴표 안이 서술로 끝나는 경우가 많으면(짝이 어긋나 대사·서술이 뒤바뀐 글) 옮기지 않음
        if (strong >= 2 && strong >= badc * 3 && narr * 6 <= sp) {
            // 앞쪽 내용 있는 줄의 끝 글자 뒤로 옮김 (그 끝 글자가 따옴표면 그대로 둠)
            size_t e = cands[k].q;
            while (e > 0 && blank(in[e - 1])) --e;
            size_t v = e; while (v > 0 && isInvisible(in[v - 1])) --v;
            if (v == 0 || in[v - 1] == qc) continue;
            bool nl = false;
            for (size_t t = e; t < cands[k].q; ++t) if (in[t] == '\n') { nl = true; break; }
            if (!nl) continue;  // 앞에 줄바꿈이 없음 (글 맨 앞 등)
            take[k] = 1; any = true;
        }
    }
    if (!any) return {};
    std::vector<size_t> insAfter;  // 이 위치 글자 뒤에 따옴표를 넣음 (차례대로)
    std::vector<size_t> from;      // 옮겨 온 따옴표의 원래 위치
    std::vector<char> skip(n, 0);
    for (size_t k = 0; k < cands.size(); ++k) {
        if (!take[k]) continue;
        size_t e = cands[k].q;
        while (e > 0 && blank(in[e - 1])) --e;
        insAfter.push_back(e - 1); from.push_back(cands[k].q); skip[cands[k].q] = 1;
    }
    std::u32string w;
    w.reserve(n);
    perm.reserve(n);
    size_t ip = 0;
    for (size_t i = 0; i < n; ++i) {
        if (!skip[i]) { w += in[i]; perm.push_back((int)i); }
        while (ip < insAfter.size() && insAfter[ip] == i) { w += qc; perm.push_back((int)from[ip]); ++ip; }
    }
    return w;
}

// 모양으로 방향이 정해진 따옴표(“” ‘’ 「」 『』)의 닫는 따옴표가 다음 줄 첫머리로 밀린 글 바로잡기
//   그가 말했다. “벌써 아침이야?        →   그가 말했다. “벌써 아침이야?”
//   ”그녀가 대답했다. “응, 일곱 시…          그녀가 대답했다. “응, 일곱 시…
// 곧은 따옴표(fixShiftedQuotes)와 같은 일을 함. 이 따옴표들은 모양으로 닫는 것임을 알 수 있으므로,
// 앞쪽에서 같은 종류의 대사가 열린 채이고 이 줄의 나머지 짝이 자연스러울 때 앞 내용 줄 끝으로 옮김
// (사이의 줄바꿈·공백만 자리가 바뀌므로 공백을 뺀 글자 차례는 원문과 같다). 고정폭으로 끊긴 줄의 첫머리는 건드리지 않음
static std::u32string fixShiftedDirectional(const std::u32string& in, std::vector<int>& perm) {
    perm.clear();
    auto openOf = [](C c) -> C { return c == 0x201D ? 0x201C : c == 0x2019 ? 0x2018 : c == 0x300D ? 0x300C : c == 0x300F ? 0x300E : 0; };
    bool any = false;
    for (C c : in) if (c == 0x201D || c == 0x2019 || c == 0x300D || c == 0x300F) { any = true; break; }
    if (!any) return {};
    auto blank = [](C c) { return isWS(c) || c == '\r' || c == '\n'; };
    struct Ln { size_t a, b, f, e; };  // 줄 [a,b), 첫·끝 보이는 글자 [f,e)
    std::vector<Ln> L;
    for (size_t a = 0; a <= in.size();) {
        size_t b = in.find('\n', a); if (b == std::u32string::npos) b = in.size();
        size_t f = a; while (f < b && (blank(in[f]) || isInvisible(in[f]))) ++f;
        size_t e = b; while (e > f && (blank(in[e - 1]) || isInvisible(in[e - 1]))) --e;
        L.push_back({a, b, f, e});
        if (b >= in.size()) break;
        a = b + 1;
    }
    std::vector<char> fw;
    bool fwDone = false;
    std::vector<std::pair<size_t, size_t>> moves;  // (앞 줄 끝 글자 위치, 옮길 따옴표 위치)
    for (size_t k = 1; k < L.size(); ++k) {
        if (L[k].f >= L[k].e) continue;
        C c = in[L[k].f];
        C o = openOf(c);
        if (!o) continue;
        size_t q = L[k].f + 1;
        if (q >= L[k].e) continue;                                   // 따옴표만 있는 줄은 따로 처리됨 (glueLoneQuotes)
        if (c == 0x2019 && isDigit(in[q])) continue;                 // ’90년대
        bool hg = false;
        for (size_t i = L[k].f; i < L[k].e; ++i) if (isHangul(in[i])) { hg = true; break; }
        if (!hg) continue;
        // 이 줄의 나머지: 같은 종류 따옴표가 닫는 것부터 나오면 안 됨 (깊이가 음수가 되지 않아야)
        int d = 0; bool bad = false;
        for (size_t i = q; i < L[k].e; ++i) { if (in[i] == o) d++; else if (in[i] == c) { if (--d < 0) { bad = true; break; } } }
        if (bad) continue;
        // 앞 내용 줄과, 거기서 위로 같은 종류의 대사가 열린 채인가 (40줄 안)
        size_t P = k;
        while (P-- > 0) if (L[P].f < L[P].e) break;
        if (P >= L.size() || L[P].f >= L[P].e) continue;
        C last = in[L[P].e - 1];
        if (last == c || last == o) continue;
        int depth = 0; bool open = false;
        for (size_t j = P + 1, cnt = 0; j-- > 0 && cnt < 40; ++cnt) {
            for (size_t i = L[j].e; i-- > L[j].f;) {
                if (in[i] == c) depth--;
                else if (in[i] == o) { depth++; if (depth > 0) { open = true; break; } }
            }
            if (open || depth < 0) break;
        }
        if (!open) continue;
        if (!fwDone) { fw = fixedWidthLines(in); fwDone = true; }
        if (k < fw.size() && (fw[k] & 2)) continue;  // 고정폭으로 끊긴 줄의 첫머리
        moves.push_back({L[P].e - 1, L[k].f});
    }
    if (moves.empty()) return {};
    std::vector<char> skip(in.size(), 0);
    for (auto& mv : moves) skip[mv.second] = 1;
    std::u32string w; w.reserve(in.size());
    perm.reserve(in.size());
    size_t mi = 0;
    for (size_t i = 0; i < in.size(); ++i) {
        if (!skip[i]) { w += in[i]; perm.push_back((int)i); }
        while (mi < moves.size() && moves[mi].first == i) { w += in[moves[mi].second]; perm.push_back((int)moves[mi].second); ++mi; }
    }
    return w;
}

// 둥근 따옴표와 곧은 따옴표가 섞여 짝을 이루는 경우("“대사" / ""대사”")를 찾아
// 곧은 쪽을 둥근 짝으로 보고 처리한 뒤, 결과에서는 원래 곧은 따옴표로 되돌린다.
static const size_t kMixQuoteSpan = 3000;
static std::u32string TidyMixed(const std::u32string& in, const TidyOptions& opt, TidyReport* rep, std::vector<int>* outMap, const BoundaryContext* context);
// 한 글 안에서 빈 줄 쓰는 방식이 크게 바뀌는 곳 찾기 (여러 소설을 이어 붙인 합본 등)
//   앞부분: 줄마다 빈 줄 / 뒷부분: 빈 줄 없이 줄바꿈만  (또는 그 반대)
// 빈 줄 구조는 글 전체를 보고 판단하므로, 이런 글은 한쪽 방식에 맞춰져 다른 쪽 문단이 틀어진다
// (빈 줄 없는 쪽의 문단이 줄바꿈만으로 이어 붙는 등). 그래서 이런 곳에서 글을 나눠 따로 정리한다.
// 두 구간 모두 충분히 길고(각 kStyleRun줄 이상) 방식이 뚜렷할 때만 나눔 — 보통 글은 한 번에 정리(예전 그대로)
static const int kStyleRun = 200;   // 한 방식이 이어져야 하는 최소 줄 수(내용 있는 줄)
static const int kStyleWin = 50;    // 방식을 보는 창(줄 수)
static std::vector<size_t> styleCuts(const std::u32string& in) {
    std::vector<size_t> cuts;
    struct L { size_t a; int gap; bool endS; };
    std::vector<L> ls;
    int gap = 0;
    size_t a = 0, n = in.size();
    while (a < n) {
        size_t b = in.find('\n', a);
        if (b == std::u32string::npos) b = n;
        size_t f = a, e = b;
        while (f < e && (isWS(in[f]) || isInvisible(in[f]) || in[f] == '\r')) ++f;
        while (e > f && (isWS(in[e - 1]) || isInvisible(in[e - 1]) || in[e - 1] == '\r')) --e;
        if (f == e) gap++;
        else {
            C x = in[e - 1];
            bool endS = isTermChar(x) || isCloseQuote(x) || x == 0x2026;
            ls.push_back({a, ls.empty() ? 0 : gap, endS});
            gap = 0;
        }
        a = b + 1;
    }
    int m = (int)ls.size();
    if (m < 2 * kStyleRun) return cuts;
    // 각 줄 둘레(앞뒤 kStyleWin/2줄)에서 빈 줄이 앞에 있는 줄의 비율로 방식 판정:
    //   1 빈 줄을 쓰는 글(줄마다 빈 줄, 또는 빈 줄로 문단을 나눈 글: 15% 이상), 0 빈 줄 없음(2% 이하), -1 애매
    // 빈 줄로 문단을 나눈 글이 섞이면 글 전체가 "문단 안 줄바꿈은 줄바꿈만"으로 판단되어,
    // 빈 줄 없이 한 줄 = 한 문단인 부분의 문단 사이에 빈 줄이 들어가지 않으므로 이 경우도 나눔
    std::vector<int> pre(m + 1, 0);
    for (int i = 0; i < m; ++i) pre[i + 1] = pre[i] + (ls[i].gap >= 1 ? 1 : 0);
    std::vector<int> st(m, -1);
    for (int i = 0; i < m; ++i) {
        int lo = std::max(1, i - kStyleWin / 2), hi = std::min(m, i + kStyleWin / 2);
        int cnt = hi - lo; if (cnt < 10) continue;
        int bl = pre[hi] - pre[lo];
        if (bl * 100 >= cnt * 15) st[i] = 1;
        else if (bl * 50 <= cnt) st[i] = 0;
    }
    // 같은 방식이 이어지는 구간 (애매한 줄은 건너뜀)
    struct Run { int s, e, k; };
    std::vector<Run> runs;
    for (int i = 0; i < m; ++i) {
        if (st[i] < 0) continue;
        if (!runs.empty() && runs.back().k == st[i]) runs.back().e = i;
        else runs.push_back({i, i, st[i]});
    }
    // 짧은 구간은 없는 것으로 보고 앞뒤를 다시 이음
    std::vector<Run> big;
    for (auto& r : runs) {
        if (r.e - r.s + 1 < kStyleRun) continue;
        if (!big.empty() && big.back().k == r.k) big.back().e = r.e;
        else big.push_back(r);
    }
    // 두 구간 모두 줄이 대개 문장 끝에서 끝나야 함 (고정폭으로 끊긴 글은 나누지 않음 — 그런 글은 따로 다룸)
    auto ended = [&](const Run& r) {
        int c = 0;
        for (int i = r.s; i <= r.e; ++i) c += ls[i].endS;
        return c * 10 >= (r.e - r.s + 1) * 6;
    };
    // 빈 줄 없는 쪽은 구간 전체에 빈 줄이 거의 없어야 함(200줄에 1개 이하) — 긴 문단이 몇 개 이어진 것뿐인
    // "빈 줄로 문단을 나눈 글"을 잘못 나누지 않게
    auto plain = [&](const Run& r) { return r.k != 0 || (pre[r.e + 1] - pre[r.s + 1]) * 200 <= (r.e - r.s + 1); };
    for (size_t k = 1; k < big.size(); ++k) {
        if (!ended(big[k - 1]) || !ended(big[k]) || !plain(big[k - 1]) || !plain(big[k])) continue;
        // 이 사이(앞뒤 창 너비만큼 넓혀)에서 방식이 바뀜. 자르는 곳은 빈 줄 다음 줄(문단 경계)로,
        // 빈 줄 없는 쪽에는 빈 줄이 가장 적고 빈 줄 쓰는 쪽에는 가장 많은 자리
        int s = std::max(big[k - 1].s + 1, big[k - 1].e + 1 - kStyleWin), e = std::min(big[k].e, big[k].s + kStyleWin);
        int kb = big[k - 1].k, c = -1;
        long bestScore = LONG_MIN;
        auto blanks = [&](int lo, int hi) { lo = std::max(lo, 0); hi = std::min(hi, m); return lo < hi ? pre[hi] - pre[lo] : 0; };
        for (int x = s; x <= e && x < m; ++x) {
            if (ls[x].gap < 1) continue;
            int before = blanks(x - kStyleWin, x), after = blanks(x + 1, x + 1 + kStyleWin);
            long sc = kb == 0 ? (long)after - 3L * before : (long)before - 3L * after;
            if (sc > bestScore) { bestScore = sc; c = x; }
        }
        if (c < 1) {  // 빈 줄이 없으면(드묾) 두 방식이 가장 잘 갈리는 자리
            c = (s + e) / 2;
        }
        int best = ls[c].gap >= 1 ? c : -1;
        for (int d = 0; d <= 5 && best < 0; ++d) {
            if (c - d >= 1 && ls[c - d - 1].endS) best = c - d;
            else if (c + d < m && c + d >= 1 && ls[c + d - 1].endS) best = c + d;
        }
        if (best < 1) best = c;
        if (best >= 1 && best < m && (cuts.empty() || ls[best].a > cuts.back())) cuts.push_back(ls[best].a);
    }
    return cuts;
}
// 줄 가운데의 "문장 끝(또는 닫는 따옴표) + 두 칸 이상 공백(전각 공백 포함)"을 줄바꿈으로 먼저 나눔
//   …하하……"　　"안 돼, 가지 마.   →   …하하……"
//                                        "안 돼, 가지 마.
// 중국 소설처럼 문단 첫머리 전각 공백 두 칸이 줄바꿈 없이 이어 붙은 글. 나중에 한 문단 안에서 나누면
// 여러 줄 대사의 닫는 따옴표와 다음 대사의 여는 따옴표가 한 줄에 겹쳐 짝을 잘못 맞추게 됨
// ("　　"를 빈 대사로 보아 닫는 따옴표가 다음 대사 앞에 붙음). 공백만 줄바꿈으로 바뀌고 글자는 그대로.
// 모든 문장 뒤에 두 칸을 치는 습관인 글은 문단 구분이 아니므로 나누지 않음 (splitWideGaps와 같은 기준, 글 전체로 셈)
static std::u32string splitWideGapLines(const std::u32string& in, std::vector<int>& perm) {
    perm.clear();
    size_t n = in.size();
    auto sp = [](C c) { return c == ' ' || c == 0x3000 || c == '\t'; };
    std::vector<std::pair<size_t, size_t>> runs;  // 나눌 공백 [a, b)
    int indent = 0;
    size_t ls = 0;  // 줄 시작
    // 고정폭으로 끊긴 줄은 여기서 나누지 않음 (줄 길이가 달라지면 끊긴 줄을 다시 잇지 못함) — 줄을 이은 뒤 문단 안에서 나눔
    std::vector<char> fw;
    bool fwDone = false;
    // bit 1: 끝이 잘린 줄 — 줄 가운데서 나누면 뒤 조각이 짧아져 다음 줄과 못 이으므로 나누지 않음
    // bit 2: 첫머리가 잘린 줄 — 첫머리 따옴표는 우연히 그 자리에 온 것이므로 옮기지 않음
    auto fixedLine = [&](size_t line, int bit = 1) {  // 필요할 때 한 번만 셈 (나눌 곳이 없는 글은 세지 않음)
        if (!fwDone) { fw = fixedWidthLines(in); fwDone = true; }
        return line < fw.size() && (fw[line] & bit);
    };
    size_t lno = 0;
    // 줄 첫머리부터 이 글자 앞까지의 상태를 지나가며 한 번씩만 셈 (줄바꿈 없는 큰 글에서 따옴표마다 줄을 다시 훑지 않게)
    bool seenContent = false, seenQuote = false;
    int seenDq = 0;                       // 줄 첫머리부터 센 곧은 따옴표 수
    size_t dqLine = std::u32string::npos; // lineDq를 센 줄의 시작
    int lineDq = 0;                       // 그 줄의 곧은 따옴표 수
    auto dqInLine = [&]() {
        if (dqLine != ls) { dqLine = ls; lineDq = 0; for (size_t k = ls; k < n && in[k] != '\n'; ++k) if (in[k] == '"') ++lineDq; }
        return lineDq;
    };
    // 이 자리부터 줄 끝까지 짝 없는 닫는 따옴표가 있는지: 줄마다·따옴표 종류마다 뒤에서부터 한 번만 셈
    struct StrayTab { size_t line = std::u32string::npos; std::vector<int> low; };
    StrayTab strayTab[4];
    auto strayAfter = [&](size_t from, C oq, C cq, int kind) {
        StrayTab& T = strayTab[kind];
        if (T.line != ls) {
            size_t e = ls; while (e < n && in[e] != '\n') ++e;
            T.line = ls;
            T.low.assign(e - ls + 1, 0);  // low[k]: k부터 읽을 때 (연 수 - 닫은 수)가 가장 낮아지는 값
            for (size_t k = e; k-- > ls;) { int v = in[k] == oq ? 1 : in[k] == cq ? -1 : 0; T.low[k - ls] = std::min(0, v + T.low[k - ls + 1]); }
        }
        return T.low[from - ls] < 0;
    };
    for (size_t i = 0; i < n; ++i) {
        C c = in[i];
        if (c == '\n') { ls = i + 1; ++lno; seenContent = seenQuote = false; seenDq = 0; continue; }
        const bool content = seenContent, firstQ = !seenQuote;  // content: 이 글자 앞에 줄 내용이 있음 (줄 첫머리 들여쓰기 뒤가 아님), firstQ: 앞에 따옴표가 없음
        const int before = seenDq;
        if (!seenContent && !sp(c) && !isInvisible(c)) seenContent = true;
        if (c == '"') ++seenDq;
        if (c == '"' || c == 0x201C || c == 0x201D || (c >= 0x300C && c <= 0x300F) || c == 0x2018 || c == 0x2019) seenQuote = true;
        if (!(isTermChar(c) || isCloseQuote(c))) continue;
        size_t j = i + 1; int full = 0;
        while (j < n && sp(in[j])) { if (in[j] == 0x3000) full++; ++j; }
        auto cjkLine = [&]() {  // 한글·한자·가나가 있는 줄만 (영문 소설의 문장 뒤 두 칸 띄어쓰기 등은 건드리지 않음)
            for (size_t k = ls; k < n && in[k] != '\n'; ++k) if (isHangul(in[k]) || isKanaHan(in[k])) return true;
            return false;
        };
        // 대사를 닫는 따옴표 바로 뒤에서 다음 대사가 열리는 곳 — 여러 줄 대사의 끝과 다음 대사가 한 줄에 붙은 것:
        //   …하하……"　　"안 돼   (전각 공백 든 넓은 공백)
        //   …것이다!" "너는…      (줄의 첫 따옴표가 글자 바로 뒤에 붙은 닫는 따옴표 — 앞 줄에서 연 대사를 닫음)
        //   …주마!""오랜만에…     (띄어쓰기 없이 붙은 것도)
        //   " "연아, …           (줄 첫머리의 닫는 따옴표 + 공백 + 다음 대사)
        // 그대로 두면 "　　" / " " 를 빈 대사로 짝지어 닫는 따옴표가 다음 대사 앞에 붙음(""안 돼)
        if (c != '\'' && isCloseQuote(c) && j < n && (in[j] == '"' || in[j] == 0x201C || in[j] == 0x300C || in[j] == 0x300E || in[j] == 0x2018)) {
            bool j0 = full >= 1 && j - (i + 1) >= 2;
            bool j1 = content && firstQ && i > ls && !sp(in[i - 1]) && !isInvisible(in[i - 1]);
            bool j2 = !content && j > i + 1;
            if ((j0 || j1 || j2) && cjkLine() && !fixedLine(lno)) { indent++; runs.push_back({i + 1, j}); continue; }
        }
        // 문장이 끝난 대사의 닫는 따옴표 바로 뒤에 띄어쓰기 없이 서술이 붙은 곳(…가면 안 된다고……"류광다가):
        // 원문의 문단 경계가 사라진 것 — 줄을 나눔. 말을 받는 말·조사("…"라고, "…"하고, "…"는)는 붙여 둠.
        // 곧은 따옴표는 같은 줄에서 앞에 따옴표가 홀수 개 있어 닫는 것이 확실할 때만 (말했다."대사 처럼 여는 것과 헷갈리지 않게)
        if (j == i + 1 && j < n && isHangulSyl(in[j]) && c != '\'' && isCloseQuote(c) && content) {
            size_t pv = i; while (pv > ls && isInvisible(in[pv - 1])) --pv;
            C pc = pv > ls ? in[pv - 1] : 0;
            bool ended = isTermChar(pc) || pc == 0x3002 || pc == 0xFF01 || pc == 0xFF1F;
            bool closer = ended && (c != '"' || before % 2 == 1);
            // 따옴표 앞이 서술 끝("…말했다.")이면 서술 뒤에 붙은 여는 따옴표일 수 있음 (줄 첫머리 따옴표가 밀린 닫는 것인 글)
            if (closer && c == '"' && pv - ls >= 3 && pc == '.' && in[pv - 2] == U'다' && isHangulSyl(in[pv - 3]) && (in[pv - 3] - 0xAC00) % 28 == 20)
                closer = false;
            // 줄의 나머지에 같은 닫는 따옴표가 또 있으면(짝 없는 군더더기) 나누지 않음
            if (closer) {
                bool stray;
                if (c == '"') stray = (dqInLine() - before - 1) % 2 == 1;
                else {
                    C oq = c == 0x300D ? 0x300C : c == 0x300F ? 0x300E : c == 0x201D ? 0x201C : c == 0x2019 ? 0x2018 : c;
                    int kind = c == 0x300D ? 0 : c == 0x300F ? 1 : c == 0x201D ? 2 : c == 0x2019 ? 3 : -1;
                    stray = kind >= 0 && strayAfter(j, oq, c, kind);  // 그 밖의 닫는 글자(» ›)는 짝을 따지지 않음
                }
                if (stray) closer = false;
            }
            if (ended && closer && cjkLine()) {
                // 붙여 둘 말: 여러 글자짜리는 그 말로 시작하면, 한 글자짜리는 그 글자만 있는 낱말이면
                static const char32_t* multi[] = {U"라고", U"이라고", U"하고", U"하며", U"하면서", U"하는", U"하자", U"하니", U"하더니", U"하던", U"하곤",
                    U"하여", U"해서", U"했", U"하였", U"한다", U"할", U"함", U"라며", U"이라며", U"라는", U"이라는", U"라니", U"이라니", U"라던",
                    U"이란", U"냐고", U"느냐고", U"냐는", U"냐며", U"니까", U"면서", U"으로", U"까지", U"처럼", U"보다", U"마저", U"조차",
                    U"라고요", U"하구", U"이라", U"라", U"란", nullptr};
                static const char32_t single[] = U"며고는은를을와과에로도만이가의한";
                size_t e = j; while (e < n && isHangulSyl(in[e])) ++e;
                bool glue = false;
                for (int k = 0; multi[k] && !glue; ++k) {
                    S w = multi[k];
                    if (in.compare(j, w.size(), w) == 0) glue = true;
                }
                if (!glue && e - j == 1) for (const char32_t* q = single; *q; ++q) if (in[j] == *q) { glue = true; break; }
                if (!glue && !fixedLine(lno)) { indent++; runs.push_back({i + 1, i + 1}); continue; }
            }
        }
        if (j == i + 1) continue;  // 뒤에 공백 없음
        bool junction = false;
        if (!content && !isTermChar(c) && full < 2) continue;  // 줄 첫머리 닫는 따옴표 + 전각 두 칸만 (위)
        if (j >= n || in[j] == '\n' || in[j] == '\r') continue;      // 줄 끝 공백
        if (isTermChar(in[j])) continue;
        if ((full >= 2 || junction) && !fixedLine(lno)) { indent++; runs.push_back({i + 1, j}); }  // 전각 두 칸 들여쓰기가 붙은 것 / 대사 사이
        // 그 밖의 넓은 공백은 여기서 나누지 않음: 고정폭으로 끊긴 글을 이어 붙인 뒤 splitWideGaps가 문단 안에서 판단
    }
    // 회차 머리말이 본문 줄에 붙은 곳 (여러 글을 이어 붙이다 줄바꿈이 사라진 것):
    //   …애원하게 만들겠다고……# 【홍안타지의천루】（6-7）… 글자 수: 12757밤이 깊게 드리우고,…
    //   → "# 【" 앞과 "글자 수: 숫자" 뒤에서 줄을 나눔
    {
        size_t lsx = 0, lnx = 0;
        for (size_t i = 0; i < n; ++i) {
            if (in[i] == '\n') { lsx = i + 1; ++lnx; continue; }
            if (in[i] == '#' && i > lsx) {
                size_t k = i + 1; while (k < n && sp(in[k])) ++k;
                bool content = false;
                for (size_t q = lsx; q < i; ++q) if (!sp(in[q]) && !isInvisible(in[q])) { content = true; break; }
                size_t a = i; while (a > lsx && sp(in[a - 1])) --a;  // 앞 공백은 줄바꿈으로
                C pc = a > lsx ? in[a - 1] : 0;   // 앞 글이 문장 끝(…다. ……! 닫는 따옴표)일 때만
                // "# 【" (# 뒤 한 칸, 마크다운 제목 꼴)은 앞 글과 상관없이, "#【"은 앞 글이 문장 끝일 때만
                bool mdHead = k == i + 2 && in[i + 1] == ' ' && in[k] == 0x3010 && in.find(0x3011, k) != std::u32string::npos && in.find(0x3011, k) < k + 60;
                if (content && k < n && (in[k] == 0x3010 || in[k] == 0x300A) &&
                    (mdHead || isTermChar(pc) || isCloseQuote(pc) || isBrClose(pc) || pc == 0x3002 || pc == 0xFF01 || pc == 0xFF1F)) {
                    if (!fixedLine(lnx)) { runs.push_back({a, i}); indent++; }
                }
            }
            // 글자 수: 12757밤이…  /  글자수：12,757밤이…
            if (in[i] == U'글' && in.compare(i, 2, U"글자") == 0) {
                size_t k = i + 2; while (k < n && sp(in[k])) ++k;
                if (k < n && in[k] == U'수') {
                    ++k; while (k < n && sp(in[k])) ++k;
                    if (k < n && (in[k] == ':' || in[k] == 0xFF1A)) {
                        ++k; while (k < n && sp(in[k])) ++k;
                        size_t d = k; while (d < n && (isDigit(in[d]) || in[d] == ',')) ++d;
                        if (d > k && d < n && (isHangulSyl(in[d]) || isKanaHan(in[d])) && !fixedLine(lnx)) { runs.push_back({d, d}); indent++; }
                    }
                }
            }
        }
        std::sort(runs.begin(), runs.end());
        runs.erase(std::unique(runs.begin(), runs.end(), [](const std::pair<size_t, size_t>& x, const std::pair<size_t, size_t>& y) { return x.first == y.first; }), runs.end());
    }
    // 줄 첫머리 닫는 따옴표 + 공백 + 서술(" 그는 말을 마치고…): 앞 줄에서 연 대사를 닫는 따옴표가 줄바꿈 뒤로 밀린 것.
    // 앞 줄(내용 있는) 끝으로 옮김. 그 줄의 곧은 따옴표가 하나(홀수)뿐이고, 바로 앞의 따옴표 든 줄에서 대사가 열린 채일 때만
    std::vector<std::pair<size_t, size_t>> moves;  // (앞 줄 끝 글자 위치, 옮길 따옴표 위치)
    {
        std::vector<std::pair<size_t, size_t>> lines;  // [a, b)
        for (size_t a = 0; a <= n;) { size_t b = in.find('\n', a); if (b == std::u32string::npos) b = n; lines.push_back({a, b}); a = b + 1; }
        auto fv = [&](size_t a, size_t b) { while (a < b && (sp(in[a]) || in[a] == '\r' || isInvisible(in[a]))) ++a; return a; };
        auto lv = [&](size_t a, size_t b) { while (b > a && (sp(in[b - 1]) || in[b - 1] == '\r' || isInvisible(in[b - 1]))) --b; return b; };
        for (size_t L = 1; L < lines.size(); ++L) {
            size_t a = lines[L].first, b = lines[L].second, f = fv(a, b);
            if (f + 2 >= b || in[f] != '"' || !(in[f + 1] == ' ' || in[f + 1] == 0x3000)) continue;
            if (fixedLine(L, 3)) continue;  // 고정폭으로 끊긴 줄의 첫머리 따옴표를 앞 줄로 옮기지 않음 (두 줄 길이가 바뀜)
            if (in[f + 1] == 0x3000 && in[f + 2] == 0x3000) continue;  // "　　 은 위에서 줄을 나눔
            int dq = 0; bool hg = false;
            for (size_t k = f; k < b; ++k) { if (in[k] == '"') dq++; if (isHangul(in[k])) hg = true; }
            if (dq % 2 == 0 || !hg) continue;
            size_t g = f + 1; while (g < b && sp(in[g])) ++g;
            if (g >= b || in[g] == '"') continue;
            // 앞 내용 줄
            size_t P = L; size_t pe = 0;
            while (P-- > 0) { pe = lv(lines[P].first, lines[P].second); if (pe > fv(lines[P].first, lines[P].second)) break; }
            if (P >= lines.size() || pe == 0 || in[pe - 1] == '"' || isCloseQuote(in[pe - 1])) continue;
            // 대사가 열린 채인가: 앞쪽 40줄 안에서 따옴표가 든 가장 가까운 줄에 닫는 자리의 따옴표(뒤가 공백·줄 끝)가
            // 하나도 없고, 마지막 따옴표 뒤에 글자가 있으면 열린 채로 봄 (번역문의 군더더기 따옴표 "너무나"아름다워"도 견딤)
            bool open = false;
            for (size_t Q = P + 1, cnt = 0; Q-- > 0 && cnt < 40; ++cnt) {
                size_t qa = lines[Q].first, qb = lines[Q].second, last = SIZE_MAX; int c2 = 0; bool closer = false;
                size_t qe = lv(qa, qb);
                for (size_t k = qa; k < qb; ++k) if (in[k] == '"') {
                    c2++; last = k;
                    if (k + 1 >= qe || sp(in[k + 1])) closer = true;
                }
                if (!c2) continue;
                open = !closer && last + 1 < qe;
                break;
            }
            if (open) { moves.push_back({pe - 1, f}); indent++; }
        }
    }
    // 나눌 곳이 없으면 그대로
    if (indent < 1) return in;
    std::u32string w;
    w.reserve(n);
    perm.reserve(n);
    std::vector<char> skip(n, 0);
    std::vector<std::pair<size_t, size_t>> ins;  // (이 글자 뒤에, 옮겨 올 따옴표)
    for (auto& mv : moves) { skip[mv.second] = 1; ins.push_back(mv); }
    std::sort(ins.begin(), ins.end());
    size_t r = 0, ip = 0;
    for (size_t i = 0; i < n; ++i) {
        if (r < runs.size() && i == runs[r].first) {
            w += U'\n'; perm.push_back((int)i);   // 공백 자리에 줄바꿈 하나, 나머지 공백은 뺌
            i = runs[r].second - 1; ++r;
            continue;
        }
        if (!skip[i]) { w += in[i]; perm.push_back((int)i); }
        while (ip < ins.size() && ins[ip].first == i) { w += U'"'; perm.push_back((int)ins[ip].second); ++ip; }
    }
    return w;
}
static std::u32string TidyWhole(const std::u32string& in, const TidyOptions& opt, TidyReport* rep, std::vector<int>* outMap, const BoundaryContext* context);
static std::u32string TidySplit(const std::u32string& in, const TidyOptions& opt, TidyReport* rep, std::vector<int>* outMap, const BoundaryContext* context);
// 짝 잃은 따옴표 하나만 남은 줄(원문의 뒤집힌 「」·짝 안 맞는 따옴표에서 생김)은 앞 줄 끝에 붙임 — 원문에서도 그 자리
static void glueLoneQuotes(std::u32string& out, std::vector<int>* map) {
    auto isQ = [](C c) { return c == '"' || c == 0x201C || c == 0x201D || c == 0x300C || c == 0x300D || c == 0x300E || c == 0x300F || c == 0x2018 || c == 0x2019; };
    std::vector<char> del(out.size(), 0);
    bool any = false;
    size_t a = 0, n = out.size();
    while (a < n) {
        size_t b = out.find(U'\n', a); if (b == std::u32string::npos) b = n;
        size_t f = a, e = b;
        while (f < e && (isWS(out[f]) || out[f] == '\r')) ++f;
        while (e > f && (isWS(out[e - 1]) || out[e - 1] == '\r')) --e;
        if (e == f + 1 && isQ(out[f]) && a > 0) {
            // 앞 내용 줄 끝을 찾아, 그 뒤부터 이 따옴표 앞까지(줄바꿈·빈 줄) 지움
            size_t k = a;
            while (k > 0 && (out[k - 1] == '\n' || out[k - 1] == '\r' || isWS(out[k - 1]))) --k;
            if (k > 0 && !isQ(out[k - 1])) { for (size_t q = k; q < f; ++q) del[q] = 1; any = true; }
        }
        a = b + 1;
    }
    if (!any) return;
    std::u32string w; std::vector<int> m;
    for (size_t i = 0; i < n; ++i) if (!del[i]) { w += out[i]; if (map && i < map->size()) m.push_back((*map)[i]); }
    out.swap(w);
    if (map) map->swap(m);
}
// 여러 모양의 따옴표를 정리하는 동안만 엔진이 아는 모양으로 바꿔 둠 (결과에서는 [따옴표: 그대로]면 원래 모양으로 되돌림)
//   전각 ＂ → "        〝 → “   〞 〟 → ”
//   곧은 작은따옴표 ' 와 전각 ＇ (한글이 있는 줄에서, 짝이 맞는 것만) → ‘ ’
//     — 생각·혼잣말('정말 그럴까? / 아니야.')이 여러 줄에 걸쳐도 큰따옴표 대사처럼 한 덩어리로.
//       영문 줄임표(It's)·숫자 앞('90년대)처럼 짝이 없는 것은 그대로 둠
static std::u32string normalizeQuotes(const std::u32string& in, std::vector<std::pair<size_t, C>>& conv) {
    conv.clear();
    std::u32string w = in;
    size_t n = in.size();
    for (size_t i = 0; i < n; ++i) {
        C c = in[i], r = 0;
        if (c == 0xFF02) r = '"';
        else if (c == 0x301D) r = 0x201C;
        else if (c == 0x301E || c == 0x301F) r = 0x201D;
        if (r) { conv.push_back({i, c}); w[i] = r; }
    }
    // 작은따옴표: 자리로 여는 것/닫는 것을 가리고, 가까이(1,500자 안)에서 짝이 맞을 때만 바꿈
    auto sp = [](C c) { return c == 0 || isWS(c) || c == '\n' || c == '\r'; };
    auto openCtx = [](C c) { return c == '(' || c == '[' || c == 0x201C || c == '"' || c == 0x300C || c == 0x300E || c == 0x2014 || c == 0x2015; };
    size_t pend = SIZE_MAX, ls = 0;
    bool hg = false;
    auto lineHangul = [&](size_t a) {  // 한글이 있는 줄 (글자 없이 문장부호·따옴표만 있는 줄은 앞 줄에 딸린 것으로 봄)
        bool letter = false;
        for (size_t k = a; k < n && in[k] != '\n'; ++k) { if (isHangul(in[k])) return true; if (isAsciiAlpha(in[k]) || isKanaHan(in[k]) || isDigit(in[k])) letter = true; }
        return !letter;
    };
    hg = lineHangul(0);
    for (size_t i = 0; i < n; ++i) {
        C c = in[i];
        if (c == '\n') { ls = i + 1; hg = lineHangul(ls); continue; }
        if (c != '\'' && c != 0xFF07) continue;
        if (!hg) { pend = SIZE_MAX; continue; }
        C pc = i > ls ? in[i - 1] : 0, nc = i + 1 < n ? in[i + 1] : 0;
        if (isAsciiAlpha(pc) && isAsciiAlpha(nc)) continue;            // It's
        bool canOpen = (sp(pc) || openCtx(pc) || i == ls) && !sp(nc);
        bool canClose = !sp(pc) && !openCtx(pc) && (sp(nc) || isTermChar(nc) || isCloseQuote(nc) || nc == ',' || nc == ')' ||
                        isTermChar(pc) || isHangulSyl(nc));
        if (i == ls && (nc == 0 || nc == '\n' || nc == '\r')) { canOpen = false; canClose = true; }  // 홀로 한 줄을 차지한 ' (생각을 닫는 것)
        if (pend != SIZE_MAX && canClose && i - pend <= 1500) {
            conv.push_back({pend, in[pend]}); w[pend] = 0x2018;
            conv.push_back({i, c}); w[i] = 0x2019;
            pend = SIZE_MAX;
        } else if (canOpen) pend = i;
        else if (canClose) pend = SIZE_MAX;
    }
    // 따옴표 대신 쓰는 기호 (한글 줄에서, 가까이 짝이 맞을 때만):
    //   ┌ └ … ┐ ┘ → 「 」     « » → “ ”     ‹ › → ‘ ’     ` … ´ (또는 ') → ‘ ’
    // 선 긋기(─ │ 등)가 든 줄(표·상자 그림)은 건드리지 않음
    struct Kind { C o1, o2, c1, c2, c3; C to, tc; };
    static const Kind kinds[] = {
        {0x250C, 0x2514, 0x2510, 0x2518, 0, 0x300C, 0x300D},
        {0x00AB, 0, 0x00BB, 0, 0, 0x201C, 0x201D},
        {0x2039, 0, 0x203A, 0, 0, 0x2018, 0x2019},
        {0x0060, 0, 0x00B4, '\'', 0x2019, 0x2018, 0x2019},
    };
    auto boxLine = [&](size_t a) {
        for (size_t k = a; k < n && in[k] != '\n'; ++k) { C c = in[k]; if (c == 0x2500 || c == 0x2502 || c == 0x251C || c == 0x2524 || c == 0x252C || c == 0x2534 || c == 0x253C || c == 0x2501 || c == 0x2503) return true; }
        return false;
    };
    for (const Kind& kd : kinds) {
        bool any = false;
        for (size_t i = 0; i < n && !any; ++i) if (in[i] == kd.o1 || (kd.o2 && in[i] == kd.o2)) any = true;
        if (!any) continue;
        size_t pend2 = SIZE_MAX, ls2 = 0;
        bool ok = lineHangul(0) && !boxLine(0);
        for (size_t i = 0; i < n; ++i) {
            C c = in[i];
            if (c == '\n') { ls2 = i + 1; ok = lineHangul(ls2) && !boxLine(ls2); continue; }
            if (!ok) { if (c == kd.o1 || c == kd.c1) pend2 = SIZE_MAX; continue; }
            bool isO = c == kd.o1 || (kd.o2 && c == kd.o2);
            bool isC = c == kd.c1 || (kd.c2 && c == kd.c2) || (kd.c3 && c == kd.c3);
            if (!isO && !isC) continue;
            if (isC && pend2 != SIZE_MAX && i - pend2 <= 1500 && w[i] == c) {
                conv.push_back({pend2, in[pend2]}); w[pend2] = kd.to;
                conv.push_back({i, in[i]}); w[i] = kd.tc;
                pend2 = SIZE_MAX;
            } else if (isO) pend2 = i;
        }
    }
    std::sort(conv.begin(), conv.end());
    conv.erase(std::unique(conv.begin(), conv.end(), [](const std::pair<size_t, C>& a, const std::pair<size_t, C>& b) { return a.first == b.first; }), conv.end());
    return w;
}
// 줄 첫머리가 "제N장 "/"第N章 " 꼴인 줄의 서로 다른 번호 수 (100개까지만 셈)
static int countChapterLines(const std::u32string& in) {
    std::vector<long> nums;
    size_t a = 0, n = in.size();
    while (a < n && nums.size() < 100) {
        size_t b = in.find('\n', a); if (b == std::u32string::npos) b = n;
        size_t k = a; while (k < b && (isWS(in[k]) || isInvisible(in[k]))) ++k;
        if (k < b && in[k] == 0xC81C && b - k <= 300) {
            S v = visText(std::u32string_view(in).substr(k, b - k));
            size_t mlen; ChapMark cm; bool strong;
            if (chapLead(v, 0, mlen, strong) && mlen < v.size() && (isWS(v[mlen]) || v[mlen] == '.' || v[mlen] == ':' || v[mlen] == 0xFF1A) &&
                parseChap(v, cm) && cm.numeric && std::find(nums.begin(), nums.end(), cm.num) == nums.end())
                nums.push_back(cm.num);
        }
        a = b + 1;
    }
    return (int)nums.size();
}
static std::u32string TidyBody(const std::u32string& inRaw, const TidyOptions& opt, TidyReport* rep, std::vector<int>* outMap, const BoundaryContext* context) {
    struct ChapCount { int old; ChapCount(int v) : old(g_chapDistinct) { g_chapDistinct = v; } ~ChapCount() { g_chapDistinct = old; } } chapCount{countChapterLines(inRaw)};
    chapseries::Series series = chapseries::detect(inRaw);  // 반복 회차 모양: 글 전체로 한 번 (v2.6.1)
    struct SeriesSet { const chapseries::Series* old; SeriesSet(const chapseries::Series* v) : old(g_series) { g_series = v->empty() ? nullptr : v; } ~SeriesSet() { g_series = old; } } seriesSet{&series};
    // 곧은 홑따옴표(')의 닫는 것이 다음 줄 첫머리로 밀린 글도 큰따옴표와 같은 규칙으로 먼저 바로잡음
    // (그래야 아래에서 짝을 맞춰 ‘ ’로 보고 큰따옴표 대사처럼 정리함)
    std::vector<int> permQ;
    const bool preserve = opt.splitMode == 2;
    std::u32string inS = preserve && opt.joinMode == 1 ? S() : fixShiftedQuotes(inRaw, permQ, '\'');
    const std::u32string& in0 = permQ.empty() ? inRaw : inS;
    std::vector<std::pair<size_t, C>> conv;
    std::u32string inq = normalizeQuotes(in0, conv);
    const std::u32string& in = conv.empty() ? in0 : inq;
    bool needMap = outMap || (!conv.empty() && opt.quoteMode == 0);
    std::vector<int> perm;
    std::u32string w = preserve ? S() : splitWideGapLines(in, perm);
    std::vector<int> m;
    std::u32string out;
    BoundaryContext quoteContext{context,&permQ};
    BoundaryContext wideContext{&quoteContext,&perm};
    auto* qc=context?&quoteContext:nullptr;
    if (preserve) out = opt.joinMode == 1 ? TidyMixed(in, opt, rep, needMap ? &m : nullptr,qc) : TidyWhole(in, opt, rep, needMap ? &m : nullptr,qc);
    else if (perm.empty()) out = TidySplit(in, opt, rep, needMap ? &m : nullptr,qc);
    else {
        out = TidySplit(w, opt, rep, needMap ? &m : nullptr,context?&wideContext:nullptr);
        if (needMap) {
            for (int& v : m) {
                if (v >= 0 && (size_t)v < perm.size()) v = perm[v];
                else if (v >= 0) v = (int)in.size();
            }
        }
    }
    if (!preserve) glueLoneQuotes(out, needMap ? &m : nullptr);
    if (!conv.empty() && opt.quoteMode == 0) {  // "그대로": 바꿔 본 따옴표를 원래 모양으로
        for (size_t k = 0; k < out.size() && k < m.size(); ++k) {
            C c = out[k];
            if (m[k] < 0 || !(c == '"' || c == 0x201C || c == 0x201D || c == 0x2018 || c == 0x2019 || c == 0x300C || c == 0x300D)) continue;
            auto it = std::lower_bound(conv.begin(), conv.end(), std::make_pair((size_t)m[k], (C)0));
            if (it != conv.end() && it->first == (size_t)m[k]) out[k] = it->second;
        }
    }
    if (opt.chapNorm) {
        // [제목 규격화] 단위 맞추기 (v2.5.8): 글 전체에서 가장 많이 쓴 단위(화·장·회·편·막)로 맞춤.
        // 다른 단위의 번호가 그 단위 번호와 겹치면(1부 1장 … 처럼 층이 다른 단위) 그 단위는 그대로 둠. 권·부·절은 늘 그대로
        auto isMark = [](C c) { return c >= kUnitMarkJP && c < kUnitMarkJP + 0x60 && (c & 0xF) < 8; };
        auto unitsOf = [](C c) { return c >= kUnitMark ? kUnitsKO : c >= kUnitMarkCN ? kUnitsCN : kUnitsJP; };
        std::vector<long> nums[8];
        for (size_t k = 1; k < out.size(); ++k) {
            if (!isMark(out[k]) || !isDigit(out[k - 1])) continue;
            size_t d = k; while (d > 0 && out[d - 1] >= '0' && out[d - 1] <= '9') --d;
            long v = 0; for (size_t q = d; q < k && q - d < 9; ++q) v = v * 10 + (out[q] - '0');
            nums[out[k] & 0xF].push_back(v);
        }
        int to[8] = {0, 1, 2, 3, 4, 5, 6, 7}, M = -1;
        for (int u = 0; u < 5; ++u) if (!nums[u].empty() && (M < 0 || nums[u].size() > nums[M].size())) M = u;
        if (M >= 0) {
            std::vector<long> mm = nums[M];
            std::sort(mm.begin(), mm.end());
            for (int u = 0; u < 5; ++u) {
                if (u == M || nums[u].empty()) continue;
                bool overlap = false;
                for (long v : nums[u]) if (std::binary_search(mm.begin(), mm.end(), v)) { overlap = true; break; }
                if (!overlap) to[u] = M;
            }
        }
        int extra = 0;
        for (size_t k = 1; k < out.size(); ++k) {
            C c = out[k];
            if (!isMark(c) || !isDigit(out[k - 1])) continue;
            int u = c & 0xF;
            if (!(c & 0x10) && to[u] != u) extra++;
            out[k] = unitsOf(c)[to[u]];
        }
        if (rep) rep->titleFixes += extra;
    }
    if (outMap) {
        if (!permQ.empty()) for (int& v : m) if (v >= 0 && (size_t)v < permQ.size()) v = permQ[v];
        outMap->swap(m);
    }
    return out;
}
// ---------------------------------------------------------------------------
// 야문 Novel Translator가 결과 맨 위에 붙이는 두 칸 — [작품 소개]…[소개 끝], [간략 요약]…[요약 끝] (v2.6.1 보완)
// 소설 본문이 아니라 번역기가 정한 모양의 머리말이라 본문 규칙(빈 줄 넣기·끊긴 줄 합치기·따옴표 바꾸기 등)을 적용하지 않음:
//  · 한 줄에 붙은 문장은 문장 끝에서 줄바꿈만 함(빈 줄 없음). 숫자·약어·따옴표/괄호 안·말줄임표·파일 이름(…txt)에서는 나누지 않음
//  · 원래 빈 줄은 문단 구분이라 하나로 둠, 줄은 합치지 않음(파일 이름·원문 정보·번역 결과 줄도 각각 한 줄)
//  · 예전 정리로 한 줄에 붙어 버린 "원문 정보 ·" "번역 결과 ·" "파일 이름 ·" 줄은 다시 나눔
namespace {
const std::u32string kBoxHeads[2] = {U"[작품 소개]", U"[간략 요약]"};
const std::u32string kBoxTails[2] = {U"[소개 끝]", U"[요약 끝]"};
const std::u32string kBoxLabels[3] = {U"파일 이름 · ", U"원문 정보 · ", U"번역 결과 · "};
const size_t kBoxMaxLines = 400, kBoxMaxChars = 40000;

std::u32string boxKey(const std::u32string& in, size_t a, size_t b) {  // 줄의 보이는 글자만 (앞뒤 공백·제로폭 뺌)
    std::u32string k;
    for (size_t i = a; i < b; ++i) if (!isInvisible(in[i]) && in[i] != '\r') k += in[i];
    size_t x = k.find_first_not_of(U" \t　"), y = k.find_last_not_of(U" \t　");
    return x == std::u32string::npos ? std::u32string() : k.substr(x, y - x + 1);
}
// 두 칸의 범위 [시작, 끝) — 머리 줄 첫 글자부터 꼬리 줄 끝(줄바꿈 앞)까지
std::vector<std::pair<size_t, size_t>> findBoxes(const std::u32string& in) {
    std::vector<std::pair<size_t, size_t>> r;
    std::vector<std::pair<size_t, size_t>> lines;
    for (size_t a = 0; a <= in.size();) {
        size_t b = in.find('\n', a);
        if (b == std::u32string::npos) b = in.size();
        lines.push_back({a, b});
        a = b + 1;
        if (b == in.size()) break;
    }
    for (size_t i = 0; i < lines.size(); ++i) {
        std::u32string k = boxKey(in, lines[i].first, lines[i].second);
        int t = k == kBoxHeads[0] ? 0 : k == kBoxHeads[1] ? 1 : -1;
        if (t < 0) continue;
        for (size_t j = i + 1; j < lines.size() && j - i <= kBoxMaxLines && lines[j].first - lines[i].first <= kBoxMaxChars; ++j) {
            std::u32string kj = boxKey(in, lines[j].first, lines[j].second);
            if (kj == kBoxHeads[0] || kj == kBoxHeads[1]) break;
            if (kj == kBoxTails[t]) { r.push_back({lines[i].first, lines[j].second}); i = j; break; }
        }
    }
    return r;
}
bool boxOpener(C c) { return c == '"' || c == 0x201C || c == 0x2018 || c == 0x300C || c == 0x300E || c == '(' || c == 0xFF08 || c == '[' || c == 0x3010 || c == 0x3008 || c == 0x300A; }
C boxCloserOf(C c) {
    switch (c) { case '"': return '"'; case 0x201C: return 0x201D; case 0x2018: return 0x2019; case 0x300C: return 0x300D; case 0x300E: return 0x300F;
                 case '(': return ')'; case 0xFF08: return 0xFF09; case '[': return ']'; case 0x3010: return 0x3011; case 0x3008: return 0x3009; case 0x300A: return 0x300B; }
    return 0;
}
bool boxCloser(C c) { return c == '"' || c == '\'' || c == 0x201D || c == 0x2019 || c == 0x300D || c == 0x300F || c == ')' || c == 0xFF09 || c == ']' || c == 0x3011 || c == 0x3009 || c == 0x300B; }
bool boxEnd(C c) { return c == '.' || c == '!' || c == '?' || c == 0x3002 || c == 0xFF01 || c == 0xFF1F; }
bool boxWide(C c) { return isHangul(c) || isKanaHan(c); }
// 한 줄 [a,b)를 문장마다 나눌 자리(줄바꿈을 넣을 위치, 그 자리 공백은 지움)를 돌려줌
std::vector<std::pair<size_t, size_t>> boxCuts(const std::u32string& in, size_t a, size_t b) {
    std::vector<std::pair<size_t, size_t>> cuts;   // (지울 구간 시작, 끝) — 시작에 줄바꿈
    std::vector<C> stack;
    size_t start = a;
    for (size_t i = a; i < b; ++i) {
        C c = in[i];
        if (isInvisible(c)) continue;
        if (!stack.empty() && c == stack.back()) { stack.pop_back(); continue; }
        if (boxOpener(c) && !(c == '"' && !stack.empty() && stack.back() == '"')) { stack.push_back(boxCloserOf(c)); continue; }
        if (!boxEnd(c) || !stack.empty()) continue;
        size_t j = i, runs = 1;
        while (j + 1 < b && (boxEnd(in[j + 1]) || isInvisible(in[j + 1]))) { ++j; if (!isInvisible(in[j])) ++runs; }
        while (j + 1 < b && (boxCloser(in[j + 1]) || isInvisible(in[j + 1]))) ++j;
        size_t k = j + 1;
        while (k < b && (in[k] == ' ' || in[k] == '\t' || in[k] == 0x3000)) ++k;
        if (k >= b) break;                 // 줄 끝
        bool spaced = k > j + 1;
        // 문장 끝 바로 앞 낱말
        size_t w = i; while (w > start && !(in[w - 1] == ' ' || in[w - 1] == '\t' || in[w - 1] == 0x3000)) --w;
        std::u32string word; for (size_t q = w; q < i; ++q) if (!isInvisible(in[q])) word += in[q];
        bool cut;
        if (c == '.' && runs == 1) {
            std::u32string low; for (C x : word) low += (x >= 'A' && x <= 'Z') ? C(x + 32) : x;
            bool num = !word.empty(); for (C x : word) if (!isDigit(x)) { num = false; break; }
            bool initial = word.size() == 1 && word[0] >= 'A' && word[0] <= 'Z';
            static const std::u32string ab[] = {U"mr", U"mrs", U"ms", U"dr", U"st", U"jr", U"sr", U"vs", U"etc", U"no", U"vol", U"ch", U"p"};
            bool abbr = false; for (auto& x : ab) if (low == x) abbr = true;
            if (num || initial || abbr) cut = false;
            else if (spaced) cut = true;
            else cut = i > start && boxWide(in[i - 1]) && (boxWide(in[k]) || boxOpener(in[k]));  // 띄어쓰기 없이 붙은 다음 문장 ("…다.그리고")
        } else if (c == 0x3002 || c == 0xFF01 || c == 0xFF1F) cut = true;   // 。！？ 뒤는 띄어쓰기 없이도 문장 끝
        else if (spaced) cut = true;
        else cut = c != '.' && i > start && boxWide(in[i - 1]) && (boxWide(in[k]) || boxOpener(in[k]));   // "…까?그는"
        if (cut) { cuts.push_back({j + 1, k}); start = k; }
        i = j;
    }
    // 예전 정리로 붙어 버린 번역기 정보 줄 ("… 문단 3개 번역 결과 · 파일 크기 …")
    for (const auto& lab : kBoxLabels) {
        for (size_t p = a + 1; p + lab.size() <= b; ++p) {
            if (in.compare(p, lab.size(), lab) != 0) continue;
            size_t s = p; while (s > a && (in[s - 1] == ' ' || in[s - 1] == '\t' || in[s - 1] == 0x3000)) --s;
            if (s == a) continue;
            cuts.push_back({s, p});
        }
    }
    std::sort(cuts.begin(), cuts.end());
    return cuts;
}
// 한 칸 [a,b)를 정리 — 결과와 위치 표(결과 글자마다 원본 위치)
std::u32string tidyBox(const std::u32string& in, size_t a, size_t b, std::vector<int>& map) {
    std::u32string out;
    bool blank = false;
    for (size_t p = a; p < b;) {
        size_t e = in.find('\n', p);
        if (e == std::u32string::npos || e > b) e = b;
        size_t q = e; while (q > p && (in[q - 1] == '\r' || in[q - 1] == ' ' || in[q - 1] == '\t' || in[q - 1] == 0x3000)) --q;  // 줄 끝 공백
        bool vis = false; for (size_t x = p; x < q; ++x) if (!isInvisible(in[x]) && in[x] != ' ' && in[x] != '\t' && in[x] != 0x3000) { vis = true; break; }
        if (!vis) { if (!out.empty()) blank = true; for (size_t x = p; x < q; ++x) if (isInvisible(in[x])) { /* 빈 줄의 제로폭도 남김 */ out += in[x]; map.push_back((int)x); } }
        else {
            if (!out.empty()) {
                if (blank) { out += '\n'; map.push_back((int)p); }
                out += '\n'; map.push_back((int)p);
            }
            blank = false;
            auto cuts = boxCuts(in, p, q);
            size_t ci = 0;
            for (size_t x = p; x < q; ++x) {
                while (ci < cuts.size() && cuts[ci].first < x) ++ci;
                if (ci < cuts.size() && cuts[ci].first == x) {
                    out += '\n'; map.push_back((int)x);
                    size_t skip = cuts[ci].second; ++ci;
                    for (; x < skip; ++x) if (isInvisible(in[x])) { out += in[x]; map.push_back((int)x); }
                    if (x >= q) break;
                }
                out += in[x]; map.push_back((int)x);
            }
        }
        p = e + 1;
    }
    return out;
}
}  // namespace

static std::u32string TidyProcessBase(const std::u32string& inRaw, const TidyOptions& opt, TidyReport* rep, std::vector<int>* outMap, const BoundaryContext* context=nullptr) {
    std::vector<std::pair<size_t, size_t>> boxes = findBoxes(inRaw);
    if (boxes.empty()) return TidyBody(inRaw, opt, rep, outMap,context);
    std::u32string out;
    std::vector<int> map;
    TidyReport sum;
    bool first = true;
    auto gap = [&](size_t at) {   // 칸 앞뒤: 번역기 모양대로 빈 줄 하나 ([문단 사이] 설정과 상관없음)
        if (out.empty()) return;
        for (int q = 0; q < 2; ++q) { out += '\n'; map.push_back((int)at); }
    };
    auto body = [&](size_t a, size_t b) {
        bool vis = false; for (size_t x = a; x < b; ++x) if (!isInvisible(inRaw[x]) && inRaw[x] != ' ' && inRaw[x] != '\t' && inRaw[x] != '\n' && inRaw[x] != '\r' && inRaw[x] != 0x3000) { vis = true; break; }
        if (!vis && opt.splitMode != 2) { for (size_t x = a; x < b; ++x) if (isInvisible(inRaw[x])) { out += inRaw[x]; map.push_back((int)x); } return; }  // 제로폭은 남김
        TidyReport r;
        std::vector<int> m;
        BoundaryContext section{context,nullptr,a};
        std::u32string part = TidyBody(inRaw.substr(a, b - a), opt, &r, outMap ? &m : nullptr,context?&section:nullptr);
        if (opt.splitMode != 2) {
            while (!part.empty() && part.back() == '\n') { part.pop_back(); if (!m.empty()) m.pop_back(); }
        }
        if (part.empty()) return;
        if (opt.splitMode != 2) gap(a);
        out += part;
        if (outMap) for (int v : m) map.push_back(v >= 0 ? v + (int)a : v);
        else map.resize(out.size(), (int)a);
        if (first) { sum = r; first = false; }
        else {
            sum.inLines += r.inLines; sum.textLines += r.textLines; sum.outParas += r.outParas; sum.chapterBreaks += r.chapterBreaks; sum.titleFixes += r.titleFixes;
            sum.spaceFixes += r.spaceFixes; sum.junkLines += r.junkLines; sum.charFixes += r.charFixes; sum.replaceHits += r.replaceHits; sum.sceneBreaks += r.sceneBreaks;
        }
    };
    size_t pos = 0;
    for (const auto& bx : boxes) {
        body(pos, bx.first);
        if (opt.splitMode == 2) {
            // 번역기 머리말은 원래 형태 그대로. CRLF의 CR은 LF와 함께 정규화.
            size_t e = bx.second;
            if (e > bx.first && e < inRaw.size() && inRaw[e - 1] == '\r' && inRaw[e] == '\n') --e;
            for (size_t x = bx.first; x < e; ++x) {
                if (inRaw[x] == '\r' && x + 1 < e && inRaw[x + 1] == '\n') continue;
                out += inRaw[x]; if (outMap) map.push_back((int)x);
            }
            pos = bx.second;
        } else {
            gap(bx.first);
            std::vector<int> m;
            out += tidyBox(inRaw, bx.first, bx.second, m);
            map.insert(map.end(), m.begin(), m.end());
            pos = bx.second;
        }
    }
    body(pos, inRaw.size());
    if (opt.splitMode != 2) {
        out += '\n';
        map.push_back((int)inRaw.size());
    }
    if (rep) *rep = sum;
    if (outMap) outMap->swap(map);
    return out;
}
static std::u32string TidySplit(const std::u32string& in, const TidyOptions& opt, TidyReport* rep, std::vector<int>* outMap, const BoundaryContext* context) {
    std::vector<size_t> cuts;
    if (opt.blankMode == 0 && !(context&&context->established())) cuts = styleCuts(in);
    if (cuts.empty()) return TidyWhole(in, opt, rep, outMap,context);
    std::u32string out;
    TidyReport sum;
    std::vector<int> map;
    std::vector<size_t> bounds{0};
    for (size_t c : cuts) bounds.push_back(c);
    bounds.push_back(in.size());
    for (size_t k = 0; k + 1 < bounds.size(); ++k) {
        size_t a = bounds[k], b = bounds[k + 1];
        TidyReport r;
        std::vector<int> m;
        BoundaryContext section{context,nullptr,a};
        std::u32string part = TidyWhole(in.substr(a, b - a), opt, &r, outMap ? &m : nullptr,context?&section:nullptr);
        while (!part.empty() && part.back() == '\n') { part.pop_back(); if (!m.empty()) m.pop_back(); }
        if (part.empty()) continue;
        if (!out.empty()) {  // 구간 사이: 설정대로 문단 사이 빈 줄 또는 줄바꿈만
            for (int q = 0; q < (opt.paraSep == 1 ? 1 : 2); ++q) { out += '\n'; map.push_back((int)a); }
        }
        out += part;
        if (outMap) for (int v : m) map.push_back(v >= 0 ? v + (int)a : v);
        sum.inLines += r.inLines; sum.textLines += r.textLines; sum.outParas += r.outParas;
        sum.doubleSpaced |= r.doubleSpaced; sum.listLike |= r.listLike; if (r.wrapWidth) { sum.wrapWidth = r.wrapWidth; sum.wrapCut = r.wrapCut; }
        sum.indentMarks |= r.indentMarks; sum.joined |= r.joined; sum.longestLine = std::max(sum.longestLine, r.longestLine);
        sum.spaceFixes += r.spaceFixes; sum.pageNumLines += r.pageNumLines; sum.htmlFixes += r.htmlFixes; sum.letterSpaced |= r.letterSpaced;
        sum.wideGapBreaks += r.wideGapBreaks; sum.junkLines += r.junkLines; sum.charFixes += r.charFixes; sum.replaceHits += r.replaceHits;
        sum.jamoFixes += r.jamoFixes; sum.chapterBreaks += r.chapterBreaks; sum.titleFixes += r.titleFixes; sum.mdFixes += r.mdFixes; sum.sceneBreaks += r.sceneBreaks; sum.unevenGaps |= r.unevenGaps;
    }
    out += '\n';
    map.push_back((int)in.size());
    if (rep) *rep = sum;
    if (outMap) outMap->swap(map);
    return out;
}
static std::u32string TidyWhole(const std::u32string& in, const TidyOptions& opt, TidyReport* rep, std::vector<int>* outMap, const BoundaryContext* context) {
    // 밀린 닫는 따옴표 바로잡기: 곧은 큰따옴표, 그다음 모양으로 방향이 정해진 따옴표(” ’ 」 』) — 같은 규칙
    std::vector<int> perm, perm2;
    std::u32string w1 = fixShiftedQuotes(in, perm);
    const std::u32string& s1 = perm.empty() ? in : w1;
    std::u32string w2 = fixShiftedDirectional(s1, perm2);
    if (perm.empty() && perm2.empty()) return TidyMixed(in, opt, rep, outMap,context);
    const std::u32string& w = perm2.empty() ? s1 : w2;
    std::vector<int> m;
    BoundaryContext first{context,&perm},second{&first,&perm2};
    std::u32string out = TidyMixed(w, opt, rep, outMap ? &m : nullptr,context?&second:nullptr);
    if (outMap) {
        for (int& v : m) {
            if (v < 0) continue;
            if (!perm2.empty()) { if ((size_t)v >= perm2.size()) continue; v = perm2[v]; }
            if (!perm.empty() && (size_t)v < perm.size()) v = perm[v];
        }
        outMap->swap(m);
    }
    return out;
}
static std::u32string TidyMixed(const std::u32string& in, const TidyOptions& opt, TidyReport* rep, std::vector<int>* outMap, const BoundaryContext* context) {
    std::vector<size_t> conv;   // 둥근 따옴표로 바꿔 본 곧은 따옴표 위치
    bool anyCurly = false;
    for (C c : in) if (c == 0x201C || c == 0x201D) { anyCurly = true; break; }
    if (!anyCurly) return TidyCore(in, opt, rep, outMap,context);
    std::u32string w = in;
    int open = 0; size_t op = 0;  // 0 없음, 1 둥근 여는 따옴표, 2 곧은 여는 따옴표
    for (size_t i = 0; i < w.size(); ++i) {
        C c = w[i];
        if (c != '"' && c != 0x201C && c != 0x201D) continue;
        if (open && i - op > kMixQuoteSpan) open = 0;
        if (c == 0x201C) { open = 1; op = i; }
        else if (c == 0x201D) {
            if (open == 2) { w[op] = 0x201C; conv.push_back(op); }
            open = 0;
        } else {  // 곧은 따옴표
            if (open == 1) { w[i] = 0x201D; conv.push_back(i); open = 0; }
            else if (open == 2) open = 0;
            else { open = 2; op = i; }
        }
    }
    if (conv.empty()) return TidyCore(in, opt, rep, outMap,context);
    std::vector<int> m;
    std::u32string out = TidyCore(w, opt, rep, &m,context);
    if (opt.quoteMode == 0) {  // "그대로": 바꿔 본 따옴표를 원래 곧은 따옴표로 되돌림
        std::sort(conv.begin(), conv.end());
        for (size_t k = 0; k < out.size() && k < m.size(); ++k) {
            if (out[k] != 0x201C && out[k] != 0x201D) continue;
            if (m[k] < 0) continue;
            if (std::binary_search(conv.begin(), conv.end(), (size_t)m[k])) out[k] = '"';
        }
    }
    if (outMap) outMap->swap(m);
    return out;
}


// Repair detached wrappers before the ordinary engine classifies punctuation as a scene.
// Intentionally narrow: no multi-line lists, code, mismatched or standalone marks.
static C detachedClose(C c) {
    const S opens=U"[{(［｛（【〔〖〘〚〈《＜«‹「『";
    const S closes=U"]})］｝）】〕〗〙〛〉》＞»›」』";
    auto i=opens.find(c); return i==S::npos?0:closes[i];
}
static bool detachedCloser(C c) {
    return std::u32string_view(U"]})］｝）】〕〗〙〛〉》＞»›」』").find(c)!=S::npos;
}
static S fixDetachedWrappers(const S& in,std::vector<int>& perm) {
    struct R {size_t a,b,x,y;};
    std::vector<R> ls;
    for(size_t a=0;a<in.size();) {
        size_t b=in.find(U'\n',a);if(b==S::npos)b=in.size();
        size_t x=a,y=b;while(x<y&&isWS(in[x]))++x;
        while(y>x&&(isWS(in[y-1])||in[y-1]==U'\r'))--y;
        ls.push_back({a,b,x,y});a=b==in.size()?b:b+1;
    }
    std::vector<char> del; 
    auto erase=[&](size_t a,size_t b){if(del.empty())del.resize(in.size());for(size_t k=a;k<b;++k)del[k]=1;};
    for(size_t i=0;i<ls.size();++i){
        auto l=ls[i];if(l.x==l.y)continue;
        if(i+2<ls.size()&&l.y-l.x<=8){
            S close;for(size_t k=l.x;k<l.y;++k){C c=detachedClose(in[k]);if(!c){close.clear();break;}close.insert(close.begin(),c);}
            auto mid=ls[i+1],end=ls[i+2];
            if(!close.empty()&&in.compare(end.x,end.y-end.x,close)==0&&mid.y>mid.x&&mid.y-mid.x<=70){
                S t=in.substr(mid.x,mid.y-mid.x);bool letters=false,code=false,vol=false;
                for(C c:t){letters|=isLetterDigit(c);code|=c==U':'||c==U'='||c==U';'||c==U','||c==U'"'||detachedClose(c)||detachedCloser(c);}
                for(size_t k=1;k<t.size();++k)if(isDigit(t[k-1])&&std::u32string_view(U"권장화회편卷巻章話").find(t[k])!=S::npos)vol=true;
                bool label=(mid.x-mid.a>=4||vol)&&letters&&!code&&!isTermChar(t.back());
                if(label){erase(l.y,mid.x);erase(mid.y,end.x);i+=2;continue;}
            }
        }
        // Ellipsis or terminal punctuation plus exact closing stack, on the next line.
        size_t q=l.x;while(q<l.y&&std::u32string_view(U".…!?。！？⋯").find(in[q])!=S::npos)++q;
        if(q==l.x||q==l.y||i==0)continue;
        bool closeOnly=true;for(size_t k=q;k<l.y;++k)if(!detachedCloser(in[k]))closeOnly=false;
        if(!closeOnly)continue;
        auto prev=ls[i-1];if(prev.x==prev.y)continue;
        bool prose=false;for(size_t k=prev.x;k<prev.y;++k)prose|=isLetterDigit(in[k]);if(!prose)continue;
        S stack;size_t first=i-1;while(first>0&&i-first<12&&ls[first-1].x!=ls[first-1].y)--first;
        for(size_t j=first;j<i;++j)for(size_t k=ls[j].x;k<ls[j].y;++k){
            C c=in[k],e=detachedClose(c);
            if(e)stack+=e;else if(detachedCloser(c)){if(!stack.empty()&&stack.back()==c)stack.pop_back();else stack.clear();}
        }
        if(stack.size()<l.y-q)continue;
        bool matches=true;for(size_t k=q;k<l.y;++k)if(in[k]!=stack[stack.size()-1-(k-q)])matches=false;
        if(matches)erase(prev.y,l.x);
    }
    if(del.empty())return {};
    S out;out.reserve(in.size());perm.reserve(in.size());
    for(size_t i=0;i<in.size();++i)if(!del[i]){out+=in[i];perm.push_back(int(i));}
    return out;
}
#include "continuation_repair.h"
#include "normal_fragment_repair.h"
#include "mixed_break_repair.h"
#include "boundary_settlement.h"
// A repeated joint spelling can reflect the author's inconsistent spacing,
// not proof that a wrapped edge was inside a word. Protect common productive
// grammatical word boundaries independently of the document's frequency.
static bool protectedKoreanSpace(const S& l,const S& r){
    if(l.empty()||r.empty())return false;
    const C c=l.back();if(!isHangulSyl(c))return false;
    int j=int(c-0xac00)%28;
    bool modifier=j==4||j==8||c==U'는'||c==U'던';
    if(modifier){
        for(const C* prefix:{U"수",U"것",U"듯",U"때",U"후",U"전",U"바",U"뿐",U"만큼",U"때문",U"사람",U"정도"})
            if(repairStarts(r,prefix))return true;
    }
    if(std::u32string_view(U"고아어여해서게").find(c)!=S::npos&&
       (repairStarts(r,U"있")||repairStarts(r,U"없")))return true;
    if(c==U'지'&&repairStarts(r,U"않"))return true;
    if(repairOneOf(l,{U"안",U"못",U"잘",U"더",U"덜",U"또",U"한",U"두",U"세",U"네",U"첫",U"큰",U"긴",U"새",U"온",U"전",U"현"})&&
       (repairStandaloneShape(r)||(repairOneOf(l,{U"안",U"못",U"잘"})&&
       (repairStarts(r,U"했")||repairStarts(r,U"하")||repairStarts(r,U"되")||repairStarts(r,U"됐")))))return true;
    return false;
}
static std::vector<mixed_break::Edit> mixedBreaks(const std::u32string& s,bool repeatedAsciiPad=false){
    return mixed_break::find(s,[](const S& a,const S& b){return repairStrictCross(a,b)||repairLexicalCross(a,b);},
                             [](const S& w){return repairStandaloneShape(w);},
       [repeatedAsciiPad](const S& p,const S& q,std::u32string_view next,const S& src,size_t pos,bool cut,bool bound){
        // Already accepted joins only. Do not change paragraph decisions, ordinary spaces,
        // lexical tables, or independent words. Context is bounded to the preceding 240 characters.
        if(p.empty()||q.empty()||(repeatedAsciiPad&&protectedKoreanSpace(p,q)))return false;
        bool tense=(p.back()-0xac00)%28==20&&q==U"다"&&next.size()>1&&mixed_break::term(next[1]);
        if(tense)return true;
        bool strict=repairStrictCross(p,q);
        if(bound&&(strict||repairLexicalCross(p,q))&&!repairStandaloneShape(q))return true;
        if(!cut||!strict||(repairStandaloneShape(p)&&repairStandaloneShape(q)))return false;
        S w=p+q;
        if(w.size()>18)return false;
        size_t start=pos>240?pos-240:0;
        std::u32string_view local(src.data()+start,pos-start);
        for(size_t k=p.size()+1;k<=w.size()&&k<=8;++k){
            S root=w.substr(0,k), tail=w.substr(k);
            if(k<2||!(repairLex(root)&1)||(!tail.empty()&&!repairNominalTail(tail)))continue;
            size_t f=local.find(root);
            while(f!=S::npos&&f+k<=local.size()){
                if((f>0&&!isHangul(local[f-1]))||(f==0&&start==0)){
                    size_t end=f+k;while(end<local.size()&&isHangul(local[end]))++end;
                    S suffix(local.substr(f+k,end-f-k));
                    if(suffix.empty()||repairNominalTail(suffix))return true;
                }
                f=local.find(root,f+1);
            }
        }
        return false;
       },repeatedAsciiPad);
}
// Productive morphology at an independently measured physical margin.
// Do not add novel-specific words to the lexicon. The dependent ending
// must be valid for the preceding syllable, or an actual dictionary root
// must cross the cut. Both free words and explicit grammatical spaces
// remain protected by the caller's competing-spelling check.
static bool physicalCopulaTail(const S& tail){
    return repairOneOf(tail,{U"이다",U"이었다",U"였다",U"이었고",U"였고",U"이었던",U"였던",U"이었으며",U"였으며"})||
        (repairStarts(tail,U"이")&&repairVerbTail(tail.substr(1)));
}
static bool physicalFreeNominal(const S& w){
    if(repairStandaloneShape(w))return true;
    for(size_t k=1;k<w.size();++k)
        if(repairIndependent(w.substr(0,k))&&physicalCopulaTail(w.substr(k)))return true;
    return false;
}
static bool protectedModifierNominal(const S& l,const S& r){
    const int j=int(l.back()-0xac00)%28;
    return (j==4||j==8||l.back()==U'는'||l.back()==U'던')&&
        (physicalFreeNominal(r)||repairOneOf(r,{U"지",U"게",U"걸",U"거",U"건",U"채"}));
}
// The existing stem/inflection parser is shared with short-clause analysis.
static bool stemEnding(const S&,const S&);
static bool clauseVerbStem(const S&);
static bool clausePredicateTail(const S&);
static bool clausePredicateWord(const S&);
enum class PhysicalWordBoundary { Unknown, Join, Space };
struct PhysicalWordEvidence {
    int intact=0,left=0,right=0,spaced=0;
    bool exactMargin=false,nearMargin=false,trailing=false;
};
// Closed-class nominal morphology. A lexical noun (or independent intact
// witness) supplies the root; productive particles are parsed as a chain.
// Do not classify arbitrary substrings as nouns merely because they end in a particle.
static bool physicalParticleChain(const S& root,const S& tail){
    if(root.empty()||tail.empty()||tail.size()>6)return false;
    const int jong=(root.back()-0xac00)%28;
    for(size_t n=1;n<=tail.size();++n){
        const S p=tail.substr(0,n),rest=tail.substr(n);
        if(!repairParticle(p)&&!repairOneOf(p,{U"들",U"에게서",U"한테",U"한테서",U"께"}))continue;
        if(repairOneOf(p,{U"은",U"이",U"을",U"과",U"으로",U"이나"})&&
           (jong==0||(p==U"으로"&&jong==8)))continue;
        if(repairOneOf(p,{U"는",U"가",U"를",U"와",U"나"})&&jong!=0)continue;
        if(p==U"로"&&jong!=0&&jong!=8)continue;
        if(rest.empty())return true;
        if(p==U"들"&&repairParticle(rest)&&physicalParticleChain(p,rest))return true;
        // A case particle may be followed by one or two auxiliary particles.
        if(repairOneOf(rest,{U"만",U"도",U"은",U"는",U"의",U"조차",U"마저",U"까지",U"부터",U"만은",U"만도",U"까지는",U"까지도"})&&
           physicalParticleChain(p,rest))return true;
    }
    return false;
}
static bool physicalNominalCross(const S& l,const S& r,const PhysicalWordEvidence& e){
    const S w=l+r;
    for(size_t n=1;n<w.size();++n){
        const S root=w.substr(0,n),tail=w.substr(n);
        const bool noun=(repairLex(root)&1)||(n==1&&repairStandaloneShape(root))||
            (n==l.size()&&e.intact>0&&e.exactMargin);
        if(noun&&physicalParticleChain(root,tail)&&
           (n<=l.size()||e.intact>0))return true;
    }
    return false;
}
// Compare the two competing interpretations of an original boundary.
// Word evidence is independent of the paragraph output style and is never
// learned from text already altered by either engine.
static PhysicalWordBoundary physicalWordBoundary(const S& l,const S& r,const PhysicalWordEvidence& e){
    if(l.empty()||r.empty())return PhysicalWordBoundary::Unknown;
    if(e.trailing||e.spaced||protectedKoreanSpace(l,r))return PhysicalWordBoundary::Space;
    const S w=l+r;
    // A final consonant alone cannot distinguish a noun from an adnominal.
    // Override the protective ambiguity only for an independently observed
    // nominal compound with a confirmed lexical noun on the left.
    const bool nounCompound=e.exactMargin&&e.intact>=2&&(repairWordShape(w)&1)&&
        repairIndependent(l)&&(l.size()==1||(repairWordShape(l)&1));
    if(repairOneOf(l,{U"한",U"두",U"세",U"네",U"몇",U"여러",U"첫",U"스무"})&&
       repairOneOf(r,{U"명",U"명이",U"명을",U"명은",U"명의",U"개",U"개가",U"개를",U"개의",U"번",U"번째",U"차례",U"장",U"마리",U"살",U"권",U"대"}))return PhysicalWordBoundary::Space;
    if(protectedModifierNominal(l,r)&&!nounCompound&&
       !(e.exactMargin&&e.intact>0&&physicalNominalCross(l,r,e)))return PhysicalWordBoundary::Space;
    const bool leftFree=physicalFreeNominal(l),rightFree=physicalFreeNominal(r);
    if(e.intact>=3&&e.intact>=3*std::min(e.left,e.right)+3)
        return PhysicalWordBoundary::Join;
    // Exact intact spelling + morphological root is independent of how
    // frequent the two fragments are as words on their own.
    if(e.intact>=2&&(repairWordShape(w)||repairIndependent(w)||clausePredicateWord(w))&&
       (e.exactMargin||!leftFree||!rightFree))
        return PhysicalWordBoundary::Join;
    // Learn unknown names and inflections from intact tokens, not from
    // a title-specific lexicon. A competing observed spacing is a veto;
    // a rare/non-independent fragment must corroborate the joint witness.
    if(e.exactMargin&&e.intact>=1&&
       ((!leftFree&&!rightFree&&std::min(e.left,e.right)==0&&std::max(e.left,e.right)<=1)||
        (e.intact>=2&&!leftFree&&!rightFree)||
        (e.intact>=3&&((!leftFree&&e.left<=1)||(!rightFree&&e.right<=1)))))
        return PhysicalWordBoundary::Join;
    if(e.nearMargin&&e.intact>=4&&!leftFree&&!rightFree)return PhysicalWordBoundary::Join;
    if(repairStrictCross(l,r)&&(e.intact>=1||(!repairIndependent(l)&&!repairIndependent(r)))&&
       (!e.left||!e.right))return PhysicalWordBoundary::Join;
    if(!e.nearMargin)return PhysicalWordBoundary::Unknown;
    if((!rightFree||(e.exactMargin&&r.size()>1&&e.right==0))&&physicalNominalCross(l,r,e))return PhysicalWordBoundary::Join;
    // Productive morphology: evaluate the complete surface word, including
    // inflection after a stem, rather than maintain a second list of words.
    const bool predicate=clausePredicateWord(w);
    const bool suffix=clausePredicateTail(r);
    if(!rightFree&&predicate&&(suffix||!leftFree||stemEnding(l,r)))
        return PhysicalWordBoundary::Join;
    if(!rightFree&&stemEnding(l,r))return PhysicalWordBoundary::Join;
    // Finite predicates can take a continuation ending; the preceding
    // apparent sentence end is not itself a hard boundary.
    const bool finite=l.back()==U'다'&&(clausePredicateWord(l)||clauseVerbStem(l.substr(0,l.size()-1))||
        (l.size()>2&&l[l.size()-2]==U'는'&&clauseVerbStem(l.substr(0,l.size()-2)))||
        (l.size()>=2&&(l[l.size()-2]==U'겠'||l[l.size()-2]==U'였'||l[l.size()-2]==U'었'||l[l.size()-2]==U'았'||(l[l.size()-2]-0xac00)%28==20)));
    if(!rightFree&&finite&&
       (repairVerbTail(U"다"+r)||r==U"고나"||r==U"고"||r==U"면"||r==U"던"||r==U"니"||
        (repairStarts(r,U"는")&&(repairStandaloneShape(r.substr(1))||
          repairOneOf(r.substr(1),{U"걸",U"게",U"거",U"건"})))))
        return PhysicalWordBoundary::Join;
    if(repairNominalTail(r)&&repairBoundEnding(l,r,false,true)){
        if(r==U"이"||r==U"가"){
            if((repairWordShape(l)&1)||l.back()==U'기'||
               (int(l.back()-0xac00)%28==16&&(repairWordShape(l)&2)))
                return PhysicalWordBoundary::Join;
        }else if(!rightFree||repairWordShape(l)!=0||
                 (r.size()==1&&std::u32string_view(U"을를은는의").find(r.front())!=S::npos))
            return PhysicalWordBoundary::Join;
    }
    if(repairBoundEnding(l,r,false,true)&&!rightFree)return PhysicalWordBoundary::Join;
    for(size_t k=l.size()+1;k<=w.size()&&k<=10;++k){
        S root=w.substr(0,k),tail=w.substr(k);
        if(!(repairLex(root)&1))continue;
        if((physicalCopulaTail(tail)||repairNominalTail(tail))&&(!repairStandaloneShape(l)||!repairStandaloneShape(r)))
            return PhysicalWordBoundary::Join;
    }
    return repairStrictCross(l,r)&&(!repairStandaloneShape(l)||!repairStandaloneShape(r))
        ?PhysicalWordBoundary::Join:PhysicalWordBoundary::Unknown;
}
// Exact codepoint-column wrapping is distinct from a display-width or
// word-wrapped document. When the original rows preserve spaces at the
// cut, the separator itself is recoverable without a language dictionary.
// Require many exact-width open rows, varied shorter completed rows, and
// retained word spaces; do not infer this policy from an isolated line.
struct CharacterWrapPlan {std::vector<mixed_break::Edit> edges;bool whole=false;};
static CharacterWrapPlan exactCharacterWrap(const S& s){
    struct Row{size_t a,x,y,b;int lead,western,eastern,gap;bool closed,unit;};
    std::vector<Row> rows;
    auto chapterProfile=chapseries::detect(s);
    for(size_t a=0;a<s.size();){
        size_t n=s.find(U'\n',a);if(n==S::npos)n=s.size();
        size_t b=n,x=a,y=b;if(y>a&&s[y-1]==U'\r')--y;b=y;
        while(x<y&&s[x]==U' ')++x;
        while(y>x&&s[y-1]==U' ')--y;
        if(x<y){
            S t=s.substr(x,y-x);
            bool unit=std::any_of(t.begin(),t.end(),[](C c){
                return (isWS(c)&&c!=U' ')||isInvisible(c);
            })||mixed_break::unitRow(t,chapterProfile)||isTableRow(t)||isFieldLine(t)||isDashFramed(t)||
                continuation_repair::quoteStart(t);
            int western=0,eastern=0;
            for(C c:t){western+=isAsciiAlpha(c)||isHangulSyl(c);eastern+=isKanaHan(c);}
            if(!rows.empty())rows.back().gap=int(std::count(s.begin()+rows.back().y,s.begin()+x,U'\n'));
            rows.push_back({a,x,y,b,int(x-a),western,eastern,0,endKind(t)==2,unit});
        }
        a=n==s.size()?n:n+1;
    }
    // The *same* measured criterion applies to a complete document or an
    // overlapping physical region. No weaker local rule, per-book dictionary
    // or arbitrary paragraph reclassification is introduced.
    auto profile=[&](size_t first,size_t last){
        std::vector<mixed_break::Edit> out;
        size_t count=last-first;if(count<24)return out;
        int widths[201]={},open=0,completed=0;
        size_t western=0,eastern=0;
        for(size_t i=first;i<last;++i){
            const auto& r=rows[i];if(r.unit)continue;
            western+=r.western;eastern+=r.eastern;
            if(r.closed)++completed;
            else {++open;if(r.b-r.a<=200)++widths[r.b-r.a];}
        }
        if(open<12||completed<8)return out;
        int width=int(std::max_element(widths+10,widths+201)-widths);
        if(widths[width]<12||widths[width]*100<open*85||
           widths[width]*100<int(count)*35)return out;
        int pad=1,over=0,shortDone=0,closedGaps=0,unitRows=0;
        bool ends[201]={};int endKinds=0;
        for(size_t i=first;i<last;++i){
            const auto& r=rows[i];unitRows+=r.unit;if(r.unit)continue;
            pad=std::min(pad,r.lead);over+=r.b-r.a>size_t(width);
            if(r.closed&&r.b-r.a<size_t(width)){
                ++shortDone;if(!ends[r.b-r.a]){ends[r.b-r.a]=true;++endKinds;}
                if(i+1<last&&r.gap>=2)++closedGaps;
            }
        }
        if(unitRows*100>int(count)*5||over*100>int(count)*2||
           shortDone<8||shortDone*100<completed*65||endKinds<4||closedGaps<6)return out;
        int actualSpaces=0;
        for(size_t i=first;i+1<last;++i){
            const auto& a=rows[i];const auto& b=rows[i+1];
            if(a.unit||b.unit||a.closed||a.b-a.a!=size_t(width)||b.lead<pad||a.gap>2)continue;
            if(!std::all_of(s.begin()+a.y,s.begin()+b.x,[](C c){return c==U' '||c==U'\n'||c==U'\r';}))continue;
            bool space=a.y<a.b||b.lead>pad;actualSpaces+=space;
            out.push_back({a.y,b.x,space?U" ":U"",true});
        }
        if(out.size()<12||(western>eastern&&actualSpaces<3))out.clear();
        return out;
    };
    auto whole=profile(0,rows.size());
    if(!whole.empty())return {std::move(whole),true};
    // A mixed-layout file may contain an intact run of exactly sliced rows.
    // Reuse row measurements, not another invocation of the cleanup engine.
    // Overlapping regions must agree on a separator; conflicting evidence
    // is discarded rather than allowing the last window to win.
    struct Local{mixed_break::Edit edge;bool conflict=false;};
    std::map<size_t,Local> local;
    size_t covered=0;
    for(size_t start=0;start+24<=rows.size();start+=16){
        size_t last=std::min(start+48,rows.size());
        if(last<=covered)continue;
        auto edits=profile(start,last);
        if(!edits.empty()){
            // Extend only over adjacent rows compatible with the already
            // proved codepoint margin. This recovers the ends of a wrapped
            // region even when the adjoining material has another layout.
            auto pos=std::lower_bound(rows.begin()+start,rows.begin()+last,edits.front().a,
                [](const auto& r,size_t q){return r.y<q;});
            size_t width=pos->b-pos->a;
            int pad=1;for(size_t i=start;i<last;++i)if(!rows[i].unit)pad=std::min(pad,rows[i].lead);
            auto compatible=[&](size_t i){
                const auto& r=rows[i];
                return !r.unit&&r.lead>=pad&&r.lead<=pad+1&&
                    (r.closed?r.b-r.a<=width:r.b-r.a==width);
            };
            size_t left=start,right=last;
            while(left>0&&rows[left-1].gap<=2&&compatible(left-1))--left;
            while(right<rows.size()&&rows[right-1].gap<=2&&compatible(right))++right;
            if(left!=start||right!=last){
                auto expanded=profile(left,right);
                if(!expanded.empty()){edits=std::move(expanded);covered=std::max(covered,right);}
            }
            for(auto e:edits){
                auto it=local.find(e.a);
                if(it==local.end())local.emplace(e.a,Local{std::move(e),false});
                else if(it->second.edge.b!=e.b||it->second.edge.sep!=e.sep)it->second.conflict=true;
            }
        }
        if(last==rows.size())break;
    }
    // CJK prose without interword spaces also has a strong *short*
    // physical signature: three identical full rows with at least two
    // sentence boundaries strictly inside those rows, then a shorter
    // completed tail. This is not a word dictionary and remains valid
    // when the tail happens to contain a different-language paragraph.
    for(size_t i=0;i+3<rows.size();++i){
        const size_t width=rows[i].b-rows[i].a;
        if(width<14||width>100)continue;
        int inside=0;bool valid=true;
        for(size_t j=i;j<i+3;++j){
            const auto& r=rows[j];
            if(r.unit||r.closed||r.lead||r.y!=r.b||r.b-r.a!=width||r.gap!=1||
               r.western||r.eastern<int(width)-5){valid=false;break;}
            for(size_t p=r.x;p<r.y;++p){
                C c=s[p];
                if(isKanaHan(c)||std::u32string_view(U"，、。！？；：！？・（）」『）〈〉《》々—…").find(c)!=S::npos){
                    if(isTermChar(c)&&p+1<r.y)++inside;
                }else {valid=false;break;}
            }
        }
        if(!valid||inside<2)continue;
        const auto& tail=rows[i+3];if(tail.lead||!isKanaHan(s[tail.x]))continue;
        size_t end=tail.x;
        while(end<tail.y&&end-tail.x<width){
            C c=s[end++];
            if(isTermChar(c))break;
            if(!isKanaHan(c)&&std::u32string_view(U"，、；：（）々…").find(c)==S::npos){end=tail.x;break;}
        }
        if(end==tail.x||end-tail.x>=width||!isTermChar(s[end-1]))continue;
        for(size_t j=i;j<i+3;++j){
            mixed_break::Edit e{rows[j].y,rows[j+1].x,U"",true};
            auto it=local.find(e.a);
            if(it==local.end())local.emplace(e.a,Local{std::move(e),false});
            else if(it->second.edge.b!=e.b||!it->second.edge.sep.empty())it->second.conflict=true;
        }
        i+=2;
    }
    for(auto& q:local)if(!q.second.conflict)whole.push_back(std::move(q.second.edge));
    return {std::move(whole),false};
}
// Detect the physical wrapping pattern independently of the requested output paragraph
// style. A uniformly padded continuation is not evidence of a word space.
// Require repeated prose-width evidence before crossing a real blank line.
static std::vector<mixed_break::Edit> paddedProseBreaks(const S& s,bool preserve) {
    struct Row {size_t a,x,y;int pad,w,ko,words;bool open,unit;};
    std::vector<Row> rows;
    chapseries::Series series;
    int pads[4]={}, hist[201]={}, totalOpen=0, ended=0, blanks=0;
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==S::npos)b=s.size();
        size_t x=a,y=b;int pad=0;
        while(x<y&&(isWS(s[x])||isInvisible(s[x]))){pad+=isWS(s[x]);++x;}
        while(y>x&&(isWS(s[y-1])||isInvisible(s[y-1])||s[y-1]==U'\r'))--y;
        if(x<y){
            S t=visText(std::u32string_view(s).substr(x,y-x)); int ko=0,words=0,w=widthOf(t);
            for(C c:t){ko+=isHangulSyl(c);words+=isWS(c);}
            S classify=t;
            if(t.front()==U'`'&&ko>=12&&words>=3&&t.find(U'\'')!=S::npos&&
               t.find_first_of(U"|=<>\\#") == S::npos)classify.front()=U'‘';
            bool unit=mixed_break::unitRow(classify,series)||isTableRow(t)||isListItemStart(t)||isDashFramed(t)||isFieldLine(t);
            bool open=!unit&&endKind(t)==0&&!sentenceTail(t);
            if(!rows.empty()&&std::count(s.begin()+rows.back().y,s.begin()+x,U'\n')==2)++blanks;
            rows.push_back({a,x,y,pad,w,ko,words,open,unit});
            if(!unit&&ko>=6&&pad<4)++pads[pad];
            if(!unit&&pad<4){
                if(open&&ko>=12&&words>=3){++totalOpen;if(w<=200)++hist[w];}
                else if(ko>=4&&endKind(t)==2)++ended;
            }
        }
        a=b+1;
    }
    int dominant=int(std::max_element(pads,pads+4)-pads);
    int totalPads=pads[0]+pads[1]+pads[2]+pads[3];
    if((dominant==0&&!preserve)||rows.size()<16||totalOpen<8||ended<6||pads[dominant]*100<totalPads*80||
       blanks*5<int(rows.size()))return {};
    int width=0,peak=0;
    for(int w=30;w<=200;++w){int n=hist[w]+hist[w-1]+hist[w-2]+hist[w-3]+hist[w-4];
        if(n>peak){peak=n;width=w;}}
    if(peak<8||peak*100<totalOpen*60)return {};
    series=chapseries::detect(s);
    auto view=[&](size_t i){return visText(std::u32string_view(s).substr(rows[i].x,rows[i].y-rows[i].x));};
    std::vector<char> candidates(rows.size()), anchors(rows.size()), punctuation(rows.size()), measured(rows.size());
    // A concentrated physical margin and repeated padding are independent of
    // lexical ambiguity. Only use this stronger evidence in substantial runs.
    const bool stableMargin=rows.size()>=100&&peak*100>=int(rows.size())*30&&
        pads[dominant]*100>=totalPads*90;
    for(size_t i=0;i+1<rows.size();++i){
        const auto& a=rows[i];const auto& b=rows[i+1];
        if(a.unit||b.unit||a.pad<dominant||a.pad>dominant+1||b.pad<dominant||b.pad>dominant+1||
           a.ko<12||a.words<3||a.w>width+5||
           std::count(s.begin()+a.y,s.begin()+b.x,U'\n')>2)continue;
        S x=view(i),y=view(i+1);
        if(series.match(x)||series.match(y))continue;
        // An isolated sentence mark or comma that wrapped onto the next
        // physical row is not a paragraph break, even after a weak ending.
        bool mark=std::u32string_view(U".,!?。！？").find(y.front())!=S::npos&&
                  (y.size()==1||isWS(y[1])||isCloseQuote(y[1]));
        if(mark&&endKind(x)!=2&&isHangulSyl(lastVis(x))&&a.w>=width-10&&b.pad==dominant){
            candidates[i]=anchors[i]=punctuation[i]=1;continue;
        }
        // A morphological ending is not proof of a sentence boundary when
        // it is itself the first half of a wrapped word (e.g. an inflection).
        // Collect these candidates separately; they need actual intact
        // spelling evidence below, never width alone.
        if(stableMargin&&a.w>=width-4&&a.w<=width+1&&a.pad==dominant&&b.pad==dominant&&
           endKind(x)!=2&&isHangulSyl(lastVis(x))&&isHangulSyl(firstVis(y))&&
           !continuation_repair::quoteStart(y))measured[i]=1;
        if(!a.open||b.ko<1||continuation_repair::shift(y)||continuation_repair::quoteStart(y)||
           !(isHangulSyl(lastVis(x))||lastVis(x)==U',')||
           !(isHangulSyl(firstVis(y))||isDigit(firstVis(y))))continue;
        // At the usual margin, a nonterminal prose row is strong evidence. Shorter
        // rows need a grammatical dependency or a sentence already inside the row.
        bool full=a.w>=width-5;
        bool syntax=a.w*5>=width*4&&(continuation_repair::grammatical(x,y)||
                   mixed_break::innerEnd(x)||repairStrictCross(repairLast(x),repairFirst(y)));
        if(full||(syntax&&b.pad==dominant)){candidates[i]=1;anchors[i]=full;}
    }
    struct Pair {S l,r;}; std::vector<Pair> edges(rows.size());
    std::unordered_map<S,int> joined,spaced,intact;
    for(size_t i=0;i+1<rows.size();++i)if(candidates[i]||measured[i]){
        int nearby=0;for(size_t j=i>12?i-12:0;j<std::min(rows.size(),i+13);++j)nearby+=anchors[j];
        if(nearby<2){candidates[i]=measured[i]=0;continue;}
        auto l=repairLast(view(i)),r=repairFirst(view(i+1));
        if(!l.empty()&&!r.empty()&&l.size()+r.size()<=20&&joined.size()<16384){
            joined.emplace(l+r,0);spaced.emplace(l+U" "+r,0);
            if(stableMargin){intact.emplace(l,0);intact.emplace(r,0);intact.emplace(l+r,0);}
            edges[i]={std::move(l),std::move(r)};
        }
    }
    // Learn only the competing spellings for candidate boundaries, not a full
    // dictionary. Actual unbroken spellings override speculative morphology.
    for(size_t i=0;i<rows.size();++i){
        S t=view(i),prev;bool gap=false;
        for(size_t p=0;p<t.size();){
            if(!isHangulSyl(t[p])){if(isWS(t[p]))gap=true;else{prev.clear();gap=false;}++p;continue;}
            size_t e=p+1;while(e<t.size()&&isHangulSyl(t[e]))++e;
            S w=t.substr(p,e-p);
            auto j=joined.find(w);if(j!=joined.end()&&j->second<3)++j->second;
            // Physical row-edge fragments must not vote for themselves.
            // Only wholly observed tokens inside a row count here.
            if(p>0&&e<t.size()){
                auto q=intact.find(w);if(q!=intact.end()&&q->second<10000)++q->second;
            }
            if(gap&&!prev.empty()){auto k=spaced.find(prev+U" "+w);if(k!=spaced.end()&&k->second<3)++k->second;}
            prev=std::move(w);gap=false;p=e;
        }
    }
    std::vector<mixed_break::Edit> out;
    for(size_t i=0;i+1<rows.size();++i)if(candidates[i]||measured[i]){
        const auto&a=rows[i];const auto&b=rows[i+1];const auto& l=edges[i].l;const auto& r=edges[i].r;
        bool trailing=false;for(size_t p=a.y;p<b.a&&s[p]!=U'\n';++p)trailing|=isWS(s[p]);
        const bool cleanGap=std::all_of(s.begin()+a.y,s.begin()+b.x,[](C c){
            return c==U' '||c==U'\t'||c==U'\r'||c==U'\n';});
        const S x=view(i),y=view(i+1);
        const bool structured=continuation_repair::structural(x,series)||
            continuation_repair::structural(y,series)||continuation_repair::shift(y);
        const PhysicalWordEvidence evidence{intact[l+r],intact[l],intact[r],spaced[l+U" "+r],
            a.w>=width-1,a.w>=width-4,trailing};
        const auto word=measured[i]&&cleanGap&&!structured
            ?physicalWordBoundary(l,r,evidence):PhysicalWordBoundary::Unknown;
        if(word==PhysicalWordBoundary::Join){out.push_back({a.y,b.x,U"",true,false});continue;}
        // A weak sentence-ending shape is not a hard boundary. Grammar
        // independently proves a continuation; the word classifier still
        // decides that the space must be retained.
        if(measured[i]&&!candidates[i]&&cleanGap&&!structured&&!l.empty()&&!r.empty()&&
           !repairStrictCross(l,r)&&continuation_repair::grammatical(x,y)&&
           (word==PhysicalWordBoundary::Space||physicalFreeNominal(r))){
            out.push_back({a.y,b.x,U" ",true,true});continue;
        }
        if(!candidates[i])continue;
        bool attach=punctuation[i];
        if(!l.empty()&&!r.empty()&&!protectedKoreanSpace(l,r)){
            int j=joined[l+r],k=spaced[l+U" "+r];
            bool separate=repairStandaloneShape(l)&&repairStandaloneShape(r);
            bool tense=(l.back()-0xac00)%28==20&&r==U"다";
            if(!k)attach=tense||(!separate&&(j>=1||repairStrictCross(l,r)||repairConnective(l+r)))||
                        (j>=2&&(!repairStandaloneShape(r)||repairWordShape(l+r)))||j>=3;
        }
        if(!punctuation[i]){
            if(b.pad>dominant)attach=false;
            // A real trailing space is stronger than an inferred word break.
            for(size_t p=a.y;p<b.a&&s[p]!=U'\n';++p)if(isWS(s[p]))attach=false;
        }
        S sep; if(!attach)sep=U" ";
        for(size_t p=a.y;p<b.x;++p)if(!isWS(s[p])&&s[p]!=U'\r'&&s[p]!=U'\n')sep+=s[p];
        // Use the same measured margin for syntactic continuations and
        // detached punctuation. Require independent grammatical/spacing
        // confirmation; never use the output format as a classifier.
        bool exact=stableMargin&&anchors[i]&&a.w>=width-5&&a.w<=width+1&&
            b.pad==dominant&&std::all_of(s.begin()+a.y,s.begin()+b.x,[](C c){
                return c==U' '||c==U'\t'||c==U'\r'||c==U'\n';});
        if(exact&&!punctuation[i]){
            const S x=view(i),y=view(i+1);
            // A physical continuation and its word separator are distinct.
            // In a sustained measured wrap run, an unfinished full row
            // followed by a prose tail is a physical continuation even if
            // the particular adjacent words do not occur elsewhere.
            const bool structural=continuation_repair::structural(x,series)||
                continuation_repair::structural(y,series)||continuation_repair::shift(y);
            const bool tail=endKind(y)==2||b.w>=width-4;
            const bool wordFit=a.w>=width-5&&a.w+1+widthOf(r)>width&&
                (physicalFreeNominal(l)||clausePredicateWord(l)||continuation_repair::grammatical(x,y)||
                 (a.open&&evidence.left>0&&evidence.right>0))&&
                (physicalFreeNominal(r)||clausePredicateWord(r)||b.w>=width-4||endKind(y)==2);
            const bool physical=a.open&&(a.w>=width-3||wordFit)&&tail&&!structural;
            const bool syntax=!structural&&continuation_repair::grammatical(x,y)&&
                (trailing||spaced[l+U" "+r]>0||
                 (repairStandaloneShape(l)&&repairStandaloneShape(r)));
            exact=!attach&&!l.empty()&&!r.empty()&&
                !repairStrictCross(l,r)&&(physical||syntax);
        }
        out.push_back({a.y,b.x,std::move(sep),exact,exact&&!attach});
    }
    return out;
}

// Short Japanese grammatical continuations and three-row CJK word fragments.
// Never merge a complete sentence, an isolated list, or a table field.
static std::vector<mixed_break::Edit> shortEastChains(const S& s){
    struct Row{size_t a,b;};std::vector<Row> row;
    for(size_t a=0;a<s.size();){
        size_t n=s.find(U'\n',a);if(n==S::npos)n=s.size();
        size_t x=a,y=n;while(x<y&&(isWS(s[x])||isInvisible(s[x])))++x;
        while(y>x&&(isWS(s[y-1])||isInvisible(s[y-1])||s[y-1]==U'\r'))--y;
        if(x<y)row.push_back({x,y});a=n+1;
    }
    auto east=[](C c){return isKanaHan(c);};
    auto han=[](C c){return (c>=0x3400&&c<=0x9fff)||(c>=0xf900&&c<=0xfaff);};
    auto view=[&](size_t i){return visText(std::u32string_view(s).substr(row[i].a,row[i].b-row[i].a));};
    auto plain=[&](const S& t){return !t.empty()&&east(t.front())&&
        std::all_of(t.begin(),t.end(),[&](C c){return east(c)||isTermChar(c)||isWS(c)||c==U'、'||c==U'，';});};
    auto particle=[&](const S& t){return t.size()>=2&&std::u32string_view(U"はがをのにへでとも").find(t.front())!=S::npos&&east(t[1]);};
    std::vector<mixed_break::Edit> out;
    for(size_t i=0;i+1<row.size();++i){
        S a=view(i),b=view(i+1);
        if(!plain(a)||endKind(a)==2||a.size()>100||b.empty()||!east(b.front())||
           isHeading(a,widthOf(a))||isHeading(b,widthOf(b))||isFieldLine(b))continue;
        auto gap=[&](size_t j){return std::count(s.begin()+row[j].b,s.begin()+row[j+1].a,U'\n');};
        if(gap(i)>3)continue;
        bool jp=a.size()==1&&han(a.front())&&particle(b);
        size_t e=i+1,shorts=0;
        // A name followed by a particle is conclusive by itself. A chain of
        // short fragments also needs a following complete sentence.
        for(size_t j=i+1;j<row.size()&&j<=i+8;++j){
            S t=view(j);if(t.empty()||!east(t.front())||isHeading(t,widthOf(t))||isFieldLine(t))break;
            if(j>i+1&&gap(j-1)>(jp?4:2))break;
            if(endKind(t)==2){e=j;break;}
            if(!plain(t))break;
            if(t.size()<=3)++shorts;
            if(j==i+8||j+1>=row.size())break;
            e=j;
        }
        bool closed=endKind(view(e))==2;
        bool cjk=a.size()>=4&&shorts>=1&&e>=i+2&&closed&&view(e).size()<=3;
        if(!jp&&!cjk)continue;
        if(!closed&&shorts<2)e=i+1; // otherwise only the proved name + particle boundary
        for(size_t j=i;j<e;++j)out.push_back({row[j].b,row[j+1].a,U"",true});
        i=e-1;
    }
    return out;
}

// Exact repeated context is an independent source of evidence for short,
// irregular continuations. It also distinguishes a word boundary from a
// broken word without inventing a spelling. Use only *unbroken* source rows,
// with at least two agreeing witnesses and no contrary observed spelling.
static std::vector<mixed_break::Edit> documentWitnessBreaks(const S& s){
    constexpr size_t half=6;
    constexpr uint64_t base=1000003;
    struct Row{size_t a,b;};
    struct Evidence{S pattern;size_t pivot;int joined=0,spaced=0,fullJoined=0,fullSpaced=0,lastJoined=-1,lastSpaced=-1,lastFullJoined=-1,lastFullSpaced=-1;};
    struct Candidate{size_t a,b,index;int min;bool protect,padded;};
    std::vector<Row> rows;
    chapseries::Series none;
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==S::npos)b=s.size();
        size_t x=a,y=b;
        while(x<y&&(isWS(s[x])||isInvisible(s[x])))++x;
        while(y>x&&(isWS(s[y-1])||isInvisible(s[y-1])||s[y-1]==U'\r'))--y;
        if(x<y)rows.push_back({x,y});
        a=b+1;
    }
    if(rows.size()<8)return {};
    auto hash=[](const S& t){uint64_t h=0;for(C c:t)h=h*base+uint64_t(c)+1;return h;};
    auto family=[](C c){return isHangulSyl(c)?1:isKanaHan(c)?2:isAsciiAlpha(c)?3:0;};
    auto context=[&](size_t p,bool backward,int script){
        S t;int blanks=0;
        while(t.size()<10&&(backward?p>0:p<s.size())){
            C c=backward?s[--p]:s[p++];
            if(c==U'\n'){if(++blanks>4)break;continue;}
            if(isWS(c)||isInvisible(c)||c==U'\r')continue;
            if(family(c)!=script)break;
            blanks=0;t+=c;
        }
        if(backward)std::reverse(t.begin(),t.end());
        return t;
    };
    std::unordered_map<uint64_t,std::vector<size_t>> seen;
    std::vector<Evidence> evidence;std::vector<Candidate> candidates;
    for(size_t i=0;i+1<rows.size();++i){
        auto a=rows[i],b=rows[i+1];int script=family(s[a.b-1]);
        if(!script||family(s[b.a])!=script)continue;
        int nl=int(std::count(s.begin()+a.b,s.begin()+b.a,U'\n'));if(nl<1||nl>4)continue;
        S left=visText(std::u32string_view(s).substr(a.a,a.b-a.a)),right=visText(std::u32string_view(s).substr(b.a,b.b-b.a));
        if(endKind(left)==2||sentenceTail(left)||continuation_repair::shift(right)||continuation_repair::quoteStart(right)||
           mixed_break::unitRow(left,none)||mixed_break::unitRow(right,none)||isListItemStart(right)||isTableRow(left)||
           isTableRow(right)||isFieldLine(left)||isFieldLine(right))continue;
        bool heading=isHeading(left,widthOf(left))||isHeading(right,widthOf(right));
        // A short fragment may look like a heading in isolation. The actual
        // chapter/list/table gates above still apply; require stronger proof.
        if(heading&&left.size()>3&&right.size()>3)continue;
        S l=context(a.b,true,script),r=context(b.a,false,script);
        if(l.size()<2||r.size()<2)continue;
        size_t ls=std::min(half,l.size()),rs=std::min(half,r.size());
        if(ls<half)rs=std::min(12-ls,r.size());
        if(rs<half)ls=std::min(12-rs,l.size());
        if(ls+rs<(script==3?10u:7u))continue;
        bool strict=script==3||ls!=half||rs!=half||heading||nl>=3||(a.b-a.a<3&&b.b-b.a<3);
        S signature=l.substr(l.size()-ls)+r.substr(0,rs);
        auto key=hash(signature);
        if(evidence.size()>=16384&&seen.find(key)==seen.end())continue;
        auto & indices=seen[key];size_t idx=evidence.size();
        for(size_t j:indices)if(evidence[j].pattern==signature&&evidence[j].pivot==ls){idx=j;break;}
        if(idx==evidence.size()){
            if(evidence.size()>=16384)continue;
            indices.push_back(idx);
            evidence.push_back({std::move(signature),ls});
        }
        bool protect=script==1&&protectedKoreanSpace(repairLast(left),repairFirst(right));
        int trailing=0,leading=0;bool tab=false,after=false;
        for(size_t p=a.b;p<b.a;++p){
            if(s[p]==U'\n'){after=true;leading=0;continue;}
            if(s[p]==U'\r'||isInvisible(s[p]))continue;
            if(isWS(s[p])){if(after)++leading;else ++trailing;tab|=s[p]==U'\t';}
        }
        // Single ordinary trailing space remains authorial evidence. Multiple
        // padding columns or a tab are ambiguous if the intact witnesses
        // prove the same word-internal boundary three times.
        bool padded=trailing>0&&(trailing>1||leading>1||tab);
        candidates.push_back({a.b,b.a,idx,strict?3:2,protect||(trailing>0&&!padded),padded});
    }
    if(candidates.size()<3)return {};
    // A witness's *pivot* must be intact. Surrounding context may contain
    // line-wrap damage itself; that is not a reason to discard the original
    // separator. This makes the evidence less dependent on prior cleanup.
    S v;std::vector<size_t> pos;std::vector<int> rowAt;
    v.reserve(s.size());pos.reserve(s.size());rowAt.reserve(s.size());
    for(size_t i=0;i<rows.size();++i){
        const auto& row=rows[i];
        for(size_t p=row.a;p<row.b;++p)if(!isWS(s[p])&&!isInvisible(s[p])){
            v+=s[p];pos.push_back(p);rowAt.push_back(int(i));
        }
    }
    // Index the common seven-character prefix. Every full match still
    // requires exactly the original length, text and row checks. Each
    // evidence entry observes the same increasing start positions.
    constexpr size_t prefixLen=7;
    std::unordered_map<uint64_t,std::vector<size_t>> prefixes;
    prefixes.reserve(evidence.size());
    for(size_t j=0;j<evidence.size();++j)
        prefixes[hash(evidence[j].pattern.substr(0,prefixLen))].push_back(j);
    if(v.size()>=prefixLen){
        uint64_t power=1;for(size_t k=1;k<prefixLen;++k)power*=base;
        uint64_t h=hash(v.substr(0,prefixLen));
        for(size_t start=0;start+prefixLen<=v.size();++start){
            auto it=prefixes.find(h);
            if(it!=prefixes.end())for(size_t j:it->second){
                auto& e=evidence[j];size_t n=e.pattern.size();
                if(start+n>v.size()||rowAt[start+n-1]-rowAt[start]>3||v.compare(start,n,e.pattern)!=0)continue;
                size_t k=start+e.pivot;
                if(rowAt[k-1]!=rowAt[k])continue; // never infer a witness's separator
                size_t a=pos[k-1]+1,b=pos[k];bool spaced=false;
                for(size_t p=a;p<b;++p)spaced|=isWS(s[p]);
                // Disallow a remote match joined across a scene gap.
                bool unsafe=false;
                for(size_t q=start+1;q<start+n;++q)if(rowAt[q-1]!=rowAt[q]&&
                    std::count(s.begin()+pos[q-1]+1,s.begin()+pos[q],U'\n')>2){unsafe=true;break;}
                if(unsafe)continue;
                int row=rowAt[k],& count=spaced?e.spaced:e.joined,& last=spaced?e.lastSpaced:e.lastJoined;
                if(last!=row){if(count<3)++count;last=row;}
                if(rowAt[start]==rowAt[start+n-1]){
                    int& full=spaced?e.fullSpaced:e.fullJoined,& lastFull=spaced?e.lastFullSpaced:e.lastFullJoined;
                    if(lastFull!=row){if(full<3)++full;lastFull=row;}
                }
            }
            if(start+prefixLen<v.size())h=(h-(uint64_t(v[start])+1)*power)*base+uint64_t(v[start+prefixLen])+1;
        }
    }
    std::vector<mixed_break::Edit> out;
    for(const auto& c:candidates){
        const auto& e=evidence[c.index];
        bool join=!c.protect&&(c.padded?e.fullJoined>=3:(e.fullJoined>=c.min||e.joined>=3))&&e.spaced==0;
        bool space=(e.fullSpaced>=c.min||e.spaced>=3)&&e.joined==0;
        if(join||space)out.push_back({c.a,c.b,space?U" ":U"",true});
    }
    return out;
}

// Restore only independently recognizable structures. Never feed the result
// to the prose classifier: a log record is not a sentence or paragraph.
static std::vector<mixed_break::Edit> structuredFragmentEdges(const S& s){
    struct R{size_t a,b,x,y;};std::vector<R> rows;
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==S::npos)b=s.size();size_t x=a,y=b;
        if(y>x&&s[y-1]==U'\r')--y;
        while(x<y&&(isWS(s[x])||isInvisible(s[x])))++x;
        while(y>x&&(isWS(s[y-1])||isInvisible(s[y-1])))--y;
        rows.push_back({a,b,x,y});a=b==s.size()?b:b+1;
    }
    std::vector<mixed_break::Edit> out;
    auto digit=[](C c){return c>=U'0'&&c<=U'9';};
    auto east=[](C c){return isHangulSyl(c)||isKanaHan(c);};
    auto edge=[&](size_t a,size_t b,bool space){
        if(a<b&&std::find(s.begin()+a,s.begin()+b,U'\n')!=s.begin()+b)
            out.push_back({a,b,space?U" ":U"",true});
    };
    for(size_t i=0;i<rows.size();++i){
        auto r=rows[i];if(r.x==r.y)continue;
        // Short balanced labels consisting of East Asian glyphs. An ordinary
        // multi-word Korean phrase is not a no-space label.
        C open=s[r.x],close=open==U'<'?U'>':detachedClose(open);
        if(close&&std::u32string_view(U"[【〔〈《＜<［").find(open)!=S::npos){
            std::vector<size_t> pos{r.x};size_t letters=0,last=i;bool allSingle=true,hanOnly=true,closed=false,safe=true;
            for(size_t j=i;j<rows.size()&&j<=i+12&&safe&&!closed;++j){
                auto q=rows[j];size_t x=q.x+(j==i?1:0),body=0;
                if(q.x==q.y){if(j>last+3)break;continue;}
                for(size_t k=x;k<q.y;++k){
                    C c=s[k];if(isInvisible(c))continue;
                    if(c==close&&k+1==q.y){pos.push_back(k);closed=true;break;}
                    if(!east(c)){safe=false;break;}
                    ++letters;++body;hanOnly&=!isHangulSyl(c);pos.push_back(k);
                }
                allSingle&=body<=1;last=j;
            }
            if(safe&&closed&&last>i&&letters>=2&&letters<=24&&(hanOnly||allSingle)){
                for(size_t k=1;k<pos.size();++k)edge(pos[k-1]+1,pos[k],false);
                i=last;continue;
            }
        }
        // A complete HH:MM:SS | field | field ... record on individual
        // glyph rows. Require explicit pipe delimiters and literal space rows.
        if(r.y-r.x!=1||!digit(s[r.x]))continue;
        std::vector<size_t> pos;S record;size_t j=i;
        for(;j<rows.size()&&j<i+180;++j){
            auto q=rows[j];if(q.x==q.y){
                size_t b=q.b;if(b>q.a&&s[b-1]==U'\r')--b;
                if(b-q.a!=1||s[q.a]!=U' ')break;
                pos.push_back(q.a);record+=U' ';continue;
            }
            if(q.y-q.x!=1)break;
            pos.push_back(q.x);record+=s[q.x];
        }
        if(record.size()<18||record[2]!=U':'||record[5]!=U':'||
           !digit(record[0])||!digit(record[1])||!digit(record[3])||
           !digit(record[4])||!digit(record[6])||!digit(record[7])||
           record[0]>U'2'||(record[0]==U'2'&&record[1]>U'3')||
           record[3]>U'5'||record[6]>U'5'||record[8]!=U' ')continue;
        size_t first=record.find_first_not_of(U' ',8);
        if(first==S::npos||record[first]!=U'|'||std::count(record.begin(),record.end(),U'|')<2||
           record.find(U" | ")==S::npos||record.find_first_of(U"\t<>[]{}")!=S::npos)continue;
        bool field=false;size_t fields=0;
        for(size_t k=first+1;k<record.size();++k){
            if(record[k]==U'|'){if(!field){fields=0;break;}++fields;field=false;}
            else if(record[k]!=U' ')field=true;
        }
        if(fields<1||!field)continue;
        for(size_t k=1;k<pos.size();++k){
            if(record[k-1]==U' ')continue;
            size_t end=k;while(end<pos.size()&&record[end]==U' ')++end;
            if(end==pos.size())break;
            edge(pos[k-1]+1,pos[end],end!=k);k=end;
        }
        i=j-1;
    }
    return out;
}

// Local physical evidence for the two paragraph-preserving styles only.
// Mixed layouts can hide a repeated line width when measured document-wide.
static std::vector<mixed_break::Edit> localParagraphBreaks(const S& s){
    struct Row{size_t a,b;int w,pad,ko,words;bool unfinished;};
    std::vector<Row> rows;auto series=chapseries::detect(s);
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==S::npos)b=s.size();size_t x=a,y=b;int pad=0;
        while(x<y&&(isWS(s[x])||isInvisible(s[x]))){pad+=isWS(s[x]);++x;}
        while(y>x&&(isWS(s[y-1])||isInvisible(s[y-1])||s[y-1]==U'\r'))--y;
        if(x<y){
            S t=visText(std::u32string_view(s).substr(x,y-x));int ko=0,words=0;for(C c:t){ko+=isHangulSyl(c);words+=isWS(c);}
            rows.push_back({x,y,widthOf(t),pad,ko,words,endKind(t)==0&&!sentenceTail(t)});
        }
        a=b==s.size()?b:b+1;
    }
    std::vector<mixed_break::Edit> out;
    for(size_t i=0;i+1<rows.size();++i){
        auto a=rows[i],b=rows[i+1];
        if(!a.unfinished||a.ko<12||a.words<3||a.w<30||a.pad>1||b.pad>1||b.ko<2||
           std::count(s.begin()+a.b,s.begin()+b.a,U'\n')!=2)continue;
        S x=visText(std::u32string_view(s).substr(a.a,a.b-a.a)),y=visText(std::u32string_view(s).substr(b.a,b.b-b.a));
        if(x.empty()||y.empty()||continuation_repair::quoteEnd(x)||continuation_repair::quoteStart(y)||
           continuation_repair::shift(y)||series.match(x)||series.match(y)||isHeading(x,widthOf(x))||
           isHeading(y,widthOf(y))||isTableRow(x)||isTableRow(y)||isFieldLine(x)||isFieldLine(y)||
           mixed_break::unitRow(x,series)||mixed_break::unitRow(y,series)||isListItemStart(y))continue;
        // A local fixed wrapping margin must recur on at least four other
        // unfinished prose rows. A real larger paragraph/scene gap is excluded.
        int near=0,wide=0;
        for(size_t j=i>12?i-12:0;j<std::min(rows.size(),i+13);++j){
            if(j==i)continue;auto q=rows[j];
            if(q.unfinished&&q.ko>=12&&q.words>=3&&q.pad<=1){
                near+=std::abs(q.w-a.w)<=3;wide+=q.w>a.w+8;
            }
        }
        if(near<4||wide>1)continue;
        S l=repairLast(x),r=repairFirst(y);
        if(l.empty()||r.empty())continue;
        bool lexical=!protectedKoreanSpace(l,r)&&(repairStrictCross(l,r)||repairLexicalCross(l,r));
        bool trailing=false;for(size_t j=a.b;j<b.a&&s[j]!=U'\n';++j)trailing|=isWS(s[j]);
        S first=y;size_t stop=first.find_first_of(U".!?。！？");if(stop!=S::npos)first.resize(stop+1);
        bool subject=l.size()>=2&&std::u32string_view(U"가이은는").find(l.back())!=S::npos&&endKind(y)==2;
        bool grammar=continuation_repair::grammatical(x,y)||continuation_repair::auxiliary(x,first)||subject;
        if(lexical&&!trailing)out.push_back({a.b,b.a,U"",true,true});
        else if(grammar)out.push_back({a.b,b.a,U" ",true,true});
    }
    return out;
}

// 낱말 중간이 잘린 자리: "어디론가 사 / 라져 갔다". 뒤 조각은 혼자 쓰일 수 없는 말이고, 붙이면 사전으로 확인되는 낱말일 때만.
// 줄 끝에 혼자 남아도 자연스러운 한 글자 말(관형사·대명사·부사·의존 명사·흔한 명사): "할 수 / 없다", "한 / 번"
static bool loneSyllable(C c){
    return S(U"그이저나너내네제뭐왜한두세온전각매몇첫새헌옛약더덜잘못안좀꼭곧또참막다늘딱쭉푹수것데때곳줄뿐중등채적지듯만번개명권잔장살년월일초분시쪽"
             U"뒤앞옆속밖위밑안끝곁틈후말집길눈손발몸입코귀목배등팔꽃밤낮봄날달별해물불산강들땅비문방벽창책옷밥술돈힘꿈맛빛소닭새칼총활피뼈살땀숨넋혼왕신님놈년딸형간큰갈올볼할될된본준쓴든난선탄").find(c)!=S::npos;
}
// 한 글자 동사 어간 + 낱말 첫머리에 올 수 없는 어미: "읽 / 었다", "했 / 다", "없 / 었지만"
static bool stemEnding(const S& l,const S& r){
    const C c=l.back();const int j=int(c-0xAC00)%28;
    if(!repairVerbTail(r)&&!repairOneOf(r,{U"었다가",U"았다가",U"였다가",U"었다면",U"았다면",U"였다면",U"었는데",U"았는데",U"였는데",U"었으나",U"았으나",U"었기",U"았기",U"었기에",U"았기에"}))return false;
    if(j==20&&c!=U'있')return true;                                      // 했·갔·었: 받침 ㅆ은 낱말 끝이 될 수 없음
    static const S stems=U"있없않읽먹받걷듣놓믿앉입벗찾묻잊넘잡씻닦쌓얻갖꺾붙찍눕웃죽심숨품젊늙맑밝붉굵얇넓좁깊높낮얕짧많적싫옳좋같곱춥덥맵쉽밉굽돕줍눕굶닮삶옮핥훑뚫끓앓잃";
    return stems.find(c)!=S::npos&&(l.size()==1||std::u32string_view(U"있없않많싫").find(c)!=S::npos)&&!repairOneOf(r,{U"지",U"자",U"기",U"면",U"다",U"게",U"서",U"고"});
}
static bool cutWord(const S& l,const S& r){
    if(l.empty()||r.empty()||l.size()+r.size()>10)return false;
    if(stemEnding(l,r))return true;
    if(l.size()==1&&loneSyllable(l[0]))return false;
    if(l.size()>1&&(repairStandaloneShape(l)||repairIndependent(l)))return false;
    const S w=l+r;const int shape=repairWordShape(w);
    // 앞 조각이 낱말일 수 없는 한 글자이고 붙이면 동사 꼴이면, 뒤 조각이 우연히 다른 낱말과 같아도 이음: "기 / 다렸다가"
    if((repairStandaloneShape(r)||repairIndependent(r))&&!(l.size()==1&&r.size()>=2&&(shape&2)))return false;
    return shape||(repairVerbStem(w)&&!(repairLex(w)&2));   // 뒤쪽은 사라져(사라지+어)처럼 줄어든 꼴
}
// 빈 줄·공백만 있는 줄·큰 정렬 공백을 사이에 두고 끊긴 조각 (v2.8.3)
// "나 / (빈 줄) / 는 그날", "真帆 / (공백 줄) / は夕暮れ", "Evan check      /       ed", "showed 2 / (빈 줄) / :3"
// 앞 줄이 문장 중간에서 끝나고 뒷 줄이 혼자 시작할 수 없는 말로 시작할 때만 이음. 모든 정리 방식에 같은 근거로 씀
// (끊긴 줄: 합치지 않음 은 이 근거를 쓰지 않음). 깨끗한 빈 줄 사이의 띄어 쓰는 이음은 하지 않음(시·짧은 문단 보호).
// 줄 첫 낱말 r이 앞 낱말 l에 붙는 조사인지 (v2.11.0). 이름씨와 모양이 같은 말은 뒷말을 보고 가림.
// "시간 / 이 너무 늦었다"는 조사, "…어두움 / 이 소설은 …입니다"의 '이'는 가리키는 말이라 새 문장의 첫머리
static bool particleHere(const S& l,const S& r,const S& yv,bool strongGap,int nl){
    if(l.empty())return true;
    const int jong=int(l.back()-0xAC00)%28;
    if(l.size()>=2&&(repairLex(l)||repairStandaloneShape(l))){   // 온전한 낱말 뒤에서 받침과 맞지 않으면 조사가 아님 (기억 / 가 보자). "기꺼 / 이"는 낱말 중간
        if(repairOneOf(r,{U"이",U"은",U"을",U"과",U"으로",U"이나",U"이라도",U"이라면",U"이라고"})&&!jong)return false;
        if(repairOneOf(r,{U"가",U"를",U"와",U"나"})&&jong)return false;
        if(r==U"로"&&jong&&jong!=8)return false;
    }
    size_t p=r.size();while(p<yv.size()&&isWS(yv[p]))++p;
    if(p==r.size()||p>=yv.size())return true;
    size_t q=p;while(q<yv.size()&&isHangulSyl(yv[q]))++q;
    const S n=yv.substr(p,q-p);
    if(r==U"가")return strongGap||nl<2||!(repairStarts(n,U"보")||repairStarts(n,U"본")||repairStarts(n,U"볼")||repairStarts(n,U"봐")||repairStarts(n,U"봤")||repairStarts(n,U"버"));
    if(r==U"만")return !(p<yv.size()&&isDigit(yv[p]))&&!(repairStarts(n,U"하루")||repairStarts(n,U"이틀")||repairStarts(n,U"사흘"));
    if(r!=U"이"||n.empty())return true;
    if(q<yv.size()&&isTermChar(yv[q]))return true;                                  // "…이 빛났다."
    auto noun=[](const S& w){
        if(w.empty()||repairOneOf(w,{U"나",U"너",U"저",U"그",U"그녀",U"우리",U"자신",U"서로",U"모두",U"누구",U"아무"}))return false;
        if(w.size()==1)return S(U"글책집산강방곳말일날때점땅칼검탑문길꽃몸꿈섬성밤놈년분자약병옷돈술법힘땐").find(w[0])!=S::npos;
        return (repairLex(w)&1)||repairOneOf(w,{U"웹소설",U"웹툰",U"단편",U"장편",U"연재",U"세계관",U"작"});
    };
    const bool clean=nl>=2&&!strongGap;                                             // 멀쩡한 빈 줄을 사이에 둔 곳: 애매하면 원문 그대로
    // '이'가 앞에 오면 대개 가리키는 말인 이름씨 ("이 세계", "이 마을에는"). 그 밖의 말("낙엽 / 이 발밑에서")은 조사로 봄
    static const std::unordered_set<S> pointed={U"소설",U"작품",U"이야기",U"글",U"책",U"웹소설",U"웹툰",U"시리즈",U"세계",U"세상",U"세계관",U"마을",U"도시",U"나라",U"땅",U"집",U"방",U"곳",U"학교",U"섬",U"탑",U"게임",U"시대",
        U"순간",U"시점",U"날",U"밤",U"성",U"왕국",U"제국",U"대륙",U"숲",U"병원",U"회사",U"방송",U"사이트",U"카페",U"장면",U"편",U"회차",U"부분",U"정도",U"사람",U"남자",U"여자",U"아이",U"녀석",U"자식",U"놈",U"일",U"말",U"점",U"사건"};
    if(clean&&pointed.count(n)&&n!=U"말"&&n!=U"일"&&n!=U"성")return false;            // "이 세계 최강의", "이 정도 실력으로"
    for(const C* e:{U"에서는",U"에서도",U"에서",U"에게는",U"에게",U"에는",U"으로",U"처럼",U"까지",U"부터",U"마다",U"들은",U"들이",U"들의",U"들을",U"은",U"는",U"이",U"가",U"의",U"에",U"로",U"과",U"와",U"도",U"만",U"을",U"를"}){
        const S t(e);
        if(n.size()<=t.size()||n.compare(n.size()-t.size(),t.size(),t)!=0)continue;
        const S w=n.substr(0,n.size()-t.size());
        const bool topic=t==U"은"||t==U"는"||t==U"들은";
        if(noun(w)&&(t==U"을"||t==U"를")&&!repairOneOf(w,{U"소설",U"작품",U"글",U"책"})){   // "바람 / 이 문을 열었다."
            size_t z=yv.size();while(z&&!isHangulSyl(yv[z-1]))--z;
            if(z>=2&&yv[z-1]==U'다'&&int(yv[z-2]-0xAC00)%28==20)return true;
        }
        // "이 소설은"은 어디서나 새 문장. "바람 / 이 문을 열었다"일 수 있는 것은 멀쩡한 빈 줄 너머에서만 새 문장으로 봄
        if(noun(w))return !(topic||(clean&&pointed.count(w))||repairOneOf(w,{U"소설",U"작품"})||(t==U"의"&&repairOneOf(w,{U"이야기",U"글",U"책"})));
        // 사전에 없는 이름씨("이 웹소설은"): 풀이말의 꾸미는 꼴("있는", "깊은", "흘러내리는")이 아닐 때
        if(topic&&w.size()>=2&&!adnominalVerb(n)&&!repairVerbStem(w)&&!clausePredicateWord(n)&&
           S(U"있없않읽먹받걷듣놓믿앉입벗찾묻잊넘잡젊늙맑밝붉굵얇넓좁깊높낮얕짧많적싫옳좋같검희얼").find(w.back())==S::npos&&
           repairStandaloneShape(w))return false;
        break;
    }
    return true;
}
namespace fragment_bridge {
static bool hira(C c){return c>=0x3041&&c<=0x309F;}
static bool kata(C c){return c>=0x30A0&&c<=0x30FF;}
static bool han(C c){return (c>=0x3400&&c<=0x4DBF)||(c>=0x4E00&&c<=0x9FFF);}
static bool latin(C c){return isAsciiAlpha(c);}
static bool lowerLatin(C c){return c>='a'&&c<='z';}
static bool gapSpace(C c){return isWS(c)||c==U'\r'||c==U'\n'||isInvisible(c);}
static bool commonShort(const S& w){
    static const char32_t* xs[]={U"a",U"A",U"I",U"an",U"An",U"of",U"to",U"in",U"on",U"at",U"is",U"it",U"be",U"by",U"or",U"as",
        U"do",U"go",U"he",U"me",U"my",U"no",U"so",U"up",U"us",U"we",U"if",U"am",U"In",U"On",U"At",U"It",U"He",U"We",U"So",U"No",U"My",nullptr};
    for(int i=0;xs[i];++i)if(w==xs[i])return true;
    return false;
}
// 혼자서는 문장 첫머리에 올 수 없는 일본어 글자 (조사·작은 글자·촉음·장음)
static bool jaNoStart(const S& y,size_t k){
    C c=y[k];C n=k+1<y.size()?y[k+1]:0;
    if(S(U"をんっゃゅょぁぃぅぇぉゎッャュョァィゥェォーゝゞヽヾ").find(c)!=S::npos)return true;
    if(c==U'は')return n!=U'い'&&n!=U'っ'&&n!=U'じ';
    if(c==U'が'||c==U'へ')return true;
    if(c==U'に')return n!=U'も'&&n!=U'ゃ';
    if(c==U'の')return n!=U'だ'&&n!=U'で';
    return false;
}
static bool openMark(C c){return S(U"([{（［｛【〔〖〈《「『“‘").find(c)!=S::npos;}
static bool closeLead(C c){return S(U"」』”’）)]】〕〗〉》、。，,!?！？").find(c)!=S::npos;}
static bool jaComma(C c){return c==U'、'||c==U'，';}
std::vector<mixed_break::Edit> find(const S& s){
    struct R{size_t ls,le,x,y;};std::vector<R> rows;
    for(size_t a=0;a<=s.size();){
        size_t b=s.find(U'\n',a);if(b==S::npos)b=s.size();
        size_t x=a,y=b;
        while(x<y&&gapSpace(s[x]))++x;
        while(y>x&&gapSpace(s[y-1]))--y;
        if(x<y)rows.push_back({a,b,x,y});
        if(b==s.size())break;
        a=b+1;
    }
    std::vector<mixed_break::Edit> out;
    auto series=chapseries::detect(s);
    size_t joinedInto=size_t(-1);   // 바로 앞 조각과 이어진 줄 (끊긴 조각이 사슬처럼 이어지는 곳)
    for(size_t i=0;i+1<rows.size();++i){
        const R& X=rows[i];const R& Y=rows[i+1];
        int nl=0;bool wsLine=false;
        for(size_t k=X.le;k<Y.ls;){size_t e=s.find(U'\n',k);if(e==S::npos||e>=Y.ls)e=Y.ls;
            for(size_t q=k;q<e;++q)if(s[q]!=U'\r'){wsLine=true;break;}
            k=e+1;}
        for(size_t k=X.y;k<Y.x;++k)nl+=s[k]==U'\n';
        if(nl<1||nl>7)continue;
        size_t trail=0;for(size_t k=X.y;k<X.le;++k)trail+=isWS(s[k]);
        size_t lead=0;for(size_t k=Y.ls;k<Y.x;++k)lead+=isWS(s[k]);
        const bool padded=nl==1&&(trail>=3||lead>=3);
        // 줄바꿈 하나뿐인 깨끗한 자리도 혼자 시작할 수 없는 말이면 이음 (다른 근거는 기존 판단에 맡김)
        // 확실히 망가진 자리: 공백만 있는 줄, 큰 정렬 공백, 바로 앞에서 이어진 끊긴 조각의 사슬.
        // 깨끗한 빈 줄 사이에서는 혼자 시작할 수 없는 말(조사·어미·닫는 부호 등)만 이음 (시·제목 보호)
        const bool strongGap=wsLine||padded||joinedInto==i;
        S xv=visText(std::u32string_view(s).substr(X.x,X.y-X.x)),yv=visText(std::u32string_view(s).substr(Y.x,Y.y-Y.x));
        if(xv.empty()||yv.empty())continue;
        C xe=xv.back(),yf=yv.front();
        int sep=-1;   // -1 잇지 않음, 0 붙여 이음, 1 띄워 이음
        auto structuralRow=[&](const S& v){
            return isTableRow(v)||isSymbolLine(v)||series.match(v)||chapseries::endMarker(v)||isTagLine(v)||
                   v.find_first_of(U"|=<>\\┃━│─┏┓┗┛")!=S::npos;
        };
        // 1) 여는 괄호·따옴표로 끝난 줄: 짝은 다음 줄에 있음
        if(openMark(xe)&&!structuralRow(xv))sep=0;
        // 2) 닫는 부호·쉼표·마침표로 시작하는 줄 (말줄임표·부호만 늘어선 줄은 제외)
        else if(closeLead(yf)&&(isLetterDigit(xe)||(isCloseQuote(yf)||isCloseBracket(yf)||yf==U'」'||yf==U'』'||yf==U'）')&&
                (isTermChar(xe)||isLetterDigit(xe)))&&!(yv.size()>1&&(yv[1]==U'.'||yv[1]==U'…'))&&
                !(yf==U'.'&&yv.size()>1&&yv[1]==U'.'))sep=0;
        // 3) 일본어 인용 꼬리: 「…」 / と言った
        else if((xe==U'」'||xe==U'』')&&(yf==U'と'||(yf==U'っ'&&yv.size()>1&&yv[1]==U'て')))sep=0;
        else if(structuralRow(xv)||structuralRow(yv)||isListItemStart(yv)||
                continuation_repair::terminal(xv)||openMark(yf))sep=-1;
        // 4) 숫자가 끊긴 곳: "1,2 / 04.75", "showed 2 / :3"
        else if(isDigit(xe)&&(isDigit(yf)||(yf==U':'&&yv.size()>1&&isDigit(yv[1])))){
            bool xnum=true,ynum=true;for(C c:xv)if(!isDigit(c)&&!isWS(c))xnum=false;for(C c:yv)if(!isDigit(c)&&!isWS(c))ynum=false;
            if(!(xnum&&ynum))sep=0;
        }
        // 5) 쉼표로 끝난 줄
        else if(xe==U','&&(isHangulSyl(yf)||latin(yf))){if(strongGap)sep=1;}
        else if(jaComma(xe)&&(han(yf)||hira(yf)||kata(yf))){if(strongGap)sep=0;}
        // 6) 한국어
        else if(isHangulSyl(xe)&&isHangulSyl(yf)){
            // 낱말은 원문에서 잘라 봄 (보이지 않는 글자도 낱말 경계로 봄: "의\u200c일을")
            size_t a=X.y;while(a>X.x&&isHangulSyl(s[a-1]))--a;S l=s.substr(a,X.y-a);
            size_t b=Y.x;while(b<Y.y&&isHangulSyl(s[b]))++b;S r=s.substr(Y.x,b-Y.x);
            bool rWhole=b==Y.y||!isLetterDigit(s[b]);
            if(rWhole&&repairParticle(r)){if(particleHere(l,r,yv,strongGap,nl))sep=0;}
            else if(cutWord(l,r)||(strongGap&&(repairStrictCross(l,r)||repairLexicalCross(l,r))))sep=0;
            else if((wsLine||padded)&&!mixed_break::finished(xv)&&xv.size()>=2)sep=1;
            else if(joinedInto==i&&xv.size()<=5&&!mixed_break::finished(xv)&&
                    std::none_of(xv.begin(),xv.end(),[](C c){return isDigit(c);}))sep=2;   // 끊긴 조각의 사슬: "나 / 는 / 그날 / 밤"
        }
        // 7) 영어: 뒷 줄이 소문자로 시작 (문장은 소문자로 시작하지 않음)
        else if(latin(xe)&&lowerLatin(yf)){
            size_t a=xv.size();while(a&&latin(xv[a-1]))--a;S l=xv.substr(a);
            size_t b=0;while(b<yv.size()&&latin(yv[b]))++b;S r=yv.substr(0,b);
            sep=((r.size()<=2&&!commonShort(r))||(l.size()<=2&&!commonShort(l)))?0:1;   // 짧은 조각은 낱말 중간
            if(sep==1&&!strongGap)sep=-1;
        }
        // 8) 일본어·중국어
        else if((han(xe)||hira(xe)||kata(xe))&&(han(yf)||hira(yf)||kata(yf))){
            bool kanaX=false;for(C c:xv)kanaX|=hira(c)||kata(c);
            bool commaX=false;for(C c:xv)commaX|=jaComma(c);
            if(hira(yf)||kata(yf)){
                if(jaNoStart(yv,0))sep=0;
                else if(strongGap&&kanaX&&xv.size()>=3&&hira(yf))sep=0;
            }else if(han(yf)){
                // 한자로 시작: 앞 줄이 문장 중간(쉼표 뒤)이고 뒷 줄이 짧게 문장을 끝낼 때만
                size_t t=yv.find_first_of(U"。！？");
                if(strongGap&&commaX&&t!=S::npos&&t<=12)sep=0;
                else if(strongGap&&kanaX&&hira(xe)&&xv.size()>=4)sep=0;
            }
        }
        if(sep<0)continue;
        // 띄워 잇는 약한 근거는 제목처럼 보이는 앞 줄에는 쓰지 않음
        if(sep==1&&isHeading(xv,widthOf(xv)))continue;
        out.push_back({X.y,Y.x,sep?U" ":U"",true});joinedInto=i+1;
    }
    return out;
}
} // namespace fragment_bridge
// 글 전체에서 한 곳만 끊겨 있어도 이을 수 있는 확실한 문법 근거:
// 줄이 용언의 꾸미는 꼴("…키스를 나눈", "…떠나던")로 끝나면 문장이 거기서 끝날 수 없음.
// 빈 줄 하나(줄바꿈 둘)만 대상. 장면 구분일 수 있는 더 넓은 간격과 제목·목록·대사 경계는 그대로 둠.
static bool adnominalVerb(const S& w){
    if(w.size()<2||w.size()>10||repairLex(w))return false;      // 명사(시간·사진·마을)와 낱말 중간에서 잘린 어간은 제외
    C c=w.back();S root=w.substr(0,w.size()-1);
    if(c==U'는'||c==U'던'||c==U'은'||c==U'을')
        return root.size()>=2&&!(repairLex(root)&1)&&repairVerbStem(root);   // 명사 + 은/는/을(조사)은 제외
    int j=int(c-0xAC00)%28;if(j!=4&&j!=8)return false;           // 받침 ㄴ·ㄹ: 나누+ㄴ, 떠나+ㄹ
    root=w;root.back()=c-j;
    return (repairLex(root)&2)!=0;
}
// 꾸미는 말 없이는 쓰이지 않는 말로 시작하는 줄: "뒤에", "채로", "동안" …
static bool dependentNounStart(const S& y){
    return repairOneOf(repairFirst(y),{U"뒤",U"뒤에",U"뒤에야",U"뒤에도",U"뒤로",U"뒤엔",U"뒤에는",U"후",U"후에",U"후에야",U"후에도",U"후로",U"후엔",U"후에는",
        U"직후",U"직후에",U"채",U"채로",U"동안",U"동안에",U"동안에도",U"때",U"때에",U"때에도",U"때마다",U"때까지",U"때부터",U"때는",U"때문에",U"때문이었다",
        U"것",U"것이",U"것은",U"것을",U"것도",U"것이다",U"것이었다",U"것처럼",U"듯",U"듯이",U"듯한",U"만큼",U"대로",U"수",U"수가",U"수는",U"수도",U"수밖에",
        U"적이",U"적은",U"적도",U"줄",U"줄은",U"줄을",U"탓에",U"덕분에",U"바람에",U"김에",U"와중에",U"도중에",U"지"});
}
// single: 빈 줄 없이 줄만 바뀐 곳도 봄 (파괴된 문단 복구 전용)
static std::vector<mixed_break::Edit> lonelyClauseBreaks(const S& s,bool single=false){
    std::vector<mixed_break::Edit> out;
    auto visible=[&](size_t i){return !isWS(s[i])&&!isInvisible(s[i])&&s[i]!=U'\r';};
    struct Cut{size_t first,second;bool word;};std::vector<Cut> found;
    size_t pa=0,pb=0;bool have=false;int blanks=0;
    for(size_t a=0;a<s.size();){
        size_t n=s.find(U'\n',a);if(n==S::npos)n=s.size();
        size_t x=a,y=n;while(x<y&&!visible(x))++x;while(y>x&&!visible(y-1))--y;
        if(x==y)++blanks;
        else {
            C e=have?s[pb-1]:0;int j=isHangulSyl(e)?int(e-0xAC00)%28:0;
            if(have&&blanks<=1&&isHangulSyl(s[x])&&(j==4||j==8)){
                S t=visText(std::u32string_view(s).substr(pa,pb-pa)),u=visText(std::u32string_view(s).substr(x,y-x));
                int ko=0,sp=0,ko2=0;for(C c:t){ko+=isHangulSyl(c);sp+=c==U' ';}for(C c:u)ko2+=isHangulSyl(c);
                S w=repairLast(t);
                bool dep=dependentNounStart(u);
                bool one=dep&&w.size()==1&&t.size()>1&&isWS(t[t.size()-2])&&
                    repairOneOf(w,{U"간",U"온",U"본",U"준",U"쓴",U"든",U"한",U"할",U"된",U"될",U"갈",U"올",U"볼",U"줄",U"난",U"선",U"탄"});
                // "베어 문 / 뒤", "들어 민 / 채": 앞 낱말이 …아/어로 끝나면 이어지는 한 글자는 보조·본동사의 꾸미는 꼴
                if(dep&&!one&&w.size()==1&&t.size()>3&&isWS(t[t.size()-2])&&isHangulSyl(t[t.size()-3])&&int(w[0]-0xAC00)%28==4){
                    int q=int(t[t.size()-3]-0xAC00),v=(q/28)%21;
                    one=q%28==0&&(v==0||v==1||v==4||v==6||v==9||v==14);
                }
                // "준비하는 / 동안", "남겨진 / 채로": 명사에 붙은 하다·되다·지다 꼴은 다음 줄이 의존 명사일 때만
                bool light=dep&&w.size()>=3&&continuation_repair::anyEnd(w,{U"하는",U"되는",U"지는",U"하던",U"되던",U"있는",U"없는",U"있던",U"했던",U"었던",U"았던",U"였던",U"된",U"진",U"한"})&&!repairLex(w);
                // 빈 줄 없는 줄바꿈은 긴 줄 + 의존 명사일 때만 (시처럼 일부러 줄을 바꾼 짧은 줄은 그대로)
                if((blanks==1||single||(dep&&ko>=20))&&(one||light||adnominalVerb(w))&&ko2>=5&&
                   (dep?(ko>=12&&sp>=3):(ko>=22&&sp>=5&&continuation_repair::terminal(u))))found.push_back({pb,x,false});
            }
            // 낱말 중간은 일부러 끊는 일이 없으므로 빈 줄이 없어도, 어느 방식에서나 이음
            if(have&&blanks<=1&&isHangulSyl(e)&&isHangulSyl(s[x])&&(found.empty()||found.back().first!=pb)&&(s[pb]==U'\n'||s[pb]==U'\r')){
                size_t p=pb,q=x;while(p>pa&&pb-p<11&&isHangulSyl(s[p-1]))--p;while(q<y&&q-x<11&&isHangulSyl(s[q]))++q;
                if(p>pa&&isWS(s[p-1])&&cutWord(s.substr(p,pb-p),s.substr(x,q-x))){
                    int ko=0,sp=0;for(size_t k=pa;k<pb;++k){ko+=isHangulSyl(s[k]);sp+=s[k]==U' ';}
                    if(ko>=12&&sp>=3)found.push_back({pb,x,true});
                }
            }
            pa=x;pb=y;have=true;blanks=0;
        }
        a=n==s.size()?n:n+1;
    }
    if(found.empty())return out;
    auto series=chapseries::detect(s);
    for(auto g:found){
        size_t a=s.rfind(U'\n',g.first-1);a=a==S::npos?0:a+1;size_t b=s.find(U'\n',g.second);if(b==S::npos)b=s.size();
        auto trim=[](S t){while(!t.empty()&&(isWS(t.back())||t.back()==U'\r'))t.pop_back();size_t k=0;while(k<t.size()&&isWS(t[k]))++k;return t.substr(k);};
        S t=trim(visText(std::u32string_view(s).substr(a,g.first-a))),u=trim(visText(std::u32string_view(s).substr(g.second,b-g.second)));
        if(continuation_repair::structural(t,series)||continuation_repair::structural(u,series)||continuation_repair::shift(u)||
           mixed_break::unitRow(t,series)||mixed_break::unitRow(u,series)||isHeading(t,widthOf(t))||isHeading(u,widthOf(u))||
           isTableRow(t)||isTableRow(u)||isFieldLine(t)||isFieldLine(u)||isListItemStart(t)||isListItemStart(u))continue;
        out.push_back({g.first,g.second,g.word?U"":U" ",true});
    }
    return out;
}

// 위치와 상관없는 줄 끊김 판단 (v2.9.1)
// 끊긴 줄을 이을지 그 자리의 두 줄(과 바로 다음 줄)만 보고 정함: 같은 글이면 혼자 붙여넣든 큰 파일 속이든 같은 답.
// 문서 전체·구간의 끊긴 줄 비율은 보지 않음. 근거가 확실한 곳만 잇고, 애매하면 기존 판단에 맡김.
//   ① 낱말 중간 ("때 / 문에", "살아간다 / 고"): 줄 끝 공백·보이지 않는 글자가 있어도, 빈 줄 2개까지
//   ② 긴 서술 줄이 문장 중간에서 끝나고 다음 줄이 그 문장을 마무리 ("…들었다. 난 / 한쪽에…", "…사람들은 모두 / 광장에…")
//   ③ 조사·꾸밈 꼴로 끝난 첫 낱말만 떨어진 줄 ("그는 / 오래된 서랍…", "종이의 / 귀퉁이는…", "난 / 어제…")
// 제목·목록·표·구분선·대사 첫 줄·새 문장 첫머리는 건드리지 않음. 보이지 않는 글자는 지우지 않음(공백만 바꿈).
static std::vector<mixed_break::Edit> localBreakEdges(const S& s,bool acrossBlank){
    std::vector<mixed_break::Edit> out;
    struct Row{size_t a,b,x,y;};   // a,b: 줄 범위(보이지 않는 글자 포함), x,y: 보이는 글자 범위
    std::vector<Row> rows;
    auto vis=[&](size_t i){return !isWS(s[i])&&!isInvisible(s[i])&&s[i]!=U'\r';};
    for(size_t a=0;a<s.size();){
        size_t n=s.find(U'\n',a);if(n==S::npos)n=s.size();
        size_t x=a,y=n;while(x<y&&!vis(x))++x;while(y>x&&!vis(y-1))--y;
        if(x<y){
            size_t ra=a,rb=n;while(ra<x&&(isWS(s[ra])||s[ra]==U'\r'))++ra;while(rb>y&&(isWS(s[rb-1])||s[rb-1]==U'\r'))--rb;
            rows.push_back({ra,rb,x,y});
        }
        a=n==s.size()?n:n+1;
    }
    if(rows.size()<2)return out;
    const auto series=chapseries::detect(s);
    auto text=[&](const Row& r){return S(s.begin()+r.x,s.begin()+r.y);};
    auto plain=[&](const Row& r){return visText(std::u32string_view(s).substr(r.x,r.y-r.x));};
    auto inner=[](const S& v){for(size_t k=0;k+1<v.size();++k)if(isTermChar(v[k])&&isWS(v[k+1]))return true;return false;};
    auto count=[](const S& v,int& ko,int& words){ko=0;words=v.empty()?0:1;
        for(size_t k=0;k<v.size();++k){ko+=isHangulSyl(v[k]);if(isWS(v[k])&&k+1<v.size()&&!isWS(v[k+1]))++words;}};
    auto firstWord=[](const S& v){size_t e=0;while(e<v.size()&&!isWS(v[e]))++e;return v.substr(0,e);};
    auto lastWord=[](const S& v){size_t e=v.size();while(e&&!isWS(v[e-1]))--e;return v.substr(e);};
    auto special=[&](const S& v){
        return v.empty()||isHeading(v,widthOf(v))||isListItemStart(v)||isTableRow(v)||isFieldLine(v)||isDashFramed(v)||
               isSymbolLine(v)||continuation_repair::structural(v,series)||mixed_break::unitRow(v,series);
    };
    // 새 문장의 첫머리: 지시어·접속어, 주제·주어로 시작 ("그 편지는", "아이들이", "그러나")
    static const S adverbsI[]={U"깊숙이",U"같이",U"많이",U"높이",U"깨끗이",U"가까이",U"일일이",U"곰곰이",U"틈틈이",U"낱낱이",U"굳이",
        U"헛되이",U"반듯이",U"뚜렷이",U"따뜻이",U"꼼꼼이",U"길이",U"멀찍이",U"넉넉이",U"느긋이",U"나직이",U"지긋이",U"고이",U"번번이",
        U"샅샅이",U"겹겹이",U"줄줄이",U"똑같이",U"고스란히",U"수없이",U"끊임없이",U"하염없이",U"어김없이",U"여전히"};
    auto fresh=[&](const S& v){
        S w=firstWord(v);while(!w.empty()&&!isHangulSyl(w.back()))w.pop_back();
        if(w.empty())return false;
        if(repairOneOf(w,{U"그",U"이",U"저",U"그때",U"그러나",U"하지만",U"그리고",U"그런데",U"그래서",U"그러자",U"그러면",U"한편",U"그날",U"다음",U"이윽고"}))return true;
        // 주제어·주어(-은/-는/-이/-가)는 이름씨 뒤에만 붙음: 앞부분이 이름씨·대명사일 때만 새 문장의 첫머리
        // ("그 편지는", "아이들이"는 새 문장 / "젖은", "망설이다가", "깊숙이"는 이어지는 말)
        if(w.size()>=2&&S(U"은는이가").find(w.back())!=S::npos){
            for(const auto& a:adverbsI)if(w==a)return false;
            S base=w.substr(0,w.size()-1);
            if(base.size()>=2&&base.back()==U'들')base.pop_back();
            if(base.empty()||base.back()==U'다'||adnominalVerb(w))return false;
            return true;   // 사전에 없는 이름("미나는", "서윤은")도 새 문장의 첫머리로 봄
        }
        return false;
    };
    // 조사·꾸밈 꼴로 끝나 혼자 끝날 수 없는 낱말 ("편지를", "사람들은", "낡은", "가던", "갈")
    static const S cont=U"게서로를을이가은는의와과고며면도만께에한인된던할및든나랑";
    auto openWord=[&](const S& w){
        if(w.empty()||!isHangulSyl(w.back()))return false;
        if(repairOneOf(w,{U"난",U"넌",U"전",U"걘",U"얜",U"쟨",U"우린",U"너흰",U"저흰"}))return true;
        C c=w.back();
        if(cont.find(c)!=S::npos&&w.size()>=2)return true;
        return false;
    };
    // 문장 끝일 수 없는 줄 끝: 문장부호 없이 끝나도 "…했다" "…어요" 꼴이 아님
    auto unfinished=[&](const S& v){return endKind(v)==0&&!mixed_break::finished(v);};
    for(size_t i=0;i+1<rows.size();++i){
        const Row &X=rows[i],&Y=rows[i+1];
        int nl=0;for(size_t k=X.b;k<Y.a;++k)nl+=s[k]==U'\n';
        if(nl<1||nl>3)continue;
        if(!acrossBlank&&nl>1)continue;
        bool onlyWs=true;for(size_t k=X.b;k<Y.a;++k)if(!(isWS(s[k])||s[k]==U'\r'||s[k]==U'\n'))onlyWs=false;
        if(!onlyWs)continue;
        S xv=plain(X),yv=plain(Y);
        if(xv.empty()||yv.empty()||special(xv)||special(yv))continue;
        C xe=xv.back(),yf=yv.front();
        if(!isHangulSyl(xe)||!isHangulSyl(yf))continue;
        if(xv.find_first_of(U"\"“”「」『』")!=S::npos&&(std::count(xv.begin(),xv.end(),U'"')%2==1||xv.find_first_of(U"“「『")!=S::npos)&&
           xv.find_first_of(U"”」』")==S::npos)continue;   // 열린 대사 줄은 기존 대사 규칙에 맡김
        int xko,xw,yko,yw;count(xv,xko,xw);count(yv,yko,yw);
        S l=lastWord(xv),r=firstWord(yv);
        S lh=l;{size_t k=lh.size();while(k&&isHangulSyl(lh[k-1]))--k;lh=lh.substr(k);}
        S rh;{size_t k=0;while(k<r.size()&&isHangulSyl(r[k]))++k;rh=r.substr(0,k);}
        int sep=-1;
        // ① 낱말 중간 (붙여 이음)
        static const S conj[]={U"그러나",U"그리고",U"그리곤",U"그런데",U"그래서",U"그러자",U"그러면",U"그러니까",U"그렇지만",U"그래도",
            U"그러므로",U"그런데도",U"그러고는",U"그러다가",U"하지만",U"게다가",U"그러니",U"그렇게",U"그러더니",U"그랬더니"};
        bool conjCut=false;
        if(!lh.empty()&&!rh.empty()&&lh.size()==l.size())for(const auto& w:conj)if(lh+rh==w&&!repairIndependent(rh)&&!repairStandaloneShape(rh))conjCut=true;
        // 한두 글자만 남은 줄: 그 글자도, 다음 줄 첫 부분도 혼자 쓰는 낱말이 아니면 낱말 중간 ("가까 / 운", "움 / 직였거든요", "남 / 겨진")
        bool fragCut=xw==1&&lh.size()==l.size()&&lh.size()<=2&&!rh.empty()&&xv.size()==lh.size()&&
            !repairIndependent(lh)&&!repairStandaloneShape(lh)&&!repairIndependent(rh)&&!repairStandaloneShape(rh)&&!repairParticle(rh)&&
            !repairOneOf(lh,{U"난",U"넌",U"전",U"걘",U"얜",U"쟨",U"아",U"오",U"어",U"음",U"흠",U"응",U"네",U"예",U"자"})&&
            // 그 자체로 끝난 말("옮겨", "젖어", "가고", "보며", "사람은"): 어미·조사로 끝나면 조각이 아님
            S(U"어아여워와고게지서며면는은을를이가의도만에해져려러써겨쳐혀다요죠까네").find(lh.back())==S::npos;
        // 명사 + 하다·되다·시키다가 줄에서 갈림 ("다시 점검 / 한다", "정리 / 되었다")
        bool lightVerb=false;
        {
            static const S verbHeads[]={U"하다",U"하고",U"하게",U"하며",U"하면",U"하는",U"하여",U"하였",U"하던",U"하기",U"하니",U"하자",
                U"한다",U"했다",U"했고",U"했던",U"했으",U"했지",U"했을",U"했는",U"해서",U"해야",U"해도",U"해졌",U"해진",
                U"되다",U"되고",U"되어",U"되었",U"되는",U"되던",U"된다",U"됐다",U"됐고",U"됐던",U"시키",U"시켰",U"시킨"};
            bool head=false;for(const auto& h:verbHeads)if(repairStarts(rh,h))head=true;
            int jong=lh.empty()?0:int(lh.back()-0xAC00)%28;
            if(head&&lh.size()>=2&&lh.size()==l.size()&&jong!=4&&jong!=8&&
               S(U"어아여고게지서며면는은을를이가의도만에다요죠까네로와과랑께기음던").find(lh.back())==S::npos)lightVerb=true;
        }
        // 붙이면 사전에 있는 낱말 꼴이 되고 뒷조각은 혼자 쓰지 않는 말 ("가 / 운데"), 정해진 의존 낱말 "때 / 문에"
        bool shapeCut=!lh.empty()&&lh.size()==l.size()&&rh.size()>=2&&xko+yko>=8&&
            (repairWordShape(lh+rh)||repairLex(lh+rh))&&!repairWordShape(rh)&&!repairLex(rh)&&!adnominalVerb(rh)&&!clausePredicateWord(rh)&&
            !(lh.size()==1&&(repairIndependent(lh)||repairStandaloneShape(lh)))&&
            !repairIndependent(rh)&&!repairStandaloneShape(rh)&&!repairParticle(rh)&&
            !repairOneOf(lh,{U"수",U"것",U"줄",U"데",U"바",U"뿐",U"만",U"듯",U"척",U"체",U"채",U"적",U"지",U"리",U"터",U"양",U"법"})&&
            !(lh.size()>=2&&(repairIndependent(lh)||repairStandaloneShape(lh)));
        bool boundCut=lh.size()>=1&&lh.size()==l.size()&&lh.back()==U'때'&&
            (repairStarts(rh,U"문에")||repairStarts(rh,U"문이")||repairStarts(rh,U"문인")||repairStarts(rh,U"문일")||rh==U"문");
        // '-다' 뒤에 한 글자 어미가 떨어진 꼴: "살아간다 / 고", "있었다 / 는" (-다고, -다는, -다며, -다면, -다니, -다가)
        bool daCut=lh.size()>=2&&lh.size()==l.size()&&lh.back()==U'다'&&rh.size()==1&&r.size()==rh.size()&&
            repairOneOf(rh,{U"고",U"는",U"며",U"면",U"니",U"가"});
        if(conjCut||fragCut||lightVerb||shapeCut||boundCut||daCut||(!lh.empty()&&!rh.empty()&&lh.size()==l.size()&&xko+yko>=8&&cutWord(lh,rh)))sep=0;
        // 줄 끝에 한 글자만 남은 낱말("…오른편 선 / 반에"): 띄어 쓸지 붙일지 애매하므로 기존 판단에 맡김
        else if(lh.size()==1&&lh.size()==l.size()&&!openWord(l)){}
        // 앞 줄 끝말이 뒷말을 꾸미는 꼴(…의, …던, …한/된/할)이면 다음 줄이 '-는'으로 시작해도 새 문장이 아님 ("종이의 / 귀퉁이는")
        // 줄 안에서 새 문장이 시작됐다가 끊긴 줄("…내려놓았다. 우리는 시장 한가운데서 한참 동안"): 다음 줄이 그 문장을 이어받음
        else if(unfinished(xv)&&(!fresh(yv)||[&]{
                    size_t k=xv.size();while(k>1&&!(isTermChar(xv[k-2])&&isWS(xv[k-1])))--k;
                    if(k<=1)return false;
                    int tko,tw;count(xv.substr(k),tko,tw);
                    S w0=firstWord(yv);
                    return tw>=2&&!repairOneOf(w0,{U"그러나",U"하지만",U"그리고",U"그런데",U"그래서",U"그러자",U"그러면",U"한편",U"이윽고"});
                }()||(lh.size()>=2&&S(U"의던").find(lh.back())!=S::npos)||
                 (lh.size()>=2&&repairOneOf(lh.substr(lh.size()-1),{U"한",U"된",U"할",U"인"})&&!repairIndependent(lh)))){
            // 다음 줄이 문장을 마무리해야 함. 짧고 끝나지 않은 다음 줄(시 구절 "홀로 선 나무 한 그루")은 그 다음 줄로 넘겨 보지 않음
            bool done=endKind(yv)!=0||inner(yv)||(yko>=12&&i+2<rows.size()&&endKind(plain(rows[i+2]))!=0);
            // 앞 줄도 끝나지 않은 짧은 조각이면 끊긴 조각의 사슬 중간: 사슬 전체는 기존 판단에 맡김 ("소년은 / 언덕 / 위 정자에서 / 서둘러…")
            bool chainInside=false;
            if(i>0&&std::count(s.begin()+rows[i-1].b,s.begin()+X.a,U'\n')<=3){
                S wv=plain(rows[i-1]);int wko,ww;count(wv,wko,ww);
                if(!wv.empty()&&unfinished(wv)&&wko<12)chainInside=true;
            }
            if(chainInside){}
            else
            // ② 긴 서술 줄
            if(xko>=12&&xw>=3&&done){
                bool subject=false;
                for(size_t k=0;k+1<xv.size();++k){
                    if(!isHangulSyl(xv[k])||!(isWS(xv[k+1])))continue;
                    if(k==0||!isHangulSyl(xv[k-1]))continue;
                    C c=xv[k],p=xv[k-1];
                    if(c==U'는'&&S(U"하되있없않지오가보주받내").find(p)!=S::npos)continue;
                    if(c==U'은'||c==U'는'||c==U'이'||c==U'가'){subject=true;break;}
                }
                // 빈 줄 너머는 다음 줄도 서술(낱말 2개 이상)이어야 함 ("…교통 사고 / (빈 줄) / 있었다."는 따로 둠)
                // 문장부호 없이 문장이 끝났을 수 있는 말끝(…못했어, …거야, …했지)은 주어만으로는 잇지 않음
                static const S finals=U"다요죠까네어아야지래대걸데니나군라자오소냐마세해여음함임됨셈듯뿐것중랴";
                bool maybeEnd=!lh.empty()&&finals.find(lh.back())!=S::npos&&!(lh.back()==U'대'&&lh.size()>=2&&
                    !(int(lh[lh.size()-2]-0xAC00)%28==4||S(U"했었았겠는였").find(lh[lh.size()-2])!=S::npos));
                // "-어/-아"로 이어지는 꼴 뒤에 서술어가 옴 ("문밖으로 걸어 / 나갔다", "꺼내 / 들었다")
                bool serial=!lh.empty()&&S(U"어아여워와져겨쳐").find(lh.back())!=S::npos&&!rh.empty()&&(clausePredicateWord(rh)||(repairWordShape(rh)&2));
                if(nl>=2&&yw<2){}
                else if(inner(xv)||(nl<=2&&(openWord(l)||(subject&&!maybeEnd)||(serial&&nl==1))))sep=1;
            }
            // ③ 첫 낱말만 떨어진 줄
            else if(xw<=2&&xko<=6&&openWord(l)&&yko>=8&&yw>=3&&done){
                bool before=i==0||endKind(plain(rows[i-1]))!=0;
                if(before)sep=1;
            }
        }
        if(sep<0)continue;
        out.push_back({X.b,Y.a,sep?U" ":U"",true});
    }
    return out;
}

// Separate evidence pass for pure foreign documents. The established engine
// (including its Korean and mixed-script paths) is never modified by this.
static std::vector<mixed_break::Edit> foreignLineGaps(const S& s){
    using V=std::u32string_view;
    std::vector<mixed_break::Edit> out;
    auto han=[](C c){return (c>=0x3400&&c<=0x9fff)||(c>=0x20000&&c<=0x2fa1f);};
    auto kana=[](C c){return (c>=0x3040&&c<=0x30ff)||(c>=0x31f0&&c<=0x31ff)||(c>=0xff66&&c<=0xff9f);};
    auto east=[&](C c){return han(c)||kana(c);};
    auto latin=[](C c){return isAsciiAlpha(c);};
    size_t nh=0,nk=0,ne=0;
    for(C c:s){
        if(isHangul(c)||(c>=0xa960&&c<=0xa97f)||(c>=0xd7b0&&c<=0xd7ff))return out;
        nh+=han(c);nk+=kana(c);ne+=latin(c);
        // Other alphabetic scripts are not English.
        if((c>=0x370&&c<=0x1fff)||(c>=0x2c00&&c<=0x2dff))return out;
    }
    bool en=ne>=20&&nh+nk==0,ja=nk>=2&&nh+nk>ne,zh=nk==0&&nh>=8&&nh>ne;
    if(!en&&!ja&&!zh)return out;
    // English only: require evidence of the language, not just Latin letters.
    auto series=chapseries::detect(s);
    struct Row{size_t a,b;int letters,words;bool hard,closed;};
    std::vector<Row> rows;
    bool inQuote=false;C quoteEnd=0;
    int prose=0,english=0;
    auto ends=[](V t,std::initializer_list<V> xs){return continuation_repair::anyEnd(t,xs);};
    auto starts=[](V t,std::initializer_list<V> xs){return continuation_repair::anyStart(t,xs);};
    auto closed=[](V t){return continuation_repair::terminal(t);};
    auto englishWord=[](V t){return t==U"the"||t==U"and"||t==U"was"||t==U"were"||t==U"with"||t==U"that"||t==U"had"||t==U"of"||t==U"for"||t==U"he"||t==U"she"||t==U"they"||t==U"his"||t==U"her"||t==U"to"||t==U"in";};
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==S::npos)b=s.size();
        size_t x=a,y=b;while(x<y&&(s[x]==U' '||s[x]==U'\r'||s[x]==U'\t'))++x;
        while(y>x&&(s[y-1]==U' '||s[y-1]==U'\t'||s[y-1]==U'\r'))--y;
        if(x<y){
            V t(s.data()+x,y-x);S v(t);int letters=0,words=0;bool word=false,quotes=inQuote;
            for(size_t i=0;i<t.size();++i){
                C c=t[i];letters+=en?latin(c):east(c);
                if(latin(c)){
                    if(!word){++words;size_t j=i+1;while(j<t.size()&&latin(t[j]))++j;
                        S w(t.substr(i,j-i));for(C& k:w)if(k>=U'A'&&k<=U'Z')k+=32;
                        if(englishWord(w))++english;
                    }word=true;
                }else word=false;
                if(inQuote){if(c==quoteEnd){inQuote=false;quoteEnd=0;}quotes=true;}
                else if(c==U'"'||c==U'“'||c==U'「'||c==U'『'){inQuote=true;quoteEnd=c==U'“'?U'”':c==U'「'?U'」':c==U'『'?U'』':c;quotes=true;}
                else if(c==U'”'||c==U'」'||c==U'』')quotes=true;
            }
            bool hard=x!=a||quotes||v.size()>4096||
                t.find_first_of(U"|\t:：<>[]{}【】（）()※■◆●★")!=V::npos||
                continuation_repair::structural(t,series)||isHeading(v,widthOf(v))||isTableRow(v)||isFieldLine(v)||
                isListItemStart(v)||isDashFramed(v)||starts(t,{U"—",U"–",U"・",U"…",U"Chapter ",U"Part ",U"Prologue",U"Epilogue",U"Poem",U"Poetry",U"目录",U"目錄",U"序章",U"終章",U"终章",U"番外",U"後書き",U"あとがき",U"作者的话",U"作者的話"});
            bool done=closed(t);
            if(!hard&&done&&letters>=(en?16:8)&&(en?words>=4:true))++prose;
            rows.push_back({x,y,letters,words,hard,done});
        }
        a=b==s.size()?b:b+1;
    }
    if(prose<1||(en&&english<3))return out;
    auto gap=[&](size_t i){return std::count(s.begin()+rows[i-1].b,s.begin()+rows[i].a,U'\n');};
    auto span=[&](size_t i){return V(s.data()+rows[i].a,rows[i].b-rows[i].a);};
    auto onlyGap=[&](size_t a,size_t b){return std::all_of(s.begin()+a,s.begin()+b,[](C c){return c==U' '||c==U'\r'||c==U'\n';});};
    auto shift=[&](V t){return en?starts(t,{U"Meanwhile",U"The next day",U"That night",U"Days later",U"Elsewhere",U"At the same time"}):
        starts(t,{U"与此同时",U"與此同時",U"第二天",U"次日",U"那天晚上",U"几天后",U"幾天後",U"另一边",U"另一邊",U"一方",U"翌日",U"その夜",U"数日後",U"その頃",U"翌朝"});};
    auto wordEnd=[&](V t){size_t i=t.size();while(i&&latin(t[i-1]))--i;return t.substr(i);};
    auto wordStart=[&](V t){size_t i=0;while(i<t.size()&&latin(t[i]))++i;return t.substr(0,i);};
    for(size_t i=1;i<rows.size();++i){
        auto a=rows[i-1],b=rows[i];V x=span(i-1),y=span(i);
        const bool hyphen=en&&prose>=2&&a.letters>=6&&a.words>=2&&x.size()>=2&&
            x.back()==U'-'&&latin(x[x.size()-2]);
        if(a.hard||a.closed||(!hyphen&&(a.letters<(en?16:7)||(en&&a.words<4)))||gap(i)>2||
           !onlyGap(a.b,b.a)||shift(y))continue;
        // A displaced sentence punctuation row is not a title or a paragraph.
        if(!en&&east(x.back())&&y.size()<=3&&
            V(U"。！？").find(y.front())!=V::npos&&
            std::all_of(y.begin(),y.end(),[](C c){return isTermChar(c);}))
            {out.push_back({a.b,b.a,U"",true,false});continue;}
        if(b.hard||b.letters<(en?3:1))continue;
        bool fixed=false;
        if(!en&&a.letters>=18&&prose>=2){
            int near=0;
            for(size_t j=i>16?i-16:0;j+1<rows.size()&&j<i+16;++j){
                if(j==i-1||rows[j].hard||rows[j].closed||rows[j+1].hard||gap(j+1)>2)continue;
                if(rows[j].b-rows[j].a==a.b-a.a)++near;
            }
            fixed=near>=4;
        }
        // Allow a proved multi-row continuation only with nearby completed prose.
        if(!b.closed&&!fixed&&!(prose>=2&&i+1<rows.size()&&!rows[i+1].hard&&rows[i+1].closed&&gap(i+1)<=2))continue;
        bool join=false,space=en;
        if(en){
            if(y.front()<U'a'||y.front()>U'z')continue;
            V l=wordEnd(x),r=wordStart(y);
            if(x.back()==U'-'&&x.size()>=2&&latin(x[x.size()-2])){join=true;space=false;}
            else if(x.back()==U','||continuation_repair::anyEnd(x,{U" and",U" or",U" but"})||
                l==U"the"||l==U"a"||l==U"an"||l==U"of"||l==U"to"||l==U"from"||l==U"with"||l==U"for"||l==U"by"||l==U"at"||l==U"in"||l==U"on"||l==U"under"||l==U"through"||l==U"between"||
                (prose>=2&&(r==U"when"||r==U"while"||r==U"because"||r==U"although"||r==U"which"||r==U"that")))join=true;
            // A split English word needs independently repeated intact evidence.
            if(!join&&l.size()>=3&&r.size()>=2&&l.size()+r.size()<=25){
                S both(l);both+=r;S apart(l);apart+=U' ';apart+=r;
                size_t lo=a.a>4096?a.a-4096:0,hi=std::min(s.size(),b.b+4096);
                V neighborhood(s.data()+lo,hi-lo);size_t p=0;int hits=0;
                while((p=neighborhood.find(both,p))!=V::npos){
                    size_t e=p+both.size();
                    if((p==0||!latin(neighborhood[p-1]))&&(e==neighborhood.size()||!latin(neighborhood[e])))++hits;
                    p=e;if(hits>=2)break;
                }
                if(hits>=2&&neighborhood.find(apart)==V::npos){join=true;space=false;}
            }
        }else{
            if(!east(y.front())||(!east(x.back())&&x.back()!=U'，'&&x.back()!=U'、'))continue;
            if(x.back()==U'，'||x.back()==U'、')join=true;
            else if(zh)join=ends(x,{U"的",U"地",U"得",U"把",U"被",U"等待",U"寻找",U"尋找",U"拿起",U"取出",U"望着",U"望著",U"看见",U"看見",U"打开",U"打開",U"为了",U"為了",U"由于",U"由於"});
            else {
                join=ends(x,{U"を",U"の",U"に",U"へ",U"と",U"で",U"が",U"ながら",U"ので",U"けれど",U"けど",U"て",U"から"});
                if(!join&&kana(x.back())&&ends(x,{U"い",U"し",U"っ",U"ん",U"き",U"ぎ",U"び",U"み",U"り",U"まし"})&&
                   (y==U"た。"||y==U"た！"||y==U"た？"||y==U"だ。"))join=true;
            }
            join|=fixed;
        }
        if(join)out.push_back({a.b,b.a,space?U" ":U"",true,false});
    }
    return out;
}

// Mixed-language documents need local language context, not a document-wide
// Hangul veto. Preserve the established pure-language path verbatim; only
// examine contiguous, single-script foreign rows in a mixed Korean document.
// Never let a candidate cross a Korean/mixed-script row or a script change.
static std::vector<mixed_break::Edit> documentForeignLineGaps(const S& s){
    bool hasKo=false;
    for(C c:s)if(isHangul(c)||(c>=0xa960&&c<=0xa97c)||(c>=0xd7b0&&c<=0xd7ff)){hasKo=true;break;}
    if(!hasKo)return foreignLineGaps(s);
    std::vector<mixed_break::Edit> out;
    size_t start=0,end=0;int family=0,rows=0;
    auto flush=[&](){
        if(rows>=2&&end>start){
            auto local=foreignLineGaps(s.substr(start,end-start));
            for(auto& g:local){g.a+=start;g.b+=start;out.push_back(std::move(g));}
        }
        family=rows=0;
    };
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==S::npos)b=s.size();
        int latin=0,east=0;bool ko=false,other=false,nonblank=false;
        for(size_t i=a;i<b;++i){
            C c=s[i];
            if(!isWS(c)&&c!=U'\r'&&!isInvisible(c))nonblank=true;
            if(isHangul(c)||(c>=0xa960&&c<=0xa97c)||(c>=0xd7b0&&c<=0xd7ff))ko=true;
            else if(isAsciiAlpha(c))++latin;
            else if((c>=0x3400&&c<=0x9fff)||(c>=0x20000&&c<=0x2fa1f)||(c>=0x3040&&c<=0x30ff)||(c>=0x31f0&&c<=0x31ff)||(c>=0xff66&&c<=0xff9f))++east;
            else if((c>=0x370&&c<=0x1fff)||(c>=0x2c00&&c<=0x2dff))other=true;
        }
        if(nonblank){
            int lang=!ko&&!other?(latin&&!east?1:east&&!latin?2:0):0;
            if(!lang||lang!=family)flush();
            if(lang){if(!rows){start=a;family=lang;}end=b;++rows;}
        }
        a=b==s.size()?b:b+1;
    }
    flush();return out;
}

// Recognize a complete auxiliary word, independent of its final punctuation.
static bool shortProgressiveAuxiliary(const S& row){
    if(row.empty()||row.size()>18||row.front()!=U'있')return false;
    size_t e=0;
    while(e<row.size()&&isHangulSyl(row[e]))++e;
    // No trailing text or opening/closing quote is accepted.
    for(size_t i=e;i<row.size();++i)
        if(std::u32string_view(U".!?…⋯,。！？").find(row[i])==S::npos)return false;
    return repairOneOf(row.substr(0,e),{
        U"있다",U"있었다",U"있어",U"있었어",U"있고",U"있었고",
        U"있나",U"있었나",U"있니",U"있었니",U"있냐",U"있었냐",
        U"있지",U"있었지",U"있죠",U"있었죠",U"있어요",U"있었어요",
        U"있습니다",U"있었습니다",U"있습니까",U"있었습니까",
        U"있는데",U"있었는데",U"있으며",U"있었으며",U"있지만",U"있었지만",
        U"있다가",U"있었다가",U"있으니",U"있었으니",U"있으면",U"있었으면",
        U"있겠다",U"있겠지",U"있겠어",U"있을까",U"있었을까",
        U"있더라",U"있었더라",U"있네",U"있었네",U"있군",U"있었군"});
}
// A short continuation is not a vocabulary exception. Analyze the stem and
// inflection using the existing lexicon and grammatical ending inventory.
// The small monosyllabic inventory is already used to protect independent
// words; closed-class auxiliary stems supplement it only here.
static bool clauseVerbStem(const S& stem){
    return memoWord(6,stem,[&](){
    auto known=[](const S& r){
        return repairVerbStem(r)||(r.size()==1&&((repairStandaloneShape(r+U"었다")&&!(repairWordShape(r+U"었다")&1))||
            repairOneOf(r,{U"있",U"없",U"싶",U"않",U"말",U"지"})));
    };
    if(stem.empty())return false;
    if(known(stem))return true;
    C c=stem.back();
    if(!isHangulSyl(c))return false;
    int j=(c-0xAC00)%28,v=((c-0xAC00)/28)%21;
    if(j!=0&&j!=20)return false;
    S r=stem;r.back()=c-j;
    if(j&&known(r))return true;
    // Reconstruct vowel contraction only when the resulting stem is known.
    for(auto pair:{std::pair<int,int>{9,8},{14,13},{6,20},{10,11},{4,18},{0,18}}){
        if(v!=pair.first)continue;
        r.back()=c-j+(pair.second-v)*28;
        if(known(r))return true;
    }
    if(v==1&&((c-0xAC00)/588)==18){r.back()=c-j-28;if(known(r))return true;} // 하여 → 해
    if(stem.size()>=2&&(c-j==U'라'||c-j==U'러')){
        r=stem;
        if((r[r.size()-2]-0xAC00)%28==8){
            r[r.size()-2]-=8;r.back()=U'르';if(known(r))return true;
        }
    }
    return false;

    });
}
static bool clausePredicateTail(const S& tail){
    return memoWord(7,tail,[&](){
    if(tail.empty())return false;
    if(repairVerbTail(tail)||repairOneOf(tail,{U"나",U"냐",U"니",U"네",U"군",U"더라",U"더군",U"던가",U"나요",U"을까",U"을",U"은"}))return true;
    for(const C* tense:{U"았",U"었",U"였",U"겠"})
        if(repairStarts(tail,tense)&&tail.size()>1){
            S rest=tail.substr(1);
            if(repairVerbTail(rest)||repairOneOf(rest,{U"나",U"냐",U"니",U"네",U"군",U"더라",U"더군",U"던가",U"나요"}))return true;
        }
    return false;

    });
}
static bool clausePredicateWord(const S& word){
    return memoWord(8,word,[&](){
    if(word.size()<2||word.size()>10)return false;
    if(repairWordShape(word)==2)return true;
    // Nominal homographs may be independent headings or fragments.
    if((repairWordShape(word)&1)||(repairLex(word)&1))return false;
    for(size_t k=1;k<word.size();++k){
        if(!clausePredicateTail(word.substr(k)))continue;
        S stem=word.substr(0,k);
        if(clauseVerbStem(stem))return true;
    }
    return false;

    });
}
static bool markedFinitePredicate(const S& w){
    if(w.size()<2||w.size()>10||(repairLex(w)&1)||(repairWordShape(w)&1))return false;
    for(size_t k=1;k<w.size();++k){
        if(!clausePredicateTail(w.substr(k)))continue;
        C c=w[k-1];
        if((c-0xAC00)%28==20||c==U'았'||c==U'었'||c==U'였'||c==U'겠')return true;
        if(continuation_repair::anyStart(w.substr(k),{U"았다",U"었다",U"였다",U"았고",U"었고",U"였고",U"겠습니다"}))return true;
    }
    return false;
}
// Accept a short first predicate ending in punctuation, even when the
// same physical row continues with a new sentence. Never consume that sentence.
static S shortClauseHead(const S& row){
    size_t n=0;while(n<row.size()&&isHangulSyl(row[n]))++n;
    if(n<1||n>10)return {};
    size_t k=n;
    while(k<row.size()&&std::u32string_view(U".!?…⋯,。！？").find(row[k])!=S::npos)++k;
    if(k==row.size()||(k>n&&continuation_repair::terminal(row.substr(0,k))&&row[k]==U' '))
        return row.substr(0,k);
    return {};
}
static bool clauseObjectWord(const S& w){
    if(w.size()<2)return false;
    if(w.back()!=U'을'&&w.back()!=U'를')return false;
    int j=(w[w.size()-2]-0xAC00)%28;
    // Do not confuse the adnominal verb ending -을 with an object particle.
    S root=w.substr(0,w.size()-1);
    return (w.back()==U'을')==(j!=0)&&((repairLex(root)&1)||!clauseVerbStem(root));
}
static bool shortClauseContinuation(const S& left,const S& w,const S& row){
    const S right=repairFirst(row);
    if(right.empty())return false;
    // A lone adnominal/nominalized phrase can be a genuine heading or list
    // entry. Without a complete predicate, retain the existing boundary.
    const C last=right.back();
    const int jong=(last-0xAC00)%28;
    if(continuation_repair::anyEnd(right,{U"는",U"은",U"을",U"던",U"기"})||
       ((jong==4||jong==8||jong==16)&&last!=U'군'))return false;
    const bool lexical=clausePredicateWord(right);
    if(w.empty()||w.size()>10||(!lexical&&!markedFinitePredicate(right)))return false;
    const bool nominal=(repairWordShape(w)&1)||(repairLex(w)&1);
    const bool terminal=continuation_repair::terminal(row);
    const bool compound=clausePredicateWord(w+right);
    // A full object or nominal case/degree phrase needs a following predicate.
    if(terminal&&clauseObjectWord(w))return true;
    if(terminal&&lexical){
        for(const C* suffix:{U"과도",U"와도",U"에도",U"으로도",U"보다도",U"처럼",U"만큼"}){
            S e=suffix;
            if(w.size()>e.size()&&continuation_repair::ends(w,e)&&(repairLex(w.substr(0,w.size()-e.size()))&1))return true;
        }
    }
    // Context: an object or another non-final predicate may precede adverbs.
    bool object=false,previousConnective=false;
    size_t end=left.size()-w.size();
    for(int i=0;i<4&&end;++i){
        while(end&&left[end-1]==U' ')--end;
        size_t begin=end;while(begin&&isHangulSyl(left[begin-1]))--begin;
        if(begin==end)break;
        S token=left.substr(begin,end-begin);
        if(clauseObjectWord(token))object=true;
        if(token.size()>=2&&continuation_repair::anyEnd(token,{U"고",U"며",U"면서",U"아서",U"어서",U"여서",U"하여"})&&
           (repairWordShape(token)&2))previousConnective=true;
        end=begin;
    }
    bool connective=false;
    if(!nominal||object){
        for(const C* ending:{U"고",U"지",U"며",U"면서",U"려고",U"으려고",U"도록",U"다가",U"아서",U"어서",U"여서",U"게",U"기"}){
            S e=ending;
            if(w.size()>e.size()&&continuation_repair::ends(w,e)&&
               clauseVerbStem(w.substr(0,w.size()-e.size()))){connective=true;break;}
        }
    }
    if(connective)return true;
    if(!lexical)return false;
    // Nominalized predicates and comparison particles may be attached to
    // an inflected form rather than appear as separate dictionary tokens.
    if(terminal&&!nominal&&w.size()>2&&continuation_repair::ends(w,U"듯")&&
       (adnominalVerb(w.substr(0,w.size()-1))||(repairWordShape(w.substr(0,w.size()-1))&2)))return true;
    // -아/-어 is ambiguous without punctuation; a lexical compound or
    // a clear serial-predicate context must corroborate the connection.
    const C c=w.back();
    const int v=(int(c-0xAC00)/28)%21,j=int(c-0xAC00)%28;
    const bool direct=c==U'아'||c==U'어'||c==U'여';
    const bool contracted=j==0&&(v==0||v==1||v==4||v==6||v==9||v==10||v==14);
    if(!direct&&!contracted)return false;
    if(compound&&w.size()>=2)return true;
    if(!terminal||(!object&&!previousConnective)||(w.size()==1&&!previousConnective))return false;
    const S root=w.substr(0,w.size()-1);
    return direct?(clauseVerbStem(root)||(!nominal&&!repairIndependent(w)&&root.size()==1)):
                  (!nominal&&clauseVerbStem(w));
}
// Word-internal tears use a distinct no-space rule. A known combined word
// alone is insufficient if both halves are independently valid predicates.
static bool shortClauseWordCut(const S& w,const S& row){
    const S right=repairFirst(row);
    if(w.empty()||right.empty()||w.size()+right.size()>12||protectedModifierNominal(w,right))return false;
    if(!continuation_repair::terminal(row)||clausePredicateWord(right))return false;
    const S combined=w+right;
    if(clausePredicateWord(combined)&&!(repairWordShape(w)&1)&&!(repairLex(w)&1))return true;
    // A nominal stem followed by a copula can straddle a physical boundary.
    // Require the dictionary noun itself to cross the boundary.
    if(w.size()==1){
        for(size_t k=w.size()+1;k<combined.size();++k){
            if(!(repairLex(combined.substr(0,k))&1))continue;
            S tail=combined.substr(k);
            if(tail==U"이다"||tail==U"였다"||
               (repairStarts(tail,U"이")&&clausePredicateTail(tail.substr(1))))return true;
        }
    }
    return false;
}
// Automatic blank-line mode only: a short inflected predicate can occupy
// a whole row. Keep the established evidence and add morphological proof.
// Return exact mapped boundaries so paragraph/scene classification is untouched.
static std::vector<mixed_break::Edit> shortProgressiveGaps(const S& s){
    std::vector<mixed_break::Edit> out;
    size_t pa=0,pb=0,prevPad=0; bool have=false;
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==S::npos)b=s.size();
        size_t x=a,y=b;
        while(x<y&&(s[x]==U' '||s[x]==U'\t'))++x;
        while(y>x&&(s[y-1]==U' '||s[y-1]==U'\t'||s[y-1]==U'\r'))--y;
        if(x<y){
            if(have&&
               std::count(s.begin()+pb,s.begin()+x,U'\n')<=2&&
               std::all_of(s.begin()+pb,s.begin()+x,[](C c){return c==U' '||c==U'\t'||c==U'\r'||c==U'\n';})){
                S left=s.substr(pa,pb-pa),w=repairLast(left);
                int ko=0,sp=0;for(C c:left){ko+=isHangulSyl(c);sp+=c==U' ';}
                // Require prose and an independently recognized inflected verb,
                // not a noun ending in 고 (사고, 창고, 광고, etc.).
                const S right=shortClauseHead(s.substr(x,y-x));
                // A tense-marked syllable cannot finish a Korean word. Even
                // irregular indentation or trailing padding is not a space
                // when a compatible bound continuation starts the next row.
                const S head=repairFirst(s.substr(x,y-x));
                const bool orthographic=!w.empty()&&w.back()!=U'있'&&
                    (int(w.back()-0xac00)%28==20)&&!head.empty()&&
                    repairOneOf(head,{U"다",U"고",U"지만",U"으며",U"으면",U"던",U"기",U"기에",U"는데",U"다며",U"다고"});
                const bool ordinary=prevPad<=1&&x-a<=1&&
                    std::count(s.begin()+pb,s.begin()+x,U'\n')==2;
                const bool oldRule=(right.size()==y-x)&&shortProgressiveAuxiliary(right)&&w.size()>=3&&w.back()==U'고'&&repairWordShape(w)==2&&(repairLex(w)&1)==0;
                const bool joinSpace=ordinary&&(oldRule||shortClauseContinuation(left,w,right));
                const bool joinWord=!joinSpace&&(orthographic||(ordinary&&shortClauseWordCut(w,right)));
                if(ko>=12&&sp>=3&&(joinSpace||joinWord)&&left.find_first_of(U"\"'“”‘’「」『』[]{}【】()|:：<>\t")==S::npos&&
                   !isHeading(left,widthOf(left))&&!isTableRow(left)&&!isFieldLine(left)&&
                   !isListItemStart(left)&&!isDashFramed(left))
                    out.push_back({pb,x,joinSpace?U" ":U"",true,!orthographic});
            }
            have=true;prevPad=x-a;pa=x;pb=y;
        }
        a=b==s.size()?b:b+1;
    }
    if(!out.empty()){
        auto series=chapseries::detect(s);
        out.erase(std::remove_if(out.begin(),out.end(),[&](const auto& g){
            size_t a=s.rfind(U'\n',g.a-1);a=a==S::npos?0:a+1;
            S left=s.substr(a,g.a-a);while(!left.empty()&&left.front()==U' ')left.erase(0,1);
            return continuation_repair::structural(left,series);
        }),out.end());
    }
    return out;
}

std::vector<TidyJoin> TidyClauseBreaks(const std::u32string& s){
    std::vector<TidyJoin> out;
    for(const auto& g:lonelyClauseBreaks(s,true))
        if(std::all_of(s.begin()+g.a,s.begin()+g.b,[](C c){return c==U' '||c==U'\t'||c==U'\r'||c==U'\n';}))out.push_back({g.a,g.b,!g.sep.empty()});
    return out;
}
// Evidence-only API. Both engines consume the same exact physical candidates;
// presentation and paragraph policy are independent of this detector.
static std::vector<mixed_break::Edit> exactPhysicalGaps(const S& s){
    auto physical=paddedProseBreaks(s,true);
    physical.erase(std::remove_if(physical.begin(),physical.end(),[&](const auto& e){
        return !e.exact||!std::all_of(s.begin()+e.a,s.begin()+e.b,[](C c){
            return c==U' '||c==U'\t'||c==U'\r'||c==U'\n';
        });
    }),physical.end());
    return physical;
}
static std::vector<TidyJoin> exportGaps(const std::vector<mixed_break::Edit>& edits){
    std::vector<TidyJoin> out;out.reserve(edits.size());
    for(const auto& e:edits)out.push_back({e.a,e.b,!e.sep.empty(),e.breakOnly});
    return out;
}
TidyBoundaryEvidence TidyCollectBoundaryEvidence(const std::u32string& s){
    TidyBoundaryEvidence result;
    auto g=documentForeignLineGaps(s);
    auto ko=shortProgressiveGaps(s);
    g.insert(g.end(),ko.begin(),ko.end());
    auto witnesses=documentWitnessBreaks(s);
    g.insert(g.end(),witnesses.begin(),witnesses.end());
    auto character=exactCharacterWrap(s);
    auto physical=std::move(character.edges);
    if(!character.whole){
        auto regional=exactPhysicalGaps(s);
        physical.insert(physical.end(),regional.begin(),regional.end());
        std::stable_sort(physical.begin(),physical.end(),[](const auto& a,const auto& b){return a.a<b.a;});
        physical.erase(std::unique(physical.begin(),physical.end(),[](const auto& a,const auto& b){return a.a==b.a;}),physical.end());
    }
    result.physical=exportGaps(physical);
    g.insert(g.end(),physical.begin(),physical.end());
    std::stable_sort(g.begin(),g.end(),[](const auto& a,const auto& b){return a.a<b.a;});
    result.additional=exportGaps(g);
    return result;
}
std::vector<TidyJoin> TidyAdditionalGaps(const std::u32string& s){
    return TidyCollectBoundaryEvidence(s).additional;
}

size_t TidyMixedBreaks(const std::u32string& s){return mixedBreaks(s).size()+mixed_break::characterRuns(s).size();}
// Each input-stage edit is expressed in its current text coordinates.
// Compose the source map exactly once for the whole non-overlapping edit set.
// Invisible characters can be retained by the replacement, never synthesized.
using BoundaryEdit=mixed_break::Edit;
using BoundaryEdits=std::vector<BoundaryEdit>;
struct MappedBoundaryText {
    const S& original;
    S text;
    std::vector<int> map;
    bool joined=false;
    const S& current() const {return map.empty()?original:text;}
    void apply(const BoundaryEdits& edits){
        if(edits.empty())return;
        const S& src=current();
        S next;std::vector<int> positions;size_t at=0;
        next.reserve(src.size());positions.reserve(src.size());
        auto put=[&](C c,size_t i){next+=c;positions.push_back(map.empty()?int(i):map[i]);};
        auto copy=[&](size_t end){for(;at<end;++at)put(src[at],at);};
        for(const auto& e:edits){
            if(e.a<at||e.b<=e.a||e.b>src.size())continue;
            // No non-whitespace text is removed except an explicitly retained
            // invisible glyph; verify that the detector has supplied them in order.
            size_t q=0;bool valid=true;
            for(size_t i=e.a;i<e.b;++i)if(!isWS(src[i])&&src[i]!=U'\r'&&src[i]!=U'\n'){
                while(q<e.sep.size()&&isWS(e.sep[q]))++q;
                if(q==e.sep.size()||e.sep[q++]!=src[i]){valid=false;break;}
            }
            while(q<e.sep.size()&&isWS(e.sep[q]))++q;
            if(!valid||q!=e.sep.size())continue;
            copy(e.a);size_t k=e.a;
            for(C c:e.sep){
                if(c!=U' ')while(k<e.b&&src[k]!=c)++k;
                put(c,k<e.b?k:e.a);if(c!=U' ')++k;
            }
            at=e.b;joined=true;
        }
        if(!joined&&map.empty())return;
        copy(src.size());text.swap(next);map.swap(positions);
    }
};
static BoundaryEdits deletionEdges(const std::vector<continuation_repair::Gap>& gaps,const S& sep=U""){
    BoundaryEdits out;out.reserve(gaps.size());
    for(auto g:gaps)out.push_back({g.a,g.b,sep});
    return out;
}
// The separate reference evaluation supplies only original-coordinate
// edge evidence; it cannot invoke this policy planner again.
// Raw-source geometry is mode-independent. Reference and selected
// renderers in one repair pass reuse exact detector results, in the
// same source coordinates. Changed source text gets a new cache.
struct RenderEvidence {
    std::optional<CharacterWrapPlan> character;
    std::array<std::optional<BoundaryEdits>,2> physical;
    std::optional<BoundaryEdits> witnesses,structures,eastChains,lonely,progressive,foreign,local,irregular,bridges;
    std::optional<std::vector<continuation_repair::Gap>> grammatical;
    std::optional<std::vector<continuation_repair::CharEdge>> charSentence;
};
template<class T,class F> const T& evidenceValue(std::optional<T>& slot,F compute){
    if(!slot)slot.emplace(compute());return *slot;
}
// 태그 줄과 앞뒤 줄 사이의 자리 (끊긴 태그 값끼리 이어지는 곳은 뺌)
static std::vector<std::pair<size_t,size_t>> tagGaps(const S& s){
    std::vector<std::pair<size_t,size_t>> r;
    if(s.find(U'#')==S::npos&&s.find(0xFF03)==S::npos&&s.find(U"태그")==S::npos&&s.find(U"키워드")==S::npos&&s.find_first_of(U"タキ标標关關")==S::npos&&
       s.find(U"ag")==S::npos&&s.find(U"AG")==S::npos&&s.find(U"ey")==S::npos&&s.find(U"EY")==S::npos)return r;
    size_t pe=0;S pv;bool pt=false,have=false;int blanks=0;
    for(size_t a=0;a<s.size();){
        size_t n=s.find(U'\n',a);if(n==S::npos)n=s.size();
        size_t x=a,y=n;auto gap=[&](size_t i){return isWS(s[i])||s[i]==U'\r'||isInvisible(s[i]);};
        while(x<y&&gap(x))++x;while(y>x&&gap(y-1))--y;
        if(x==y)++blanks;
        else{
            S v=visText(std::u32string_view(s).substr(x,y-x));
            const bool t=isTagLine(v),more=!t&&pt&&!blanks&&isTagMore(pv,v);
            if(have&&!more&&(t||pt))r.push_back({pe,x});
            pe=y;pt=t||more;pv=std::move(v);have=true;blanks=0;
        }
        a=n==s.size()?n:n+1;
    }
    return r;
}
static S renderBoundaryPlan(const S& inRaw,const TidyOptions& opt,TidyReport* rep,std::vector<int>* outMap,const BoundaryEdits& referenceEdges,RenderEvidence* shared=nullptr) {
    if(opt.joinMode!=0||opt.spaceMode!=0||!opt.collapseSp||
       !opt.deleteLines.empty()||!opt.regexDeleteLines.empty())
        return TidyProcessBase(inRaw,opt,rep,outMap);
    RenderEvidence local;auto& ev=shared?*shared:local;
    const bool establishedSource=opt.splitMode==1&&sourceLayoutProfile(inRaw).established();
    MappedBoundaryText input{inRaw};
    auto& perm=input.map;auto& fixed=input.text;fixed=fixDetachedWrappers(inRaw,perm);
    // Explicit blank-line preservation and manual spacing modes keep their existing meaning.

    // Collect physical evidence before any formatting pass changes the row widths.
    // Unlike paragraph formatting, the evidence is common to every output style.
    // The blank/scene options are inactive in original-paragraph mode.
    const bool autoLayout=opt.blankMode==0||opt.splitMode==2;
    const auto& character=evidenceValue(ev.character,[&]{return exactCharacterWrap(inRaw);});
    auto characterWrap=character.edges;
    if(!perm.empty()){
        std::vector<mixed_break::Edit> translated;
        for(auto e:characterWrap){
            auto a=std::lower_bound(perm.begin(),perm.end(),int(e.a));
            auto b=std::lower_bound(a,perm.end(),int(e.b));
            if(a==perm.begin()||b==perm.end()||*(a-1)!=int(e.a-1)||*b!=int(e.b))continue;
            e.a=size_t(a-perm.begin());e.b=size_t(b-perm.begin());
            if(e.a<e.b)translated.push_back(std::move(e));
        }
        input.apply(translated);
    }else input.apply(characterWrap);
    const bool preservePhysical=opt.splitMode==2||opt.blankMode!=0;
    auto physical=!character.whole?evidenceValue(ev.physical[preservePhysical],[&]{return paddedProseBreaks(inRaw,preservePhysical);}):std::vector<mixed_break::Edit>{};
    // Exact codepoint slicing owns these original edges, even when a
    // different physical layout is inferred in another part of the file.
    physical.erase(std::remove_if(physical.begin(),physical.end(),[&](const auto& e){
        auto it=std::lower_bound(characterWrap.begin(),characterWrap.end(),e.a,[](const auto& x,size_t a){return x.a<a;});
        return it!=characterWrap.end()&&it->a==e.a;
    }),physical.end());
    auto layout=autoLayout?std::move(physical):std::vector<mixed_break::Edit>{};
    auto orderEdges=[](auto& edges,bool exactFirst=false){
        std::stable_sort(edges.begin(),edges.end(),[&](const auto& a,const auto& b){
            return a.a!=b.a?a.a<b.a:exactFirst&&a.exact>b.exact;
        });
        edges.erase(std::unique(edges.begin(),edges.end(),[](const auto& a,const auto& b){return a.a==b.a;}),edges.end());
    };
    std::vector<mixed_break::Edit> physicalFinal;
    auto deferSpaces=[&](auto& edges){
        for(auto& e:edges)if(e.exact&&e.breakOnly&&!e.sep.empty()&&e.sep.front()==U' '){
            physicalFinal.push_back(e);e.exact=false;e.breakOnly=false;
        }
    };
    deferSpaces(layout);
    if(opt.splitMode!=2)layout.erase(std::remove_if(layout.begin(),layout.end(),[](const auto& e){return !e.exact&&!e.sep.empty()&&e.sep.front()==U' ';}),layout.end());
    // Irregular-width documents may still contain repeated one-space padding.
    // Consult the existing mixed-break detector in its evidence-only mode;
    // only its independently proved Hangul word-internal joins are candidates.
    if(autoLayout&&layout.empty()&&inRaw.find(U"\n ")!=S::npos){
        auto irregular=evidenceValue(ev.irregular,[&]{return mixedBreaks(inRaw,true);});
        for(auto& e:irregular){
            if(!e.a||e.b>=inRaw.size()||(!e.sep.empty()&&e.sep.front()==U' ')||
               !isHangulSyl(inRaw[e.a-1])||!isHangulSyl(inRaw[e.b]))continue;
            int nl=0,spaces=0;bool after=false,safe=true;
            for(size_t k=e.a;k<e.b;++k){
                if(inRaw[k]==U'\n'){++nl;after=true;}
                else if(inRaw[k]==U' '){++spaces;safe&=after;}
                else if(inRaw[k]!=U'\r'&&!isInvisible(inRaw[k]))safe=false;
            }
            if(safe&&spaces==1&&nl>=1&&nl<=2)layout.push_back(std::move(e));
        }
    }
    if(opt.splitMode==2){
        // Existing grammatical continuation evidence is independent of output
        // formatting too. Never consume a wider (possible scene) gap, and
        // only bridge genuinely empty lines, not deliberate single line breaks.
        const auto& gaps=evidenceValue(ev.grammatical,[&]{return continuation_repair::find(inRaw,false);});
        for(const auto& g:gaps)if(std::count(inRaw.begin()+g.a,inRaw.begin()+g.b,U'\n')==2)
            layout.push_back({g.a,g.b,U" "});
        // Stable sort: when both detectors agree on the boundary, the physical
        // layout/word evidence (inserted first) decides the separator.
        orderEdges(layout);
    }
    // Intact repeated context is independent of the paragraph output style.
    // Explicit blank policies still protect wider scene gaps.
    auto witnesses=evidenceValue(ev.witnesses,[&]{return documentWitnessBreaks(inRaw);});
    for(auto& e:witnesses)if(autoLayout||std::count(inRaw.begin()+e.a,inRaw.begin()+e.b,U'\n')<=2)
        layout.push_back(std::move(e));
    if(!witnesses.empty())orderEdges(layout,true);
    if(autoLayout){
        const auto& structures=evidenceValue(ev.structures,[&]{return structuredFragmentEdges(inRaw);});
        layout.insert(layout.end(),structures.begin(),structures.end());
        const auto& eastChains=evidenceValue(ev.eastChains,[&]{return shortEastChains(inRaw);});
        layout.insert(layout.end(),eastChains.begin(),eastChains.end());
        for(auto e:evidenceValue(ev.charSentence,[&]{return continuation_repair::characterSentenceEdges(inRaw);})){
            // A sentence-splitting mode must not erase a genuine sentence
            // boundary just because every glyph was originally on its own row.
            if(opt.splitMode!=2&&isTermChar(inRaw[e.a-1])&&!isCloseQuote(inRaw[e.b])&&!isCloseBracket(inRaw[e.b]))continue;
            layout.push_back({e.a,e.b,e.space?U" ":U"",true});
        }
        orderEdges(layout,true);
    }
    // Only the explicit "blank line = paragraph" option. Keep its paragraph
    // classifier untouched; repair a mapped boundary solely when independent
    // physical wrapping and lexical/grammatical evidence agree.
    if(opt.blankMode==1&&opt.splitMode!=2){
        deferSpaces(physical);
        if(!physical.empty()){
            auto syntax=continuation_repair::find(inRaw,true);
            std::sort(syntax.begin(),syntax.end(),[](const auto& a,const auto& b){return a.a<b.a;});
            for(auto e:physical){
                if(!e.a||e.b>=inRaw.size()||isTermChar(inRaw[e.a-1]))continue;
                int nl=int(std::count(inRaw.begin()+e.a,inRaw.begin()+e.b,U'\n'));
                if(nl<1||nl>2)continue;
                bool space=!e.sep.empty()&&e.sep.front()==U' ';
                if(space&&!e.exact){
                    auto it=std::lower_bound(syntax.begin(),syntax.end(),e.a,
                        [](const auto& a,size_t p){return a.a<p;});
                    if(it==syntax.end()||it->a!=e.a||it->b!=e.b)continue;
                }
                e.exact=true;layout.push_back(std::move(e));
            }
        }
        orderEdges(layout);
    }
    // Ignoring a single blank is an output policy, not evidence of a
    // word boundary. Reuse only the independently witnessed physical cuts.
    if(opt.blankMode==2&&opt.splitMode!=2){
        deferSpaces(physical);
        for(auto& e:physical)if(e.exact)layout.push_back(std::move(e));
    }
    if(!referenceEdges.empty()){
        layout.insert(layout.end(),referenceEdges.begin(),referenceEdges.end());
        orderEdges(layout);
    }
    {   // 빈 줄·공백 줄을 사이에 두고 끊긴 조각 (v2.8.3): 모든 정리 방식에 같은 근거. 기존 판단이 있는 자리는 기존 판단이 우선
        const auto& bridges=evidenceValue(ev.bridges,[&]{return fragment_bridge::find(inRaw);});
        if(!bridges.empty()){
            layout.insert(layout.end(),bridges.begin(),bridges.end());
            orderEdges(layout,true);
        }
    }
    {
        const auto& lonely=evidenceValue(ev.lonely,[&]{return lonelyClauseBreaks(inRaw);});
        if(!lonely.empty()){
            layout.insert(layout.end(),lonely.begin(),lonely.end());
            orderEdges(layout,true);
        }
    }
    if(opt.blankMode!=2 && opt.splitMode!=2) {
        // A proved adjacent glyph run is not a paragraph. Both explicit
        // and automatic blank policies can repair it without crossing a blank.
        const S& src=perm.empty()?inRaw:fixed;
        auto chars=continuation_repair::characterRows(src);
        auto runs=mixed_break::characterRuns(src);
        chars.insert(chars.end(),runs.begin(),runs.end());
        if(opt.blankMode==0){
            auto shortRows=continuation_repair::fixedShortRows(src);
            chars.insert(chars.end(),shortRows.begin(),shortRows.end());
            auto eastFragments=normalEastFragmentGaps(src);
            chars.insert(chars.end(),eastFragments.begin(),eastFragments.end());
        }
        if(opt.blankMode==1)chars.erase(std::remove_if(chars.begin(),chars.end(),[&](auto g){
            return std::count(src.begin()+g.a,src.begin()+g.b,U'\n')!=1;
        }),chars.end());
        std::sort(chars.begin(),chars.end(),[](auto a,auto b){return a.a<b.a;});
        input.apply(deletionEdges(chars));
        if(opt.blankMode==0)input.apply(mixedBreaks(input.current()));
    }
    if(opt.blankMode!=1 && opt.splitMode!=2)
        input.apply(deletionEdges(continuation_repair::find(input.current(),false),U" "));
    auto progressive=opt.shortProgressiveRepair?evidenceValue(ev.progressive,[&]{return shortProgressiveGaps(inRaw);}):std::vector<mixed_break::Edit>{};
    // Orthographic impossibilities are independent of paragraph style. Move
    // them into the existing source-coordinate plan once. The weaker clause
    // hints remain subject to their original automatic-layout/list policy.
    if(!progressive.empty()){
        for(const auto& e:progressive)if(!e.breakOnly)layout.push_back(e);
        const bool weakAllowed=opt.blankMode==0&&opt.splitMode!=2;
        progressive.erase(std::remove_if(progressive.begin(),progressive.end(),
            [weakAllowed](const auto& e){return !e.breakOnly||!weakAllowed;}),progressive.end());
        orderEdges(layout,true);
    }
    {   // 위치와 상관없는 줄 끊김 판단 (v2.9.1): 다른 판단이 없는 자리에만 씀 (기존 판단이 늘 우선).
        // 빈 줄을 직접 정한 옵션·원문 문단 유지에서는 빈 줄 너머로 잇지 않음 (기존 보호 규칙)
        auto localEdges=localBreakEdges(inRaw,opt.blankMode==0&&opt.splitMode!=2);
        if(!localEdges.empty()){
            std::vector<std::pair<size_t,size_t>> taken;
            for(const auto& e:layout)taken.push_back({e.a,e.b});
            for(const auto& e:progressive)taken.push_back({e.a,e.b});
            std::sort(taken.begin(),taken.end());
            for(auto& e:localEdges){
                auto it=std::lower_bound(taken.begin(),taken.end(),std::make_pair(e.a,size_t(0)));
                bool overlap=(it!=taken.end()&&it->first<e.b)||(it!=taken.begin()&&std::prev(it)->second>e.a);
                if(!overlap)layout.push_back(std::move(e));
            }
            orderEdges(layout,true);
        }
    }
    auto foreign=opt.shortProgressiveRepair&&(opt.blankMode==0||opt.splitMode==2)
        ?evidenceValue(ev.foreign,[&]{return documentForeignLineGaps(inRaw);}):std::vector<mixed_break::Edit>{};
    if(!establishedSource&&perm.empty()&&layout.empty()&&progressive.empty()&&foreign.empty()&&physicalFinal.empty())return TidyProcessBase(inRaw,opt,rep,outMap);
    if(auto walls=tagGaps(inRaw);!walls.empty()){   // 태그 줄 앞뒤는 어떤 근거로도 잇지 않음
        for(auto* edges:{&layout,&progressive,&foreign,&physicalFinal})
            edges->erase(std::remove_if(edges->begin(),edges->end(),[&](const auto& e){
                auto it=std::partition_point(walls.begin(),walls.end(),[&](const auto& w){return w.second<=e.a;});
                return it!=walls.end()&&it->first<e.b;
            }),edges->end());
    }
    std::vector<int> localMap;
    auto* m=outMap?outMap:(layout.empty()&&progressive.empty()&&foreign.empty()&&physicalFinal.empty())?nullptr:&localMap;
    TidyReport localReport;
    auto* baseReport=rep?rep:(progressive.empty()&&foreign.empty()?nullptr:&localReport);
    // One decision point, after width/paragraph inference and before
    // sentence rendering. Use original source anchors through every map.
    BoundaryEdits exact=layout;
    exact.insert(exact.end(),physicalFinal.begin(),physicalFinal.end());
    orderEdges(exact,true);
    std::vector<CoreBoundaryHint> coreEdges;
    for(const auto& e:exact)if(e.a&&e.b<inRaw.size())
        coreEdges.push_back({{e.a,e.b,!e.sep.empty()&&e.sep.front()==U' ',e.breakOnly},e.exact});
    BoundaryContext rootContext{nullptr,&perm,0,&inRaw,&coreEdges,establishedSource};
    S out=TidyProcessBase(perm.empty()?inRaw:fixed,opt,baseReport,m,(coreEdges.empty()&&!establishedSource)?nullptr:&rootContext);
    // Use the existing document-wide list/record classification. Only apply
    // the new mapped edit on prose; preserve previously computed edits first.
    if(!progressive.empty()&&!baseReport->listLike){
        layout.insert(layout.end(),progressive.begin(),progressive.end());
        orderEdges(layout);
    }
    if(!foreign.empty()&&!baseReport->listLike){
        layout.insert(layout.end(),foreign.begin(),foreign.end());
        orderEdges(layout);
    }
    if(m&&!perm.empty())for(int& x:*m)if(x>=0)x=size_t(x)<perm.size()?perm[x]:int(inRaw.size());
    if(rep&&!perm.empty()){rep->inLines+=int(std::count(inRaw.begin(),inRaw.end(),U'\n')-std::count(fixed.begin(),fixed.end(),U'\n'));rep->joined|=input.joined;}
    // Preserve all existing engine decisions outside the proved boundary.
    // Normal modes remove a spurious word-internal space or an exactly
    // witnessed false break. Preserve may also close a bounded, proved
    // physical/grammatical continuation without reclassifying real paragraphs.
    // A single mapped-edge reconciliation, only for boundaries not consumed
    // by the core (e.g. cross-section or quote-normalized edges). The
    // physical space fallback is evaluated only if the primary decision
    // did not change this source boundary.
    if(m&&(!layout.empty()||!physicalFinal.empty())){
        size_t primary=0,fallback=0,write=0;
        for(size_t i=0;i<out.size();){
            auto candidate=[&](const BoundaryEdits& edges,size_t& k)->const BoundaryEdit*{
                while(k<edges.size()&&int(edges[k].a-1)<(*m)[i])++k;
                if(k==edges.size()||(*m)[i]!=int(edges[k].a-1)||out[i]!=inRaw[edges[k].a-1])return nullptr;
                return &edges[k];
            };
            const auto* first=candidate(layout,primary);
            const auto* second=candidate(physicalFinal,fallback);
            if(first||second){
                size_t end=i+1;bool newline=false,space=false;
                while(end<out.size()&&(isWS(out[end])||isInvisible(out[end])||out[end]==U'\n'||out[end]==U'\r')){
                    newline|=out[end]==U'\n'||out[end]==U'\r';space|=isWS(out[end]);++end;
                }
                auto usable=[&](const BoundaryEdit* g){
                    if(!g||end>=out.size()||(*m)[end]!=int(g->b)||out[end]!=inRaw[g->b])return false;
                    bool wantSpace=!g->sep.empty()&&g->sep.front()==U' ';
                    return newline?(opt.splitMode==2||g->exact):(!g->breakOnly&&!wantSpace&&space);
                };
                const auto* g=usable(first)?first:usable(second)?second:nullptr;
                if(g){
                    if(g==first)++primary;else ++fallback;
                    const bool wantSpace=!g->sep.empty()&&g->sep.front()==U' ';
                    out[write]=out[i];(*m)[write++]=(*m)[i++];
                    if(wantSpace){
                        while(i<end&&isInvisible(out[i])){out[write]=out[i];(*m)[write++]=(*m)[i++];}
                        out[write]=U' ';(*m)[write]=write?std::max(int(g->a),(*m)[write-1]):int(g->a);++write;++i;   // 위치 표는 늘 차례대로 (보이지 않는 글자 뒤에 띄어쓰기를 넣을 때)
                    }
                    while(i<end){if(isWS(out[i])||out[i]==U'\n'||out[i]==U'\r')++i;
                        else {out[write]=out[i];(*m)[write++]=(*m)[i++];}}
                    if(rep){++rep->spaceFixes;if(newline){rep->joined=true;rep->outParas=std::max(0,rep->outParas-1);}}
                    continue;
                }
            }
            out[write]=out[i];(*m)[write++]=(*m)[i++];
        }
        out.resize(write);m->resize(write);
    }
    return out;
}



// A reference is computed at most once and only for independently detected
// local wrap candidates. The reference's paragraph layout is never adopted.
struct BoundaryReference {
    const S& raw;
    const TidyOptions& opt;
    S text;
    std::vector<int> map;
    bool ready=false;
    RenderEvidence evidence;
    void ensure(){
        if(ready)return;
        TidyOptions ref=opt;ref.blankMode=0;ref.splitMode=0;ref.shortProgressiveRepair=false;
        text=renderBoundaryPlan(raw,ref,nullptr,&map,{},&evidence);
        ready=true;
    }
};
static BoundaryEdits confirmedReferenceEdges(const S& inRaw,const TidyOptions& opt,BoundaryReference* shared=nullptr){
    BoundaryEdits confirmed;
    if(opt.joinMode!=0||opt.spaceMode!=0||!opt.collapseSp||
       !opt.deleteLines.empty()||!opt.regexDeleteLines.empty()||
       (opt.splitMode!=2&&opt.blankMode!=1))return confirmed;
    BoundaryReference local{inRaw,opt};
    auto& ref=shared?*shared:local;
    const auto& extra=evidenceValue(ref.evidence.local,[&]{return localParagraphBreaks(inRaw);});
    if(extra.empty())return confirmed;
    ref.ensure();
    const auto& refMap=ref.map;
    const auto& reference=ref.text;
    for(size_t i=0;i<reference.size();++i){
        int pos=refMap[i];if(pos<0)continue;
        auto it=std::lower_bound(extra.begin(),extra.end(),size_t(pos)+1,
            [](const auto& e,size_t p){return e.a<p;});
        if(it==extra.end()||it->a!=size_t(pos)+1||reference[i]!=inRaw[pos])continue;
        size_t j=i+1;bool space=false,blank=false;
        while(j<reference.size()&&(isWS(reference[j])||isInvisible(reference[j])||reference[j]==U'\n'||reference[j]==U'\r')){
            space|=isWS(reference[j]);blank|=reference[j]==U'\n'||reference[j]==U'\r';++j;
        }
        if(!blank&&j<reference.size()&&refMap[j]==int(it->b)&&reference[j]==inRaw[it->b]&&
           space==(!it->sep.empty()&&it->sep.front()==U' '))confirmed.push_back(*it);
    }
    return confirmed;
}
static S tidyBoundaryOnce(const S& inRaw,const TidyOptions& opt,TidyReport* rep,std::vector<int>* outMap,BoundaryReference* shared=nullptr){
    BoundaryReference local{inRaw,opt};
    auto& ref=shared?*shared:local;
    auto confirmed=confirmedReferenceEdges(inRaw,opt,&ref);
    return renderBoundaryPlan(inRaw,opt,rep,outMap,confirmed,&ref.evidence);
}
// One immutable source-boundary plan for the automatic general cleaner.
// Physical continuity and spelling are deliberately different decisions.
// The old renderer remains a compatibility baseline: a new decision can
// only reconcile its own source-coordinate boundary, never its neighbours.
namespace source_boundary {
enum class Separator { Unknown, Joined, Spaced };
struct Decision {
    size_t a,b;
    Separator separator;
    bool strongWord=false;
};
struct Row {
    size_t a,x,y;
    int pad,columns,korean,words;
    bool plain,closed,inner;
};
struct Probe {
    size_t index;
    int margin;
    bool exact;
    S left,right;
};
static std::vector<Decision> collect(const S& raw) {
    std::vector<Row> rows;
    auto series=chapseries::detect(raw);
    auto view=[&](const Row& r){return raw.substr(r.x,r.y-r.x);};
    for(size_t a=0;a<raw.size();){
        size_t b=raw.find(U'\n',a);if(b==S::npos)b=raw.size();
        size_t x=a,y=b;int pad=0;
        while(x<y&&raw[x]==U' '){++x;++pad;}
        while(y>x&&(raw[y-1]==U' '||raw[y-1]==U'\r'))--y;
        if(x<y){
            S t=raw.substr(x,y-x);int ko=0,words=0;bool invisible=false;
            for(C c:t){ko+=isHangulSyl(c);words+=c==U' ';invisible|=isInvisible(c);}
            // Structural or quoted rows are entrusted to the established
            // detectors, not inferred from the physical margin alone.
            bool plain=ko>=3&&!invisible&&t.find_first_of(U"\t\"“”‘’「」『』") == S::npos&&
                !continuation_repair::structural(t,series)&&!mixed_break::unitRow(t,series)&&
                !isHeading(t,widthOf(t))&&!isTableRow(t)&&!isFieldLine(t)&&!isListItemStart(t)&&!isDashFramed(t);
            rows.push_back({a,x,y,pad,widthOf(t)+pad,ko,words,plain,endKind(t)==2,mixed_break::innerEnd(t)});
        }
        a=b==raw.size()?b:b+1;
    }
    if(rows.size()<3)return {};
    auto single=[&](size_t i){return i+1<rows.size()&&
        std::count(raw.begin()+rows[i].y,raw.begin()+rows[i+1].x,U'\n')==1&&
        std::all_of(raw.begin()+rows[i].y,raw.begin()+rows[i+1].x,[](C c){return c==U' '||c==U'\r'||c==U'\n';});};
    auto open=[&](size_t i){
        return i+1<rows.size()&&single(i)&&rows[i].plain&&rows[i+1].plain&&
            !rows[i].closed&&rows[i].korean>=10&&rows[i].words>=2&&
            rows[i].columns>=rows[i].pad+20;
    };
    std::vector<char> eligible(rows.size(),0);
    for(size_t i=0;i+1<rows.size();++i)if(open(i))eligible[i]=1;
    // Learn a region's width from actual original columns. The profile
    // uses overlapping local windows across paragraph blocks, not a
    // document-wide count, a fixed width, or literal sample phrases.
    std::vector<Probe> probes;
    std::unordered_map<S,int> intact,spaced;
    for(size_t a=0;a<rows.size();){
        if(!rows[a].plain){++a;continue;}
        size_t b=a+1;
        while(b<rows.size()&&single(b-1)&&rows[b].plain)++b;
        // Do not flatten an intentional line layout solely because it is
        // aligned: require a local run with independent prose evidence.
        int inner=0,grammar=0,edges=0;
        for(size_t i=a;i+1<b;++i)if(eligible[i]){
            ++edges;inner+=rows[i].inner;
            grammar+=continuation_repair::grammatical(view(rows[i]),view(rows[i+1]));
        }
        const bool paragraphProof=b-a>=3&&edges>=2&&
            (inner>=2||(inner>=1&&grammar>=1&&rows[b-1].closed)||
             (grammar>=2&&rows[b-1].closed));
        for(size_t i=a;i+1<b;++i){
            if(!eligible[i])continue;
            const auto& q=rows[i];const auto& next=rows[i+1];
            S x=view(q),y=view(next);
            if(continuation_repair::shift(y)||continuation_repair::quoteStart(y)||
               continuation_repair::quoteEnd(x)||!isLetterDigit(lastVis(x))&&lastVis(x)!=U','||
               !isLetterDigit(firstVis(y)))continue;
            // Physical column evidence is local. Different fixed widths
            // or other layouts outside this window cannot veto this run.
            std::map<int,int> widths;
            int nearInner=0,nearGrammar=0;
            for(size_t j=i>12?i-12:0;j<std::min(rows.size(),i+13);++j){
                if(!eligible[j])continue;
                const auto& w=rows[j];
                // A recurring base margin, with occasional small padding
                // variation; a genuine new indentation is not a wrap cue.
                if(std::abs(w.pad-q.pad)>1)continue;
                ++widths[w.columns];nearInner+=w.inner;
                nearGrammar+=continuation_repair::grammatical(view(w),view(rows[j+1]));
            }
            int margin=0,peak=0;
            for(auto h:widths){
                int tolerance=std::max(2,h.first/16),n=0;
                for(auto p=widths.lower_bound(h.first-tolerance);p!=widths.end()&&p->first<=h.first;++p)n+=p->second;
                // Prefer the cluster actually supporting this edge.
                if(q.columns>h.first+1||q.columns<h.first-tolerance)continue;
                if(n>peak||(n==peak&&h.first>margin)){peak=n;margin=h.first;}
            }
            const bool room=margin&&q.columns>=margin-std::max(2,margin/16);
            const bool samePad=q.pad==next.pad;
            const bool strongLocal=paragraphProof&&peak>=3&&room;
            const bool regional=peak>=5&&room&&(nearInner>=2||nearGrammar>=3)&&
                rows[b-1].closed&&edges>=1&&samePad&&
                (inner>=1||continuation_repair::grammatical(x,y));
            if(!strongLocal&&!regional)continue;
            // Do not rely on a changed left margin as a word delimiter.
            // A different indentation can be a new authored paragraph.
            if(!samePad&&(!paragraphProof||std::abs(next.pad-q.pad)>1))continue;
            S l=repairLast(x),r=repairFirst(y);
            if(l.size()+r.size()>20)continue;
            if(!l.empty()&&!r.empty()){
                if(intact.size()>=16384)continue;
                intact.emplace(l,0);intact.emplace(r,0);intact.emplace(l+r,0);
                spaced.emplace(l+U" "+r,0);
            }
            probes.push_back({i,margin,q.columns>=margin-1,std::move(l),std::move(r)});
        }
        a=b;
    }
    if(probes.empty())return {};
    // Only competing spellings of candidate edges are indexed. An outer
    // fragment at a physical line edge cannot vote for itself.
    for(const auto& row:rows){
        S t=view(row),prev;bool gap=false;size_t prevStart=0;
        for(size_t p=0;p<t.size();){
            if(!isHangulSyl(t[p])){if(isWS(t[p]))gap=true;else{prev.clear();gap=false;}++p;continue;}
            size_t e=p+1;while(e<t.size()&&isHangulSyl(t[e]))++e;
            S w=t.substr(p,e-p);
            if(p&&e<t.size()){
                auto q=intact.find(w);if(q!=intact.end()&&q->second<10000)++q->second;
            }
            if(gap&&!prev.empty()&&prevStart&&e<t.size()){
                auto q=spaced.find(prev+U" "+w);if(q!=spaced.end()&&q->second<10000)++q->second;
            }
            prev=std::move(w);prevStart=p;gap=false;p=e;
        }
    }
    std::vector<Decision> result;
    for(const auto& p:probes){
        const auto& a=rows[p.index];const auto& b=rows[p.index+1];
        const S x=view(a),y=view(b);const S& l=p.left;const S& r=p.right;
        const bool trailing=a.y<raw.size()&&raw[a.y]==U' ';
        Separator sep=Separator::Unknown;bool strongWord=false;
        if(trailing||lastVis(x)==U',')sep=Separator::Spaced;
        else if(l.empty()||r.empty()){
            // Separate model for script/number boundaries. Do not guess
            // at same-script fragments lacking a Korean token analysis.
            const bool number=isDigit(lastVis(x))!=isDigit(firstVis(y));
            if(number&&(!l.empty()||!r.empty()))sep=Separator::Spaced;
        }else{
            PhysicalWordEvidence ev{intact[l+r],intact[l],intact[r],spaced[l+U" "+r],p.exact,true,false};
            const auto morphology=physicalWordBoundary(l,r,ev);
            const bool leftWord=physicalFreeNominal(l)||clausePredicateWord(l);
            const bool rightWord=physicalFreeNominal(r)||clausePredicateWord(r);
            const bool combined=repairWordShape(l+r)||clausePredicateWord(l+r);
            if(morphology==PhysicalWordBoundary::Join&&ev.spaced==0){
                sep=Separator::Joined;
                strongWord=ev.intact>0||(!rightWord&&combined)||stemEnding(l,r);
            }else if(morphology==PhysicalWordBoundary::Space){
                // A protected grammatical space is not a licence to replace
                // an existing joined word. Only unresolved newlines use it.
                sep=Separator::Spaced;
            }else if(!ev.spaced&&combined&&!leftWord&&!rightWord&&repairStrictCross(l,r)){
                sep=Separator::Joined;strongWord=true;
            }else if(ev.spaced||(!combined&&leftWord&&rightWord)||
                     (!combined&&rightWord&&continuation_repair::grammatical(x,y))){
                sep=Separator::Spaced;
            }
            // Unknown is an actual outcome, never an implicit space.
        }
        if(sep!=Separator::Unknown)result.push_back({a.y,b.x,sep,strongWord});
    }
    return result;
}
// Paragraph identity is a property of the input layout, not of the
// chosen spelling of an individual cut. Derive flow within blank-delimited
// runs and use the established non-preserve renderer only as a separator
// witness. Its paragraph decisions are never copied.
static std::vector<Decision> paragraphFlow(const S& raw,const TidyOptions& opt,BoundaryReference& ref){
    struct Row {size_t a,x,y;int pad,w,n,ko,spaces;bool body,field,closed,inner;};
    std::vector<Row> rows;
    auto series=chapseries::detect(raw);
    for(size_t a=0;a<raw.size();){
        size_t b=raw.find(U'\n',a);if(b==S::npos)b=raw.size();
        size_t x=a,y=b;while(x<y&&raw[x]==U' ')++x;
        while(y>x&&(raw[y-1]==U' '||raw[y-1]==U'\r'))--y;
        if(x<y){
            S t=raw.substr(x,y-x);int ko=0,sp=0;bool invisible=false;
            for(C c:t){ko+=isHangulSyl(c);sp+=c==U' ';invisible|=isInvisible(c);}
            bool safe=!invisible&&t.find_first_of(U"\t|=<>\\") == S::npos&&
                !series.match(t)&&!chapseries::endMarker(t)&&!isTableRow(t)&&
                !isListItemStart(t)&&!isDashFramed(t)&&
                !continuation_repair::quoteStart(t)&&!continuation_repair::quoteEnd(t)&&
                !continuation_repair::shift(t);
            size_t colon=t.find_first_of(U":：");
            bool field=safe&&colon!=S::npos&&colon>0&&colon<20&&ko>=12&&sp>=3&&
                isLetterDigit(t.front());
            bool body=safe&&ko>=1&&!continuation_repair::structural(t,series)&&
                !mixed_break::unitRow(t,series)&&!isHeading(t,widthOf(t))&&!isFieldLine(t);
            // A short completed tail is still part of a possible wrap.
            if(safe&&ko>=1&&ko<=5&&endKind(t)==2&&!field&&
               !continuation_repair::structural(t,series)&&!mixed_break::unitRow(t,series))
                body=true;
            int pad=int(x-a);
            rows.push_back({a,x,y,pad,widthOf(t)+pad,int(y-a),ko,sp,body,field,endKind(t)==2,mixed_break::innerEnd(t)});
        }
        a=b==raw.size()?b:b+1;
    }
    auto view=[&](size_t i){return raw.substr(rows[i].x,rows[i].y-rows[i].x);};
    auto adjacent=[&](size_t i){
        return i+1<rows.size()&&
            std::count(raw.begin()+rows[i].y,raw.begin()+rows[i+1].x,U'\n')==1&&
            std::all_of(raw.begin()+rows[i].y,raw.begin()+rows[i+1].x,[](C c){return c==U' '||c==U'\r'||c==U'\n';});
    };
    auto longRow=[&](size_t i){return rows[i].ko>=10&&rows[i].spaces>=2&&rows[i].w-rows[i].pad>=26;};
    auto breakSafe=[&](size_t i){
        if(!adjacent(i)||(!rows[i].body&&!rows[i].field)||!rows[i+1].body||rows[i+1].field)return false;
        if(rows[i].field)return rows[i+1].pad>=rows[i].pad+3&&longRow(i);
        // A changed indentation is a potential authored paragraph boundary,
        // except for a proven small physical padding difference.
        return std::abs(rows[i].pad-rows[i+1].pad)<=1;
    };
    // Every candidate is an original single-line separator. Select by
    // a local model of the right margin, excluding the short final row.
    std::vector<std::pair<size_t,size_t>> candidates;
    for(size_t a=0;a<rows.size();){
        if(!rows[a].body&&!rows[a].field){++a;continue;}
        size_t b=a+1;while(b<rows.size()&&breakSafe(b-1))++b;
        if(b-a<2){a=b;continue;}
        struct Model{int margin=0,hits=0,exact=0;bool cells=true;};
        auto learn=[&](bool cells,size_t lo,size_t hi,bool local){
            Model m{};m.cells=cells;
            for(size_t k=lo;k<hi;++k){
                if(!longRow(k)||(!local&&(!adjacent(k)||!breakSafe(k)||rows[k].closed)))continue;
                if(!local&&!cells&&std::abs(rows[k].pad-rows[a].pad)>1&&
                   (!rows[a].field||std::abs(rows[k].pad-rows[a+1].pad)>1))continue;
                int w=cells?rows[k].w:rows[k].n;
                int tol=std::max(3,w/8),hits=0,exact=0;
                for(size_t j=lo;j<hi;++j){
                    if(!longRow(j)||(!local&&(!adjacent(j)||!breakSafe(j)||rows[j].closed)))continue;
                    if(!local&&!cells&&std::abs(rows[j].pad-rows[a].pad)>1&&
                       (!rows[a].field||std::abs(rows[j].pad-rows[a+1].pad)>1))continue;
                    int v=cells?rows[j].w:rows[j].n;
                    if(v<=w+1&&v>=w-tol){++hits;exact+=v>=w-2;}
                }
                if(hits>m.hits||(hits==m.hits&&exact>m.exact)||(hits==m.hits&&exact==m.exact&&w>m.margin))
                    m={w,hits,exact,cells};
            }
            return m;
        };
        // Bound profile costs for long documents. Width clustering is local,
        // independent of total file size and of unrelated text blocks.
        size_t end=std::min(b-1,a+24);
        auto mc=learn(true,a,end,true),mn=learn(false,a,end,true);
        Model m=mc.hits>=mn.hits?mc:mn;
        auto near=[&](size_t i,const Model& q){
            int w=q.cells?rows[i].w:rows[i].n;
            return q.margin&&w<=q.margin+2&&w>=q.margin-std::max(3,q.margin/8);
        };
        int open=0,inner=0,grammar=0,full=0,shortClosed=0;
        for(size_t i=a;i+1<b;++i){
            bool n=near(i,m);full+=n;open+=n&&!rows[i].closed;inner+=rows[i].inner;
            grammar+=continuation_repair::grammatical(view(i),view(i+1));
            shortClosed+=!n&&rows[i].closed;
        }
        // Recurring wide, unfinished rows and interior sentence/grammar
        // evidence prove a wrapped prose run. A run of fully terminated
        // lines, poetry, records, lists, and quote turns cannot qualify.
        bool proof=b-a>=3&&m.hits>=2&&full*4>=int(b-a-1)*3&&open>=2&&
            (inner>=1||grammar>=2);
        // A two-row paragraph can borrow a margin only from neighboring
        // structurally equivalent rows, never from a document-wide average.
        Model regional{};
        if(!proof&&longRow(a)){
            size_t lo=a>12?a-12:0,hi=std::min(rows.size(),a+13);
            mc=learn(true,lo,hi,false);mn=learn(false,lo,hi,false);
            regional=mc.hits>=mn.hits?mc:mn;
            proof=regional.hits>=4&&near(a,regional)&&
                (b-a>=3||rows[a+1].closed||rows[a].field);
            if(proof)m=regional;
        }
        if(proof) for(size_t i=a;i+1<b;++i){
            if(!longRow(i)||!near(i,m))continue;
            // Closed physical lines are deliberately not overridden: a
            // reference join plus its original sentence punctuation may
            // establish flow, but an authored sentence break is protected.
            if(rows[i].closed&&(shortClosed||open<2||b-a<4))continue;
            candidates.push_back({rows[i].y,rows[i+1].x});
        }
        for(size_t i=a;i+1<b;++i){
            if(!longRow(i)||rows[i].closed||!rows[i].inner||rows[i].pad!=rows[i+1].pad||
               rows[i+1].w*5>rows[i].w*4||!rows[i+1].body)continue;
            S l=repairLast(view(i)),r=view(i+1);
            if(l.size()<3||r.empty()||(!rows[i+1].closed&&r.back()!=U'~'&&r.back()!=U'～'))continue;
            bool dependent=false;
            if(std::u32string_view(U"이가을를").find(l.back())!=S::npos)for(size_t n=2;n<l.size();++n){
                if((repairLex(l.substr(0,n))&1)&&physicalParticleChain(l.substr(0,n),l.substr(n))){dependent=true;break;}
            }
            if(dependent)candidates.push_back({rows[i].y,rows[i+1].x});
        }
        a=b;
    }
    std::vector<Decision> dependentTail;
    for(size_t i=0;i+1<rows.size();++i){
        if(!breakSafe(i)||!longRow(i)||rows[i].closed||!rows[i].inner||
           rows[i].pad!=rows[i+1].pad||rows[i+1].w*5>rows[i].w*4||
           rows[i+1].spaces<3)continue;
        S l=repairLast(view(i)),r=view(i+1);
        if(l.size()<3||r.empty()||(!rows[i+1].closed&&r.back()!=U'~'&&r.back()!=U'～'))continue;
        bool nominal=false;
        if(std::u32string_view(U"이가을를").find(l.back())!=S::npos)for(size_t n=2;n<l.size();++n){
            if((repairLex(l.substr(0,n))&1)&&physicalParticleChain(l.substr(0,n),l.substr(n))){nominal=true;break;}
        }
        // Independently terminated prose following a dependent nominal
        // with a narrower width is a continuation, not a new paragraph.
        if(nominal)dependentTail.push_back({rows[i].y,rows[i+1].x,Separator::Spaced,false});
    }
    if(candidates.empty())return dependentTail;
    std::sort(candidates.begin(),candidates.end());
    candidates.erase(std::unique(candidates.begin(),candidates.end()),candidates.end());
    // Index only the competing word forms and roots that actually cross
    // an original cut. Learn from untouched, complete tokens in the input;
    // independently occurring roots may have other case suffixes.
    struct Forms{S l,r;std::vector<S> roots;int joint=0,left=0,right=0,space=0;};
    std::vector<Forms> forms(candidates.size());
    std::unordered_map<S,int> words,gaps,roots,edgeNominals;
    for(size_t k=0;k<candidates.size();++k){
        auto [a,b]=candidates[k];
        auto& f=forms[k];
        if(raw[a]==U' '||!isHangulSyl(raw[a-1])||!isHangulSyl(raw[b]))continue;
        f.l=repairLast(raw.substr(a>24?a-24:0,std::min<size_t>(a,24)));
        f.r=repairFirst(raw.substr(b,std::min<size_t>(raw.size()-b,40)));
        if(f.l.empty()||f.r.empty()||f.l.size()+f.r.size()>20){f={};continue;}
        if(words.size()>32768){f={};continue;}
        words.emplace(f.l,0);words.emplace(f.r,0);words.emplace(f.l+f.r,0);
        if(f.l.size()==1&&(repairWordShape(f.l+f.r)&1))edgeNominals.emplace(f.l+f.r,0);
        gaps.emplace(f.l+U" "+f.r,0);
        S w=f.l+f.r;
        for(size_t n=f.l.size()+1;n<=w.size()&&n<=10;++n){
            S root=w.substr(0,n),tail=w.substr(n);
            if(n<2||(!tail.empty()&&!physicalParticleChain(root,tail)&&!physicalCopulaTail(tail)))continue;
            f.roots.push_back(root);roots.emplace(root,0);
        }
    }
    for(const auto& row:rows){
        S t=raw.substr(row.x,row.y-row.x),prev;size_t prevStart=0;bool gap=false;
        for(size_t p=0;p<t.size();){
            if(!isHangulSyl(t[p])){if(t[p]==U' ')gap=true;else {prev.clear();gap=false;}++p;continue;}
            size_t e=p+1;while(e<t.size()&&isHangulSyl(t[e]))++e;
            S w=t.substr(p,e-p);
            if(p&&e<t.size()){
                auto it=words.find(w);if(it!=words.end()&&it->second<10000)++it->second;
                for(size_t n=2;n<=w.size()&&n<=10;++n){
                    S root=w.substr(0,n);auto jt=roots.find(root);
                    if(jt==roots.end()||jt->second>=10000)continue;
                    S tail=w.substr(n);
                    if(tail.empty()||physicalParticleChain(root,tail)||physicalCopulaTail(tail))++jt->second;
                }
            }
            if(gap&&!prev.empty()&&prevStart&&e<t.size()){
                auto it=gaps.find(prev+U" "+w);if(it!=gaps.end()&&it->second<10000)++it->second;
            }
            prev=std::move(w);prevStart=p;gap=false;p=e;
        }
    }
    // The previous index deliberately excluded every physical row edge.
    // An exact case-inflected nominal ending a row is an independent
    // witness only when the next physical row is a plausible independent
    // nominal. Never count arbitrary fragments as complete lexical words.
    if(!edgeNominals.empty())for(size_t i=0;i+1<rows.size();++i){
        if(!adjacent(i)||(!rows[i].body&&!rows[i].field)||!rows[i+1].body)continue;
        S l=repairLast(view(i)),r=repairFirst(view(i+1));
        auto it=edgeNominals.find(l);if(it==edgeNominals.end()||!physicalFreeNominal(r))continue;
        for(size_t n=2;n<l.size();++n)if((repairLex(l.substr(0,n))&1)&&physicalParticleChain(l.substr(0,n),l.substr(n))){
            ++it->second;break;
        }
    }
    // Build one reference on the exact original. The separator is taken
    // only if the two source anchors agree, never from a text search.
    ref.ensure();
    const auto& map=ref.map;
    const auto& text=ref.text;
    if(text.size()!=map.size())return {};
    std::vector<Decision> result;
    size_t k=0;
    for(size_t p=0;p<text.size()&&k<candidates.size();++p){
        auto [a,b]=candidates[k];
        while(k<candidates.size()&&int(candidates[k].first-1)<map[p])++k;
        if(k==candidates.size())break;
        a=candidates[k].first;b=candidates[k].second;
        if(map[p]!=int(a-1)||text[p]!=raw[a-1])continue;
        size_t q=p+1;bool nl=false,sp=false;
        while(q<text.size()&&(isWS(text[q])||text[q]==U'\n'||text[q]==U'\r')){
            nl|=text[q]==U'\n';sp|=isWS(text[q]);++q;
        }
        if(!nl&&q<text.size()&&map[q]==int(b)&&text[q]==raw[b]){
            bool newWordProof=false;
            // Reference layout alone is not a spelling oracle. For a
            // proved source cut, independently validate productive grammar
            // and lexical shape before accepting a fallback space.
            if(sp&&raw[a]!=U' '&&isHangulSyl(raw[a-1])&&isHangulSyl(raw[b])){
                S l=repairLast(raw.substr(a>24?a-24:0,std::min<size_t>(a,24)));
                S rr=raw.substr(b,std::min<size_t>(raw.size()-b,40));
                S r=repairFirst(rr);
                if(!l.empty()&&!r.empty()&&!protectedKoreanSpace(l,r)){
                    const auto& f=forms[k];
                    PhysicalWordEvidence e{};
                    e.nearMargin=true;
                    if(!f.l.empty()){
                        e.intact=words[l+r];e.left=words[l];e.right=words[r];e.spaced=gaps[l+U" "+r];
                    }
                    bool attached=physicalWordBoundary(l,r,e)==PhysicalWordBoundary::Join;
                    // An inflected proper noun or compound can be witnessed
                    // by its root even when its exact case form occurs once.
                    bool rootWitness=false;
                    for(const auto& root:f.roots)if(roots[root]>=2&&
                        (repairLex(root)&1||roots[root]>=3)&&
                        !physicalFreeNominal(r)&&e.right==0){rootWitness=true;break;}
                    // Korean copular adnominal forms attach to a nominal
                    // root; a following dependent nominal supplies a
                    // separate grammatical witness rather than a word list.
                    size_t n=r.size();while(n<rr.size()&&rr[n]==U' ')++n;
                    S next=repairFirst(rr.substr(n));
                    bool adnominal=repairOneOf(r,{U"인",U"이었던",U"였던",U"이라는",U"인다는"})&&
                        (repairLex(l)&1)&&!next.empty()&&protectedKoreanSpace(l+r,next);
                    bool particle=!physicalFreeNominal(r)&&physicalParticleChain(l,r)&&
                        ((repairLex(l)&1)||(repairWordShape(l)&1)||
                         (l.size()>=2&&r.size()>=2&&!clausePredicateWord(l)&&!repairVerbStem(l)));
                    // A compound predicate must have a real lexical stem
                    // crossing the cut, not simply end in a common suffix.
                    bool predicate=clausePredicateWord(l+r)&&!clausePredicateWord(l)&&
                        !physicalFreeNominal(r)&&!physicalFreeNominal(l+r);
                    // Productive nominal derivation (-적, -하-) and an
                    // intact case-inflected nominal crossing a one-syllable
                    // fragment. The source cut is already validated by the
                    // local paragraph model and competing intact spaces veto.
                    bool suffix=false;
                    if((repairLex(l)&1)&&l.size()>=2&&!clausePredicateWord(l)){
                        bool adverb=r.size()>1&&r.front()==U'하'&&clausePredicateTail(r.substr(1))&&
                            (repairWordShape(l+r)&2);
                        bool attributive=r==U"적"&&n<rr.size()&&(isDigit(rr[n])||(repairLex(next)&1));
                        suffix=adverb||attributive;
                    }
                    bool splitNominal=false;
                    int complete=e.intact;
                    if(auto it=edgeNominals.find(l+r);it!=edgeNominals.end())complete+=it->second;
                    if(l.size()==1&&complete>=2&&(repairWordShape(l+r)&1)&&!next.empty()&&physicalFreeNominal(next)){
                        size_t end=a-l.size();while(end&&raw[end-1]==U' ')--end;
                        S prev=repairLast(raw.substr(end>20?end-20:0,std::min<size_t>(end,20)));
                        auto verified=e;verified.intact=complete;
                        splitNominal=(repairLex(prev)&1)&&!clausePredicateWord(prev)&&physicalNominalCross(l,r,verified);
                    }
                    newWordProof=!e.spaced&&(suffix||splitNominal);
                    if(!e.spaced&&(attached||adnominal||particle||rootWitness||predicate||suffix||splitNominal))sp=false;
                }
            }
            result.push_back({a,b,sp?Separator::Spaced:Separator::Joined,newWordProof});
        }
        ++k;
    }
    for(auto e:dependentTail)
        if(std::none_of(result.begin(),result.end(),[&](const Decision& q){return q.a==e.a;}))
            result.push_back(e);
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.a<b.a;});
    return result;
}

static void reconcile(const S& raw,const std::vector<Decision>& plan,S& out,std::vector<int>& map,TidyReport& report){
    if(plan.empty()||out.size()!=map.size())return;
    size_t k=0,write=0;
    for(size_t i=0;i<out.size();){
        while(k<plan.size()&&int(plan[k].a-1)<map[i])++k;
        if(k<plan.size()&&int(plan[k].a-1)==map[i]&&out[i]==raw[plan[k].a-1]){
            const auto& e=plan[k];size_t end=i+1;int lines=0;
            while(end<out.size()&&(isWS(out[end])||out[end]==U'\n'||out[end]==U'\r')){
                lines+=out[end]==U'\n';++end;
            }
            const bool right=end<out.size()&&map[end]==int(e.b)&&out[end]==raw[e.b];
            const bool word=e.separator==Separator::Joined;
            // Never turn an accepted join into a space, consume a blank
            // paragraph, or touch a character not in this original edge.
            if(right&&(lines==1||(lines==0&&end>i+1&&word&&e.strongWord))){
                out[write]=out[i];map[write++]=map[i++];
                if(!word){out[write]=U' ';map[write++]=int(e.a);}
                i=end;if(lines){report.joined=true;report.outParas=std::max(0,report.outParas-1);}
                ++report.spaceFixes;continue;
            }
        }
        out[write]=out[i];map[write++]=map[i++];
    }
    out.resize(write);map.resize(write);
}
} // namespace source_boundary

// Independent source witnesses for broken boundaries in mixed-width,
// densely fragmented regions. Never infer a paragraph from repetition
// alone. Use exact surrounding glyphs, local damage geometry and the
// established renderer as independent evidence, without sample vocabulary.
namespace source_witness {
using source_boundary::Decision;
using source_boundary::Separator;
struct Edge {size_t a,b;int nl;bool cleanSpace,empty;};
struct Vote {int joined=0,spaced=0,broken=0;};
static bool ws(C c){return isWS(c)||c==U'\r'||c==U'\n';}
static bool letter(C c){return isHangulSyl(c)||isKanaHan(c)||isAsciiAlpha(c)||isDigit(c);}
static bool closing(C c){return std::u32string_view(U".,!?。！？、，；：;:)]}）］】」』》〉”’").find(c)!=S::npos;}
static bool opening(C c){return std::u32string_view(U"([{（［【「『《〈“‘").find(c)!=S::npos;}
static bool sentenceEnd(C c){return std::u32string_view(U".!?。！？…⋯”’」』)]】》〉）").find(c)!=S::npos;}
static bool tokenPunct(C c){return c==U'.'||c==U'\''||c==U'’'||c==U'-'||c==U'‐';}
static bool compatible(C a,C b){
    return (isHangulSyl(a)&&isHangulSyl(b))||(isKanaHan(a)&&isKanaHan(b))||
        ((isAsciiAlpha(a)||isDigit(a))&&(isAsciiAlpha(b)||isDigit(b)));
}
// A compound inflection must be explained by real lexical stems and
// productive endings. This is not a list of words seen in a test file.
static bool derivative(const S& l,const S& r){
    if(l.empty()||r.empty()||protectedKoreanSpace(l,r))return false;
    const S w=l+r;
    if(stemEnding(l,r)&&!physicalFreeNominal(r))return true;
    if(clauseVerbStem(l)&&r.size()>=2&&std::u32string_view(U"아어여").find(r.front())!=S::npos){
        // Bound -아/어지- inflection, including nominalization (ㅁ).
        S t=r.substr(1);C c=t.front();int j=(c-0xAC00)%28;
        if(isHangulSyl(c)&&c-j==U'지'){
            if(j==16&&(t.size()==1||physicalParticleChain(S(1,c),t.substr(1))))return true;
            if(j==0&&t.size()>1&&clausePredicateTail(t.substr(1)))return true;
        }
    }
    if((repairLex(l)&1)&&!clausePredicateWord(l)){
        for(size_t n=l.size()+1;n<w.size()&&n<=10;++n)
            if((repairLex(w.substr(0,n))&2)&&clausePredicateTail(w.substr(n)))
                return !physicalFreeNominal(r);
    }
    return false;
}
static std::vector<Decision> collect(const S& raw,const TidyOptions& opt,BoundaryReference& ref){
    S solid;std::vector<Edge> edges;
    solid.reserve(raw.size());edges.reserve(raw.size());
    size_t last=0;int nl=0;bool clean=true;
    for(size_t p=0;p<raw.size();++p){
        if(ws(raw[p])){nl+=raw[p]==U'\n';clean&=raw[p]==U' ';continue;}
        solid+=raw[p];
        edges.push_back({last,p,nl,clean&&p==last+1,p==last});
        last=p+1;nl=0;clean=true;
    }
    if(solid.size()<4)return {};
    std::vector<size_t> cuts;
    for(size_t i=1;i<edges.size();++i)if(edges[i].nl)cuts.push_back(i);
    if(cuts.empty())return {};
    const auto series=chapseries::detect(raw);
    auto dense=[&](size_t i){
        auto a=std::lower_bound(cuts.begin(),cuts.end(),i>45?i-45:0);
        auto b=std::upper_bound(cuts.begin(),cuts.end(),i+45);
        if(b-a<4)return false;
        int shortGaps=0,blank=0;size_t prev=*a;
        for(auto j=a;j!=b;++j){if(j!=a&&*j-prev<=10)++shortGaps;prev=*j;blank+=edges[*j].nl>=2;}
        return shortGaps>=2||(b-a>=5&&blank>=2);
    };
    // Context keys are full literal glyph windows, not a hash match alone.
    // Index only source cuts; a vote is taken from an untouched local window.
    constexpr size_t W=6;
    std::unordered_map<std::u32string_view,Vote> votes;
    const std::u32string_view witnessText(solid);
    for(size_t i:cuts){
        if(i<W||i+W>solid.size()||votes.size()>=65536)continue;
        if(!dense(i)&&edges[i].nl>1)continue;
        C l=solid[i-1],r=solid[i];
        if(!(letter(l)||closing(l)||opening(l)||tokenPunct(l))||
           !(letter(r)||closing(r)||opening(r)||tokenPunct(r)))continue;
        votes.emplace(witnessText.substr(i-W,2*W),Vote{});
    }
    if(!votes.empty())for(size_t i=W;i+W<=solid.size();++i){
        auto it=votes.find(witnessText.substr(i-W,2*W));if(it==votes.end())continue;
        bool safe=true,wordSpace=false,west=false;
        for(size_t p=i-W;p<i+W;++p){
            west|=isHangulSyl(solid[p])||isAsciiAlpha(solid[p]);
            if(p==i||p==i-W)continue;
            if(edges[p].nl||(!edges[p].empty&&!edges[p].cleanSpace)){safe=false;break;}
            wordSpace|=edges[p].cleanSpace;
        }
        if(!safe||(west&&!wordSpace))continue; // all-spaces-lost corruption is not a witness
        auto& v=it->second;
        if(edges[i].nl)++v.broken;
        else if(edges[i].empty)++v.joined;
        else if(edges[i].cleanSpace)++v.spaced;
    }
    struct Proposal{size_t index;Separator sep;bool reference;};
    std::vector<Proposal> proposals;
    bool needReference=false;
    for(size_t i:cuts){
        const auto& e=edges[i];if(e.nl>1&&opt.blankMode!=0)continue;
        C l=solid[i-1],r=solid[i];
        if(isInvisible(l)||isInvisible(r))continue;
        const bool damage=dense(i);
        const bool decimal=(l==U'.'&&i>=2&&isDigit(solid[i-2])&&isDigit(r))||
            (r==U'.'&&i+1<solid.size()&&isDigit(l)&&isDigit(solid[i+1]));
        // A sentence-ending period followed by an uppercase word is
        // never an inline token separator. Recognize abbreviated dotted
        // forms by the actual opposite-side source adjacency.
        const bool latinPunct=(tokenPunct(l)&&l!=U'.'&&i>=2&&isAsciiAlpha(solid[i-2])&&isAsciiAlpha(r)&&edges[i-1].empty)||
            (tokenPunct(r)&&r!=U'.'&&i+1<solid.size()&&isAsciiAlpha(l)&&isAsciiAlpha(solid[i+1])&&edges[i+1].empty);
        bool abbreviation=false;
        if(l==U'.'&&i>=2&&edges[i-1].empty&&isAsciiAlpha(solid[i-2])&&r>=U'a'&&r<=U'z'){
            size_t j=i-1;while(j&&isAsciiAlpha(solid[j-1])&&edges[j].empty)--j;
            abbreviation=i-1-j<=3&&i+1<solid.size()&&solid[i+1]==U'.'&&edges[i+1].empty;
        }
        bool abbreviatedNumber=false;
        if(l==U'.'&&i>=2&&isAsciiAlpha(solid[i-2])&&isDigit(r)){
            size_t j=i-1;while(j&&isAsciiAlpha(solid[j-1])&&edges[j].empty)--j;
            abbreviatedNumber=i-1-j<=5&&i-1-j>=1;
        }
        const bool punctuationTail=l==U'.'&&i>=2&&isAsciiAlpha(solid[i-2])&&std::u32string_view(U",;:").find(r)!=S::npos;
        const bool inlinePunct=decimal||latinPunct||abbreviation||(damage&&punctuationTail);
        if(!letter(l)&&!letter(r)&&!inlinePunct)continue;
        if(sentenceEnd(l)&&!inlinePunct&&!closing(r)&&!(damage&&abbreviatedNumber))continue;
        if(!letter(l)&&!opening(l)&&!closing(l)&&!tokenPunct(l))continue;
        if(!letter(r)&&!closing(r)&&!opening(r)&&!tokenPunct(r))continue;
        // Do not merge independent quoted lines, headings, or decorated
        // rows simply because a neighbouring sentence is repeated.
        if(opening(r)&&sentenceEnd(l))continue;
        if(!damage&&!compatible(l,r)&&!inlinePunct)continue;
        if(e.nl>1&&!damage)continue;
        size_t lo=e.a;while(lo&&raw[lo-1]!=U'\n')--lo;
        size_t hi=e.b;while(hi<raw.size()&&raw[hi]!=U'\n')++hi;
        S left=raw.substr(lo,e.a-lo),right=raw.substr(e.b,hi-e.b);
        while(!left.empty()&&ws(left.front()))left.erase(left.begin());
        while(!right.empty()&&ws(right.back()))right.pop_back();
        // Actual list/table delimiters and scene ornament remain untouched.
        auto structural=[](const S& t){
            if(t.find_first_of(U"|=<>\\")!=S::npos)return true;
            for(C c:t)if(c>=0x2500&&c<=0x259f)return true; // table/box layout
            size_t col=t.find_first_of(U":：");
            return isFieldLine(t)||(col!=S::npos&&col<18&&col>=2&&isHangulSyl(firstVis(t)));
        };
        if(left.empty()||right.empty()||isTableRow(left)||isTableRow(right)||
           isDashFramed(left)||isDashFramed(right)||isListItemStart(right)||
           structural(left)||structural(right)||continuation_repair::shift(right)||
           continuation_repair::structural(left,series)||continuation_repair::structural(right,series))continue;
        if(continuation_repair::quoteEnd(left)&&continuation_repair::quoteStart(right))continue;
        if(e.nl>1&&(continuation_repair::quoteStart(left)||continuation_repair::quoteEnd(right)))continue;
        if(e.nl>1&&left.size()==1&&right.size()==1)continue;
        const S a=repairLast(left),b=repairFirst(right);
        // A productive suffix may establish the word boundary even in
        // non-repeating text. Keep explicit retained spaces and structural
        // lines untouched; this is independent of the damage-zone branch.
        if(e.nl==1&&raw[e.a]!=U' '&&isHangulSyl(l)&&isHangulSyl(r)&&
           left.size()>=16&&derivative(a,b)){
            proposals.push_back({i,Separator::Joined,false});continue;
        }
        auto it=i>=W&&i+W<=solid.size()?votes.find(witnessText.substr(i-W,2*W)):votes.end();
        Separator sep=Separator::Unknown;
        if(it!=votes.end()){
            auto v=it->second;bool join=v.joined>v.spaced;
            int yes=join?v.joined:v.spaced,against=(join?v.spaced:v.joined)+v.broken;
            if(yes>=2&&yes>=3*against+1){
                if(join){
                    if(!protectedKoreanSpace(a,b)&&(compatible(l,r)||inlinePunct||
                       (damage&&(closing(r)||opening(l)))))sep=Separator::Joined;
                }else if(damage&&(!sentenceEnd(l)||abbreviatedNumber)&&!closing(r))sep=Separator::Spaced;
            }
        }
        if(sep!=Separator::Unknown){proposals.push_back({i,sep,false});continue;}
        if(punctuationTail&&damage){proposals.push_back({i,Separator::Joined,false});continue;}
        // For a genuinely unique broken text, accept the independently
        // rendered continuation only inside a dense local damage zone.
        // Do not infer it from a paragraph-wide mode or from a sample.
        if(!damage||!opt.shortProgressiveRepair)continue;
        // No terminal boundary in sentence layout can be flattened merely
        // because the long-paragraph reference put it on one line.
        if(sentenceEnd(l)&&!inlinePunct&&!closing(r))continue;
        if(std::u32string_view(U"[{【<").find(r)!=S::npos||std::u32string_view(U"[{【<").find(l)!=S::npos)continue;
        bool shape=compatible(l,r)||inlinePunct||
             (letter(l)&&(closing(r)||opening(r)))||(opening(l)&&letter(r));
        if(!shape)continue;
        if(continuation_repair::quoteStart(right)||continuation_repair::quoteEnd(left))continue;
        // Two unfinished neighbouring fragments, one of which is short:
        // a long ordinary paragraph with a blank after it is not a zone.
        if(left.size()>24&&right.size()>24)continue;
        if(e.nl>1&&left.size()>18&&right.size()>18)continue;
        proposals.push_back({i,Separator::Unknown,true});needReference=true;
    }
    std::vector<Decision> result;
    // Count only clean, complete source tokens. An exact local context
    // may differ at a proper name; the word itself can still be witnessed.
    struct Pair{S l,r;};std::vector<Pair> pairs(proposals.size());
    std::unordered_map<S,int> tokens,wordSpaces;
    auto script=[](C c){return isHangulSyl(c)?1:isAsciiAlpha(c)?2:0;};
    for(size_t k=0;k<proposals.size();++k){
        size_t i=proposals[k].index;int t=script(solid[i-1]);
        if(!t||t!=script(solid[i]))continue;
        size_t l=i-1,r=i+1;
        while(l&&script(solid[l-1])==t&&edges[l].empty&&i-l<20)--l;
        while(r<solid.size()&&script(solid[r])==t&&edges[r].empty&&r-i<20)++r;
        if(i-l+r-i>24||tokens.size()>=65536)continue;
        auto& f=pairs[k];f={solid.substr(l,i-l),solid.substr(i,r-i)};
        tokens.emplace(f.l,0);tokens.emplace(f.r,0);tokens.emplace(f.l+f.r,0);
        wordSpaces.emplace(f.l+U" "+f.r,0);
    }
    if(!tokens.empty()){
        S prev;size_t prevEnd=0;
        for(size_t p=0;p<solid.size();){
            int t=script(solid[p]);if(!t){prev.clear();++p;continue;}
            size_t e=p+1;while(e<solid.size()&&script(solid[e])==t&&edges[e].empty)++e;
            S w=solid.substr(p,e-p);
            // Exclude any token adjacent to a physical break: it may be
            // the very fragment we are trying to recover.
            bool clean=p>0&&e<solid.size()&&!edges[p].nl&&!edges[e].nl;
            if(clean){
                auto it=tokens.find(w);if(it!=tokens.end()&&it->second<10000)++it->second;
                if(!prev.empty()&&prevEnd==p&&edges[p].cleanSpace){
                    auto jt=wordSpaces.find(prev+U" "+w);if(jt!=wordSpaces.end()&&jt->second<10000)++jt->second;
                }
                prev=w;prevEnd=e;
            }else prev.clear();
            p=e;
        }
    }
    if(needReference)ref.ensure();
    const auto& refMap=ref.map;
    const auto& refText=ref.text;
    size_t q=0;
    for(size_t k=0;k<proposals.size();++k){
        const auto& p=proposals[k];
        const auto& e=edges[p.index];Separator sep=p.sep;
        const auto& f=pairs[k];
        bool wordProof=false;
        if(!f.l.empty()){
            int intact=tokens[f.l+f.r],left=tokens[f.l],right=tokens[f.r],space=wordSpaces[f.l+U" "+f.r];
            wordProof=!space&&intact>=2&&intact>=2*std::min(left,right)+2&&
                (left==0||right==0)&&!protectedKoreanSpace(f.l,f.r);
        }
        if(p.reference){
            if(refText.size()!=refMap.size())continue;
            while(q<refMap.size()&&refMap[q]<int(e.a-1))++q;
            if(q==refMap.size()||refMap[q]!=int(e.a-1)||refText[q]!=raw[e.a-1])continue;
            size_t j=q+1;bool br=false,gap=false;
            while(j<refText.size()&&ws(refText[j])){br|=refText[j]==U'\n';gap=true;++j;}
            if(j==refText.size()||refMap[j]!=int(e.b)||refText[j]!=raw[e.b]||(br&&!wordProof))continue;
            sep=gap?Separator::Spaced:Separator::Joined;
            if(wordProof)sep=Separator::Joined;
            if(sep==Separator::Spaced&&isKanaHan(raw[e.a-1])&&isKanaHan(raw[e.b])&&raw[e.a]!=U' ')
                sep=Separator::Joined;
            // Only actual lexical evidence may override the reference's
            // separator. Preserve a real grammatical space.
            if(sep==Separator::Spaced&&isHangulSyl(raw[e.a-1])&&isHangulSyl(raw[e.b])){
                S l=repairLast(raw.substr(e.a>24?e.a-24:0,std::min<size_t>(e.a,24)));
                S r=repairFirst(raw.substr(e.b,std::min<size_t>(raw.size()-e.b,24)));
                PhysicalWordEvidence ev{};ev.nearMargin=true;
                if(!protectedKoreanSpace(l,r)&&(derivative(l,r)||physicalWordBoundary(l,r,ev)==PhysicalWordBoundary::Join))
                    sep=Separator::Joined;
            }
        }
        result.push_back({e.a,e.b,sep,!p.reference||wordProof});
    }
    // Exact original punctuation tokens are indivisible. This covers
    // decimals, dotted identifiers and contractions even if the sentence
    // renderer introduces a break where the source had no whitespace.
    for(size_t i=1;i<edges.size();++i){
        const auto& e=edges[i];if(!e.empty)continue;
        C l=solid[i-1],r=solid[i];
        C mark=tokenPunct(l)?l:tokenPunct(r)?r:0;
        if(!mark)continue;
        C x=tokenPunct(l)?(i>=2?solid[i-2]:0):l;
        C y=tokenPunct(r)?(i+1<solid.size()?solid[i+1]:0):r;
        size_t other=tokenPunct(l)?i-1:i+1;
        if(other>=edges.size()||!edges[other].empty)continue;
        if((isAsciiAlpha(x)&&isAsciiAlpha(y))||
           (isDigit(x)&&isDigit(y)&&(mark==U'.'||mark==U'-')))
            result.push_back({e.a,e.b,Separator::Joined,true});
    }
    std::stable_sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.a<b.a;});
    result.erase(std::unique(result.begin(),result.end(),[](const auto& a,const auto& b){return a.a==b.a;}),result.end());
    return result;
}
// A repeated preserve-layout repair must never create a new break inside
// an already connected line. Reconcile only intact anchor pairs from the
// previous stage; this does not modify the first original-source decision.
static void retainConnectedLayout(const S& prev,S& next,std::vector<int>& map,TidyReport& report){
    if(next.size()!=map.size())return;
    S out;std::vector<int> m;out.reserve(next.size());m.reserve(map.size());
    for(size_t i=0;i<next.size();){
        if(!ws(next[i])&&i+1<next.size()&&ws(next[i+1])){
            size_t j=i+1;bool br=false;while(j<next.size()&&ws(next[j])){br|=next[j]==U'\n';++j;}
            int a=map[i],b=j<next.size()?map[j]:-1;
            if(br&&a>=0&&b>a&&size_t(b)<prev.size()&&prev[a]==next[i]&&prev[b]==next[j]){
                bool connected=true;for(int p=a+1;p<b;++p)if(!ws(prev[p])||prev[p]==U'\n'||prev[p]==U'\r'){connected=false;break;}
                if(connected){out+=next[i];m.push_back(a);for(int p=a+1;p<b;++p){out+=prev[p];m.push_back(p);}i=j;
                    ++report.spaceFixes;report.outParas=std::max(0,report.outParas-1);continue;}
            }
        }
        out+=next[i];m.push_back(map[i]);++i;
    }
    next.swap(out);map.swap(m);
}
// Shared structural evidence, restricted to original source gaps. Balanced
// labels and the interior of a broken quotation are not paragraph units.
// For the remaining dense fragments, require the independent sentence
// renderer to confirm the very same two source anchors. Its line layout is
// never copied; standalone headings, record rows and sentence ends survive.
static std::vector<Decision> atomicContinuations(const S& raw,const TidyOptions& opt,BoundaryReference& shared){
    struct G{size_t a,b;int nl;};
    S compact;std::vector<G> edges;std::vector<size_t> cuts;
    compact.reserve(raw.size());edges.reserve(raw.size());
    size_t prev=0;int nl=0;
    for(size_t p=0;p<raw.size();++p){
        if(ws(raw[p])){nl+=raw[p]==U'\n';continue;}
        if(nl&&!compact.empty())cuts.push_back(compact.size());
        compact+=raw[p];edges.push_back({prev,p,nl});prev=p+1;nl=0;
    }
    if(cuts.size()<4)return {};
    std::vector<unsigned char> region(compact.size(),0);
    size_t lo=0,hi=0;int shortCuts=0,blankCuts=0;bool any=false;
    for(size_t i=0;i<compact.size();++i){
        while(hi<cuts.size()&&cuts[hi]<=i+48){
            blankCuts+=edges[cuts[hi]].nl>1;
            if(hi>lo&&cuts[hi]-cuts[hi-1]<=12)++shortCuts;
            ++hi;
        }
        while(lo<hi&&cuts[lo]+48<i){
            blankCuts-=edges[cuts[lo]].nl>1;
            if(lo+1<hi&&cuts[lo+1]-cuts[lo]<=12)--shortCuts;
            ++lo;
        }
        region[i]=hi-lo>=5&&shortCuts>=3&&(blankCuts>=1||shortCuts>=5);any|=region[i]!=0;
    }
    if(!any)return {};
    auto dense=[&](size_t i){return i<region.size()&&region[i]!=0;};
    auto pair=[](C c){
        static constexpr std::u32string_view o=U"([{（［｛【〔〖〘〚〈《＜«‹「『⟦⟨⦅⦃〝⌈⌊“‘";
        // Keep the pairs explicit and positionally aligned.
        static const S closer=U")]}）］｝】〕〗〙〛〉》＞»›」』⟧⟩⦆⦄〟⌉⌋”’";
        auto p=o.find(c);return p==S::npos?C(0):closer[p];
    };
    std::vector<unsigned char> scope(compact.size(),0);
    for(size_t i=0;i<compact.size();++i){
        C close=pair(compact[i]);if(!close||!dense(i))continue;
        bool quote=std::u32string_view(U"“‘「『").find(compact[i])!=S::npos;
        S stack(1,close);bool safe=true,onlyLabel=true;size_t count=0;int breaks=0,blanks=0;
        size_t max=std::min(compact.size(),i+(quote?220:64));
        for(size_t j=i+1;j<max;++j){
            C c=compact[j];breaks+=edges[j].nl>0;blanks+=edges[j].nl>1;
            if(isInvisible(c)||c==U'|'||c==U'='||c==U'\\'){safe=false;break;}
            if(c==stack.back()){
                stack.pop_back();if(!stack.empty())continue;
                bool label=onlyLabel&&count<=24&&breaks>=1&&
                    (edges[i+1].nl||edges[j].nl);
                bool utterance=quote&&breaks>=3&&(blanks||breaks>=5);
                if(safe&&(label||utterance))for(size_t k=i+1;k<=j;++k){
                    if(label&&(pair(compact[k-1])||compact[k]==c||
                       pair(compact[k])||detachedCloser(compact[k-1])||detachedCloser(compact[k])))
                        scope[k]=2;
                    else if(label&&isKanaHan(compact[k-1])&&isKanaHan(compact[k]))scope[k]=2;
                    else if(utterance)scope[k]=std::max<unsigned char>(scope[k],1);
                }
                break;
            }
            if(C e=pair(c)){if(stack.size()>=8){safe=false;break;}stack+=e;continue;}
            if(c!=U'\''&&c!=U'’'&&(detachedCloser(c)||std::u32string_view(U"⟧⟩⦆⦄〟⌉⌋”").find(c)!=S::npos)){safe=false;break;}
            ++count;
            if(!isKanaHan(c)&&!isHangulSyl(c)&&!isDigit(c))onlyLabel=false;
            if(!quote&&!onlyLabel)break;
        }
    }
    struct Want{size_t i;bool exact,quote;};std::vector<Want> wanted;
    for(size_t k=0;k<cuts.size();++k){
        size_t i=cuts[k];auto e=edges[i];C l=compact[i-1],r=compact[i];
        if(e.nl>1&&opt.blankMode!=0)continue;
        if(isInvisible(l)||isInvisible(r))continue;
        if(scope[i]==2){wanted.push_back({i,true,false});continue;}
        if(scope[i]==1&&isHangulSyl(l)&&isHangulSyl(r)){
            S a=repairLast(raw.substr(e.a>24?e.a-24:0,std::min<size_t>(e.a,24)));
            S b=repairFirst(raw.substr(e.b,std::min<size_t>(raw.size()-e.b,24)));
            if(!a.empty()&&!b.empty()&&!protectedKoreanSpace(a,b)&&!physicalFreeNominal(b)&&
               !repairVerbStem(a)&&repairVerbStem(a+b)){
                wanted.push_back({i,true,false});continue;
            }
        }
        if(!dense(i))continue;
        size_t a=k?cuts[k-1]:0,b=k+1<cuts.size()?cuts[k+1]:compact.size();
        if(i-a>64||b-i>64||std::min(i-a,b-i)>20)continue;
        bool inlineToken=(isDigit(l)&&r==U'.'&&i+1<compact.size()&&isDigit(compact[i+1]))||
            (l==U'.'&&i>=2&&isDigit(compact[i-2])&&isDigit(r))||
            (l==U'.'&&i>=2&&isAsciiAlpha(compact[i-2])&&isAsciiAlpha(r)&&i+1<compact.size()&&compact[i+1]==U'.');
        bool punctuation=std::u32string_view(U",，、;；:：”’」』）)]】〕〉》").find(r)!=S::npos;
        bool body=(compatible(l,r)||(letter(l)&&punctuation)||(opening(l)&&letter(r))||inlineToken||
            (scope[i]==1&&sentenceEnd(l)&&letter(r)));
        if(!body||(!scope[i]&&sentenceEnd(l)&&!inlineToken&&!punctuation))continue;
        S left=compact.substr(a,i-a),right=compact.substr(i,b-i);
        if(left.empty()||right.empty()||left.find_first_of(U"|=<>\\")!=S::npos||right.find_first_of(U"|=<>\\")!=S::npos)continue;
        // Use actual rows for structural/list/quote detection, rather than
        // the stripped string (which no longer carries ordinary spaces).
        auto row=[&](size_t x,size_t y){while(x<y&&ws(raw[x]))++x;while(y>x&&ws(raw[y-1]))--y;return raw.substr(x,y-x);};
        S t=row(edges[a].b,e.a),u=row(e.b,b==compact.size()?raw.size():edges[b].a);
        if(t.empty()||u.empty()||isTableRow(t)||isTableRow(u)||isFieldLine(t)||isFieldLine(u)||
           isDashFramed(t)||isDashFramed(u)||isListItemStart(u)||continuation_repair::shift(u)||
           (!scope[i]&&(continuation_repair::quoteEnd(t)||continuation_repair::quoteStart(u))))continue;
        if(!scope[i]&&((i-a==1&&b-i==1&&!inlineToken)||isHeading(t,widthOf(t))||isHeading(u,widthOf(u))||
           (e.nl>1&&(continuation_repair::quoteStart(t)||continuation_repair::quoteEnd(u)))))continue;
        wanted.push_back({i,false,scope[i]==1});
    }
    // An exact balanced short label has no space around its paired marks;
    // otherwise retain an independent reference as a necessary condition.
    std::vector<int> refMap;S ref;
    if(std::any_of(wanted.begin(),wanted.end(),[](const Want& w){return !w.exact;})){
        TidyOptions o=opt;o.splitMode=1;o.blankMode=0;o.shortProgressiveRepair=false;
        ref=tidyBoundaryOnce(raw,o,nullptr,&refMap,&shared);
    }
    std::vector<Decision> result;size_t p=0;
    for(auto w:wanted){auto e=edges[w.i];
        if(w.exact){result.push_back({e.a,e.b,Separator::Joined,true});continue;}
        if(ref.size()!=refMap.size())continue;
        while(p<ref.size()&&refMap[p]<int(e.a-1))++p;
        if(p==ref.size()||refMap[p]!=int(e.a-1)||ref[p]!=raw[e.a-1])continue;
        size_t q=p+1;bool line=false,gap=false;
        while(q<ref.size()&&ws(ref[q])){line|=ref[q]==U'\n';gap=true;++q;}
        if(q==ref.size()||line||refMap[q]!=int(e.b)||ref[q]!=raw[e.b])continue;
        // The reference does not authorize a spelling change of an already
        // joined boundary. Only the exact internal label may do that.
        if(w.quote&&gap&&isHangulSyl(raw[e.a-1])&&isHangulSyl(raw[e.b])){
            S l=repairLast(raw.substr(e.a>24?e.a-24:0,std::min<size_t>(e.a,24)));
            S r=repairFirst(raw.substr(e.b,std::min<size_t>(raw.size()-e.b,24)));
            if(!l.empty()&&!r.empty()&&!protectedKoreanSpace(l,r)&&!physicalFreeNominal(r)&&
               !repairVerbStem(l)&&repairVerbStem(l+r)){
                result.push_back({e.a,e.b,Separator::Joined,true});continue;
            }
        }
        if(gap&&std::u32string_view(U",，、;；:：").find(raw[e.b])!=S::npos)gap=false;
        result.push_back({e.a,e.b,gap?Separator::Spaced:Separator::Joined,false});
    }
    // Inline whitespace corruption is a different problem from paragraph
    // inference. Only exact repeated context, with a competing clean
    // spelling veto, may change normal-looking separators here. This learns
    // from the original file, not a fixed vocabulary or formatted output.
    constexpr size_t span=7;
    struct Counts{int joint=0,space=0;};
    std::unordered_map<std::u32string_view,Counts> forms;
    const std::u32string_view formText(compact);
    std::vector<size_t> candidates;
    for(size_t i=span;i+span<=compact.size();++i){
        auto e=edges[i];if(scope[i]==2||e.nl>1&&opt.blankMode!=0)continue;
        C l=compact[i-1],r=compact[i];
        bool word=(isHangulSyl(l)&&isHangulSyl(r))||(isAsciiAlpha(l)&&isAsciiAlpha(r));
        bool decimal=(l==U'.'&&i>=2&&isDigit(compact[i-2])&&isDigit(r))||
            (r==U'.'&&i+1<compact.size()&&isDigit(l)&&isDigit(compact[i+1]));
        bool abbreviation=l==U'.'&&i>=2&&isAsciiAlpha(compact[i-2])&&isDigit(r);
        bool labelParticle=std::u32string_view(U")）]］】〕〉》」』").find(l)!=S::npos&&isHangulSyl(r)&&
            repairParticle(repairFirst(raw.substr(e.b,std::min<size_t>(raw.size()-e.b,14))));
        bool boundPunctuation=(letter(l)&&(opening(r)||closing(r)))||(opening(l)&&letter(r))||
             (l==U'\''&&isAsciiAlpha(r))||(l==U'.'&&std::u32string_view(U",;:").find(r)!=S::npos)||
             (std::u32string_view(U",，、").find(l)!=S::npos&&letter(r));
        if(!word&&!decimal&&!abbreviation&&!labelParticle&&!boundPunctuation)continue;
        if(!dense(i)){
            // Repeated, independently witnessed spelling may repair an
            // intermittent cut in a mixed-width damaged region. No ordinary
            // isolated blank paragraph qualifies merely because of repetition.
            if(!e.nl)continue;
            auto a=std::lower_bound(cuts.begin(),cuts.end(),i>65?i-65:0);
            auto b=std::upper_bound(cuts.begin(),cuts.end(),i+65);
            if(b-a<3)continue;
            bool small=false;for(auto j=a+1;j!=b;++j)small|=*j-*(j-1)<=20;
            if(!small)continue;
        }
        if(e.nl){
            if(sentenceEnd(l)&&!decimal&&!abbreviation&&!labelParticle&&
               !(l==U'.'&&std::u32string_view(U",;:").find(r)!=S::npos))continue;
            size_t a=e.a;while(a&&raw[a-1]!=U'\n')--a;
            size_t b=e.b;while(b<raw.size()&&raw[b]!=U'\n')++b;
            S t=raw.substr(a,e.a-a),u=raw.substr(e.b,b-e.b);
            while(!t.empty()&&ws(t.front()))t.erase(t.begin());
            while(!t.empty()&&ws(t.back()))t.pop_back();
            while(!u.empty()&&ws(u.back()))u.pop_back();
            if(t.empty()||u.empty()||t.find_first_of(U"|=<>\\")!=S::npos||u.find_first_of(U"|=<>\\")!=S::npos||
               isTableRow(t)||isTableRow(u)||isFieldLine(t)||isFieldLine(u)||isDashFramed(t)||isDashFramed(u)||
               isListItemStart(u)||continuation_repair::shift(u))continue;
            if(!labelParticle&&!abbreviation&&!decimal&&e.nl>1&&
                ((continuation_repair::quoteStart(t)&&continuation_repair::quoteEnd(u)&&scope[i]!=1)||
                 continuation_repair::quoteEnd(t)||continuation_repair::quoteStart(u)))continue;
        }
        // For a potential missing word separator, require a locally
        // space-starved run; ordinary intact words are not candidates.
        if(e.a==e.b&&word){
            int missing=0;for(size_t j=i-span+1;j<i+span;++j)missing+=edges[j].a==edges[j].b;
            if(missing<2*int(span)-2)continue;
        }
        // Both physical cuts and damaged inline separators use the same
        // original-context vote, independent of output paragraph layout.
        if(forms.size()>=65536)break;
        forms.emplace(formText.substr(i-span,span*2),Counts{});candidates.push_back(i);
    }
    if(!forms.empty())for(size_t i=span;i+span<=compact.size();++i){
        auto it=forms.find(formText.substr(i-span,span*2));if(it==forms.end())continue;
        bool safe=true,space=false;
        for(size_t j=i-span+1;j<i+span;++j){
            if(j==i)continue;auto e=edges[j];
            if(e.nl||(e.a!=e.b&&(e.b-e.a!=1||raw[e.a]!=U' '))||isInvisible(compact[j])){safe=false;break;}
            space|=e.a!=e.b;
        }
        if(!safe||!space)continue;
        auto e=edges[i];if(e.a==e.b)++it->second.joint;
        else if(!e.nl&&e.b-e.a==1&&raw[e.a]==U' ')++it->second.space;
    }
    for(size_t i:candidates){
        auto e=edges[i];auto v=forms[formText.substr(i-span,span*2)];
        bool join=v.joint>v.space;int yes=join?v.joint:v.space,no=join?v.space:v.joint;
        if(yes<3||yes<3*no+2)continue;
        if(join&&e.a==e.b||!join&&e.a!=e.b&&!e.nl&&e.b-e.a==1&&raw[e.a]==U' ')continue;
        C l=compact[i-1],r=compact[i];
        if(isHangulSyl(l)&&isHangulSyl(r)&&join){
            S a=repairLast(raw.substr(e.a>24?e.a-24:0,std::min<size_t>(e.a,24)));
            S b=repairFirst(raw.substr(e.b,std::min<size_t>(raw.size()-e.b,24)));
            if(protectedKoreanSpace(a,b)||physicalFreeNominal(a)&&physicalFreeNominal(b))continue;
        }
        result.push_back({e.a,e.b,join?Separator::Joined:Separator::Spaced,true});
    }
    std::stable_sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.a!=b.a?a.a<b.a:a.strongWord>b.strongWord;});
    result.erase(std::unique(result.begin(),result.end(),[](const auto& a,const auto& b){return a.a==b.a;}),result.end());
    return result;
}
static void reconcile(const S& raw,const std::vector<Decision>& plan,S& out,std::vector<int>& map,TidyReport& report){
    if(plan.empty()||out.size()!=map.size())return;
    S text;std::vector<int> newMap;text.reserve(out.size());newMap.reserve(map.size());
    size_t k=0;
    for(size_t i=0;i<out.size();){
        while(k<plan.size()&&int(plan[k].a-1)<map[i])++k;
        if(k<plan.size()&&map[i]==int(plan[k].a-1)&&out[i]==raw[plan[k].a-1]){
            auto e=plan[k];size_t j=i+1;int nl=0;bool gap=false;
            while(j<out.size()&&ws(out[j])){nl+=out[j]==U'\n';gap=true;++j;}
            bool wantSpace=e.separator==Separator::Spaced;
            if(j<out.size()&&map[j]==int(e.b)&&out[j]==raw[e.b]&&
               (nl||((gap!=wantSpace)&&e.strongWord))){
                text+=out[i];newMap.push_back(map[i]);
                if(wantSpace){text+=U' ';newMap.push_back(int(e.a));}
                i=j;++report.spaceFixes;
                if(nl){report.joined=true;report.outParas=std::max(0,report.outParas-1);}
                continue;
            }
        }
        text+=out[i];newMap.push_back(map[i]);++i;
    }
    out.swap(text);map.swap(newMap);
}
} // namespace source_witness


static bool regularParagraphLayout(const S& text){
    auto p=sourceLayoutProfile(text);
    if(p.rows<100||p.completed*100LL<p.rows*80LL||
       p.blank*100LL<p.rows*45LL||p.padded*100LL>p.rows*25LL)return false;
    for(auto q:p.widths){
        int count=0;
        for(auto it=p.widths.lower_bound(q.first-2);it!=p.widths.end()&&it->first<=q.first+2;++it)count+=it->second;
        if(count*100LL>=p.rows*30LL)return false;
    }
    return true;
}
// 이 크기(글자 수) 이상이면 서로 독립인 분석을 동시에 계산 (결과는 같고 시간만 줄어듦)
static constexpr size_t kParallelChars=60000;
static std::u32string tidyProcessImpl(const std::u32string& inRaw,const TidyOptions& opt,TidyReport* rep,std::vector<int>* outMap,bool finish,bool repeat=true){
    // Explicit textual transformations and manual spacing are intentionally
    // not idempotent (e.g. user replacement a -> aa). Never replay them.
    const bool automatic=opt.shortProgressiveRepair&&opt.joinMode==0&&opt.spaceMode==0&&opt.collapseSp&&
        !opt.removeJunk&&!opt.chapNorm&&!opt.titleMark&&!opt.quoteMode&&!opt.ellipsisMode&&!opt.stripHanja&&
        !opt.fullToHalf&&opt.sceneMode!=1&&opt.replaces.empty()&&opt.regexReplaces.empty()&&
        opt.deleteLines.empty()&&opt.regexDeleteLines.empty();
    if(!automatic||inRaw.empty()||inRaw.size()>=size_t(INT_MAX))return tidyBoundaryOnce(inRaw,opt,rep,outMap);
    struct State{S text;std::vector<int> map;TidyReport report;};
    std::vector<source_boundary::Decision> sourcePlan,witnessed,atoms,flow;
    State first;
    {
        // 서로 독립인 분석 넷(원문 경계·참고 경계·짧은 이음·첫 정리)을 동시에 계산함.
        // 모두 같은 원문과 옵션만 보는 계산이고, 참고 정리본·기억 캐시도 저마다 따로 두므로
        // 차례로 계산할 때와 결과가 글자 하나까지 같음. 작은 글은 그대로 차례로 계산.
        BoundaryReference ref{inRaw,opt},refAtoms{inRaw,opt},refFirst{inRaw,opt};
        auto runAtoms=[&]{atoms=source_witness::atomicContinuations(inRaw,opt,refAtoms);};
        auto runFirst=[&]{first.text=tidyBoundaryOnce(inRaw,opt,&first.report,&first.map,&refFirst);};
        auto runMain=[&]{
            sourcePlan=source_boundary::collect(inRaw);
            witnessed=source_witness::collect(inRaw,opt,ref);
            // Source recovery is independent of paragraph formatting. Collect
            // once from the immutable input, not from a selected output layout.
            flow=source_boundary::paragraphFlow(inRaw,opt,ref);
        };
        if(inRaw.size()<kParallelChars){runMain();runAtoms();runFirst();}
        else{
            std::exception_ptr errAtoms,errFirst;
            std::thread ta([&]{TidyMemoScope memo;try{runAtoms();}catch(...){errAtoms=std::current_exception();}});
            std::thread tf([&]{TidyMemoScope memo;try{runFirst();}catch(...){errFirst=std::current_exception();}});
            std::exception_ptr errMain;
            try{runMain();}catch(...){errMain=std::current_exception();}
            ta.join();tf.join();
            if(errMain)std::rethrow_exception(errMain);
            if(errAtoms)std::rethrow_exception(errAtoms);
            if(errFirst)std::rethrow_exception(errFirst);
        }
    }
    for(auto e:flow){
        // A real sentence ending belongs to the layout stage. Only
        // unfinished physical lines qualify as mode-independent repairs.
        if(source_witness::sentenceEnd(inRaw[e.a-1])||
           source_witness::opening(inRaw[e.b])){
            // A fixed-width physical line can land on the last character
            // of a sentence. Preserve the established paragraph-flow
            // decision here; sentence rendering is free to break it.
            if(opt.splitMode==2)sourcePlan.push_back(e);
            continue;
        }
        if(e.separator==source_boundary::Separator::Joined){
            // A complete object-marked nominal is already a word.
            S l=repairLast(inRaw.substr(e.a>24?e.a-24:0,std::min<size_t>(e.a,24)));
            S r=repairFirst(inRaw.substr(e.b,std::min<size_t>(inRaw.size()-e.b,24)));
            bool object=l.size()>2&&(l.back()==U'을'||l.back()==U'를')&&
                (repairLex(l.substr(0,l.size()-1))&1)&&!r.empty()&&
                !repairWordShape(l+r)&&!clausePredicateWord(l+r);
            if(object)continue;
            // A layout witness alone does not establish an unspaced
            // compound. Retain the earlier sentence-path inference for
            // ambiguous boundaries, but use shared exact evidence in
            // every layout and never overwrite a plausible existing space.
            if(opt.splitMode==1)e.strongWord=true;
        }
        if(e.strongWord||e.separator==source_boundary::Separator::Spaced)
            atoms.push_back(e);
        sourcePlan.push_back(e);
    }
    // 낱말 사이 띄어쓰기가 하나도 없는 줄에는 띄어쓰기를 새로 넣지 않음 (v2.8.3: 일부만 띄면 더 어색함, 원문 그대로)
    {
        auto spacelessAt=[&](size_t p){
            // 그 자리가 든 문장(줄 안에서 문장 끝 부호 사이)만 봄
            auto stop=[](C c){return c==U'\n'||isTermChar(c);};
            size_t a=p,b=p;while(a>0&&!stop(inRaw[a-1]))--a;while(b<inRaw.size()&&!stop(inRaw[b]))++b;
            while(a<b&&isWS(inRaw[a]))++a;while(b>a&&isWS(inRaw[b-1]))--b;
            int ko=0;for(size_t k=a;k<b;++k){if(isWS(inRaw[k]))return false;ko+=isHangulSyl(inRaw[k]);}
            return ko>=10;
        };
        auto insertsSpace=[&](const source_boundary::Decision& e){
            return e.a==e.b&&e.separator==source_boundary::Separator::Spaced&&e.a<inRaw.size()&&spacelessAt(e.a);
        };
        for(auto* v:{&sourcePlan,&witnessed,&atoms})v->erase(std::remove_if(v->begin(),v->end(),insertsSpace),v->end());
    }
    std::stable_sort(sourcePlan.begin(),sourcePlan.end(),[](const auto& a,const auto& b){return a.a<b.a;});
    sourcePlan.erase(std::unique(sourcePlan.begin(),sourcePlan.end(),[](const auto& a,const auto& b){return a.a==b.a;}),sourcePlan.end());
    auto space=[](C c){return isWS(c)||c==U'\n'||c==U'\r';};
    if(repeat&&first.text!=inRaw&&boundary_settlement::hasDocumentContext(first.text,space)){
        auto step=[&](const State& prev,State& next){
            next.text=tidyBoundaryOnce(prev.text,opt,&next.report,&next.map);
            if(!boundary_settlement::sameContent(prev.text,next.text,space)||
               next.map.size()!=next.text.size()||prev.map.size()!=prev.text.size())return false;
            for(size_t i=0;i<next.map.size();++i){
                int& p=next.map[i];if(p<0||size_t(p)>prev.text.size())return false;
                if(!space(next.text[i])&&(size_t(p)>=prev.text.size()||prev.text[p]!=next.text[i]))return false;
                p=size_t(p)==prev.text.size()?int(inRaw.size()):prev.map[p];
            }
            auto stage=next.report;next.report=prev.report;
            next.report.outParas=stage.outParas;next.report.spaceFixes+=stage.spaceFixes;
            next.report.joined|=stage.joined;next.report.sceneBreaks=stage.sceneBreaks;
            return true;
        };
        first=boundary_settlement::settle(std::move(first),step);
    }
    const int beforeSource=first.report.spaceFixes;
    source_boundary::reconcile(inRaw,sourcePlan,first.text,first.map,first.report);
    const int beforeWitness=first.report.spaceFixes;
    source_witness::reconcile(inRaw,witnessed,first.text,first.map,first.report);
    std::stable_sort(atoms.begin(),atoms.end(),[](const auto& a,const auto& b){return a.a<b.a;});
    atoms.erase(std::unique(atoms.begin(),atoms.end(),[](const auto& a,const auto& b){return a.a==b.a;}),atoms.end());
    source_witness::reconcile(inRaw,atoms,first.text,first.map,first.report);
    // A severely fragmented document may expose additional genuine
    // continuations only after the first set of proved cuts is repaired.
    // Reuse the existing bounded, content- and map-checked settlement
    // only for substantial new repairs. Ordinary prose and small fixes
    // retain their exact one-pass result; never replay manual options.
    if(repeat&&finish&&(first.report.spaceFixes-beforeWitness>=8||
       (opt.splitMode==2&&first.report.spaceFixes>beforeSource))&&
       (boundary_settlement::hasDocumentContext(first.text,space)||
        (opt.splitMode==2&&boundary_settlement::hasDocumentContext(inRaw,space)))){
        auto step=[&](const State& prev,State& next){
            next.text=tidyProcessImpl(prev.text,opt,&next.report,&next.map,false);
            if(opt.splitMode==2)source_witness::retainConnectedLayout(prev.text,next.text,next.map,next.report);
            if(!boundary_settlement::sameContent(prev.text,next.text,space)||
               next.map.size()!=next.text.size()||prev.map.size()!=prev.text.size())return false;
            for(size_t i=0;i<next.map.size();++i){
                int& p=next.map[i];if(p<0||size_t(p)>prev.text.size())return false;
                if(!space(next.text[i])&&(size_t(p)>=prev.text.size()||prev.text[p]!=next.text[i]))return false;
                p=size_t(p)==prev.text.size()?int(inRaw.size()):prev.map[p];
            }
            auto stage=next.report;next.report=prev.report;
            next.report.outParas=stage.outParas;next.report.spaceFixes+=stage.spaceFixes;
            next.report.joined|=stage.joined;next.report.sceneBreaks=stage.sceneBreaks;
            return true;
        };
        first=boundary_settlement::settle(std::move(first),step);
    }
    if(rep)*rep=first.report;
    if(outMap)*outMap=std::move(first.map);
    return std::move(first.text);
}

// Final presentation for the user-selected original-paragraph layout.
// Reuse the exact same sentence units, ellipsis and dialogue formatter as
// sentence mode. Do not let it create or normalize blank paragraph gaps.
static void formatPreservedParagraphs(S& text,std::vector<int>& map,const TidyOptions& opt,const TidyReport& report){
    if(text.empty()||text.size()!=map.size()||report.listLike)return;
    auto series=chapseries::detect(text);
    TM result;result.t.reserve(text.size());result.m.reserve(map.size());
    int carry=0;
    for(size_t a=0;a<text.size();){
        size_t b=text.find(U'\n',a);if(b==S::npos)b=text.size();
        TM row;row.t=text.substr(a,b-a);row.m.assign(map.begin()+a,map.begin()+b);
        S v=visText(row.t);size_t lead=0;
        while(lead<row.t.size()&&isWS(row.t[lead]))++lead;
        S visible=visText(row.t.substr(lead));
        const bool blank=visible.empty();
        const bool structure=blank||isSymbolLine(visible)||isHeading(visible,widthOf(visible))||
            series.match(visible)||chapseries::endMarker(visible)||isTableRow(visible)||isListItemStart(visible)||
            isDashFramed(visible);
        if(structure){result.add(row);if(blank)carry=0;}
        else{
            TM body=row.sub(lead,row.t.size()-lead);
            auto units=splitUnits(body,carry);
            std::vector<TM> preSp;bool havePre=false;
            if(units.size()==1&&visible.size()>=kLongSpeechKo&&visible.size()<kLongSpeech){
                preSp=splitLongSpeech(units[0],carry);havePre=true;
            }
            if(units.size()<=1&&!(visible.size()>=kLongSpeech||(havePre&&preSp.size()>1)))result.add(row);
            else{
                auto pieces=formatSentencePieces(units,visible,carry,false,false,preSp,havePre);
                if(pieces.size()<=1)result.add(row);
                else{
                    for(size_t i=0;i<pieces.size();++i){
                        auto& piece=pieces[i];
                        if(i)result.add(U'\n',piece.x.first());
                        if(lead&&(i==0||opt.indent!=0))result.add(row.sub(0,lead));
                        result.add(piece.x);
                    }
                }
            }
            std::vector<char> roles;int endQ=0;encloseRoles(v,carry,roles,endQ);carry=endQ;
        }
        if(b<text.size())result.add(U'\n',map[b]);
        a=b==text.size()?b:b+1;
    }
    auto ws=[](C c){return isWS(c)||c==U'\r'||c==U'\n';};
    if(result.t.size()==result.m.size()&&boundary_settlement::sameContent(text,result.t,ws)){
        text.swap(result.t);map.swap(result.m);
    }
}

// A final sentence layout may expose additional genuine cuts in a heavily
// fragmented file. Converge only automatic cleanup and keep established
// paragraph separators: do not normalize the author's paragraph distance.
static bool preserveParagraphGaps(const S& prev,const S& next){
    auto ws=[](C c){return isWS(c)||c==U'\r'||c==U'\n';};
    size_t a=0,b=0;C l=0;
    while(a<prev.size()||b<next.size()){
        size_t ga=0,gb=0;
        while(a<prev.size()&&ws(prev[a]))ga+=prev[a++]==U'\n';
        while(b<next.size()&&ws(next[b]))gb+=next[b++]==U'\n';
        C r=a<prev.size()?prev[a]:0;
        // Leading/trailing blank lines and substantial scene gaps are
        // original layout. A complete sentence followed by another word
        // also protects a paragraph; abbreviated numbers can be inline.
        if(ga!=gb&&((ga>=2&&(!l||!r||ga>8||
           (isTermChar(l)&&isLetterDigit(r)&&!isDigit(r))))||gb>=2))return false;
        if(a==prev.size()||b==next.size())return a==prev.size()&&b==next.size();
        if(prev[a]!=next[b])return false;
        l=prev[a];++a;++b;
    }
    return true;
}
// [끊긴 줄: 합치지 않음] (v2.8.3): 원문의 줄바꿈·빈 줄은 그대로 두고 공백만 정리함
// - 줄 앞뒤 공백(전각 포함)·탭을 지우고, 줄 안의 연속 공백·탭은 한 칸으로 ([공백·문장부호 다듬기]가 켜졌을 때)
// - 공백만 있는 줄은 빈 줄로. 줄을 합치거나 문장마다 새로 나누지 않음. 보이지 않는 글자는 그대로 둠
// 글자를 바꾸는 옵션(따옴표·말줄임표·한자·쪽 번호 제거·찾아 바꾸기·제목 꾸밈·들여쓰기)을 함께 고르면 기존 처리를 씀
static bool keepLinesOnly(const TidyOptions& o){
    return o.joinMode==1&&!o.removeJunk&&!o.chapNorm&&!o.titleMark&&!o.quoteMode&&!o.ellipsisMode&&!o.stripHanja&&
           !o.fullToHalf&&o.indent==0&&o.replaces.empty()&&o.regexReplaces.empty()&&o.deleteLines.empty()&&o.regexDeleteLines.empty();
}
static std::u32string tidyKeepLines(const std::u32string& in,const TidyOptions& opt,TidyReport* rep,std::vector<int>* outMap){
    std::u32string out;std::vector<int> map;out.reserve(in.size());if(outMap)map.reserve(in.size());
    TidyReport r;int paras=0;bool prevBlank=true;
    for(size_t a=0;a<=in.size();){
        size_t b=in.find(U'\n',a);bool last=b==std::u32string::npos;if(last)b=in.size();
        size_t e=b;if(e>a&&in[e-1]==U'\r')--e;
        size_t x=a,y=e;
        while(x<y&&isWS(in[x]))++x;
        while(y>x&&isWS(in[y-1]))--y;
        ++r.inLines;
        bool content=false;for(size_t k=x;k<y;++k)if(!isInvisible(in[k])){content=true;break;}
        if(content){++r.textLines;if(prevBlank)++paras;prevBlank=false;}else prevBlank=true;
        for(size_t k=x;k<y;){
            if(isWS(in[k])&&opt.collapseSp){
                size_t q=k;while(q<y&&isWS(in[q]))++q;
                out+=U' ';if(outMap)map.push_back(int(k));
                if(q-k>1||in[k]!=U' ')++r.spaceFixes;
                k=q;continue;
            }
            out+=in[k];if(outMap)map.push_back(int(k));++k;
        }
        if(x>a||y<e)++r.spaceFixes;
        if(last)break;
        out+=U'\n';if(outMap)map.push_back(int(b));
        a=b+1;
    }
    r.outParas=paras;
    if(rep)*rep=r;
    if(outMap)*outMap=std::move(map);
    return out;
}
static std::u32string tidyProcessCore(const std::u32string& inRaw,const TidyOptions& opt,TidyReport* rep,std::vector<int>* outMap){
    if(keepLinesOnly(opt))return tidyKeepLines(inRaw,opt,rep,outMap);
    TidyMemoScope scope;
    // Do not cut iterative reconstruction for highly damaged documents or
    // explicit user transformations. Established source layout only needs
    // a full source-boundary analysis, not repeated re-interpretation.
    const bool automaticLayout=opt.shortProgressiveRepair&&opt.joinMode==0&&opt.spaceMode==0&&opt.collapseSp&&
        !opt.removeJunk&&!opt.chapNorm&&!opt.titleMark&&!opt.quoteMode&&!opt.ellipsisMode&&!opt.stripHanja&&
        !opt.fullToHalf&&opt.sceneMode!=1&&opt.replaces.empty()&&opt.regexReplaces.empty()&&
        opt.deleteLines.empty()&&opt.regexDeleteLines.empty();
    const bool repeat=!(automaticLayout&&(opt.splitMode!=2||opt.preserveSentenceLayout)&&regularParagraphLayout(inRaw));
    if(opt.splitMode!=2||!opt.shortProgressiveRepair||!opt.preserveSentenceLayout||opt.joinMode!=0)
        return tidyProcessImpl(inRaw,opt,rep,outMap,true,repeat);
    struct State{S text;std::vector<int> map;TidyReport report;};
    State first;first.text=tidyProcessImpl(inRaw,opt,&first.report,&first.map,true,repeat);
    const size_t linesBefore=std::count(first.text.begin(),first.text.end(),U'\n');
    formatPreservedParagraphs(first.text,first.map,opt,first.report);
    const size_t linesAfter=std::count(first.text.begin(),first.text.end(),U'\n');
    if(!repeat&&linesAfter>linesBefore)formatPreservedParagraphs(first.text,first.map,opt,first.report);
    auto space=[](C c){return isWS(c)||c==U'\n'||c==U'\r';};
    // Never replay explicit textual transformations. A clean layout or
    // short excerpt is finished by the formatter alone.
    const bool automatic=opt.spaceMode==0&&opt.collapseSp&&!opt.removeJunk&&!opt.chapNorm&&!opt.titleMark&&
        !opt.quoteMode&&!opt.ellipsisMode&&!opt.stripHanja&&!opt.fullToHalf&&opt.sceneMode!=1&&
        opt.replaces.empty()&&opt.regexReplaces.empty()&&opt.deleteLines.empty()&&opt.regexDeleteLines.empty();
    if(repeat&&automatic&&first.report.joined&&linesAfter>linesBefore&&
       boundary_settlement::hasDocumentContext(first.text,space)){
        auto step=[&](const State& prev,State& next){
            next.text=tidyProcessImpl(prev.text,opt,&next.report,&next.map,true);
            formatPreservedParagraphs(next.text,next.map,opt,next.report);
            if(!preserveParagraphGaps(prev.text,next.text)||next.map.size()!=next.text.size()||
               prev.map.size()!=prev.text.size())return false;
            for(size_t i=0;i<next.map.size();++i){
                int& p=next.map[i];if(p<0||size_t(p)>prev.text.size())return false;
                if(!space(next.text[i])&&(size_t(p)>=prev.text.size()||prev.text[p]!=next.text[i]))return false;
                p=size_t(p)==prev.text.size()?int(inRaw.size()):prev.map[p];
            }
            auto stage=next.report;next.report=prev.report;
            next.report.outParas=stage.outParas;next.report.spaceFixes+=stage.spaceFixes;
            next.report.joined|=stage.joined;next.report.sceneBreaks=stage.sceneBreaks;
            return true;
        };
        first=boundary_settlement::settle(std::move(first),step);
    }
    if(rep)*rep=first.report;
    if(outMap)*outMap=std::move(first.map);
    return std::move(first.text);
}
// 태그 줄과 이어지는 본문 사이에 빈 줄 하나 (v2.11.0). [작품 소개] 칸 안팎, [문단 사이: 줄바꿈만]에서도 같음.
// 이미 빈 줄이 있으면 그대로, 다음 줄이 다른 항목("작가 : …")·정보 줄("원문 정보 · …")·표지([소개 끝])·기호 줄이면 넣지 않음
void TidyTagGaps(std::u32string& text,std::vector<int>* map,bool blank){
    if(map&&map->size()!=text.size())return;
    auto bodyLine=[](const S& t){
        S v=visText(t);
        size_t a=0,b=v.size();
        while(a<b&&isWS(v[a]))++a;
        while(b>a&&isWS(v[b-1]))--b;
        if(a==b)return false;
        v=v.substr(a,b-a);
        if(isTagLine(v)||isSymbolLine(v)||isDashFramed(v)||isTableRow(v)||isListItemStart(v)||(isBrOpen(v[0])&&isBrClose(v.back())))return false;
        for(size_t k=1;k<v.size()&&k<=12;++k){   // "작가 : 홍길동" "원문 정보 · …"
            if(isOpenQuote(v[k])||isTermChar(v[k])||v[k]==U',')break;
            if((v[k]==U':'||v[k]==0xFF1A)&&!(k+1<v.size()&&isDigit(v[k-1])&&isDigit(v[k+1])))return isTermChar(v.back());
            if(v[k]==0xB7&&isWS(v[k-1])&&k+1<v.size()&&isWS(v[k+1]))return false;
        }
        return true;
    };
    std::vector<size_t> at;
    // 예전에 태그와 본문이 한 줄로 붙어 버린 곳을 다시 나눔 ("#성장 #어두움이 소설은 …")
    for(size_t a=0;a<text.size();){
        size_t b=text.find(U'\n',a);if(b==S::npos)b=text.size();
        S v;std::vector<size_t> at;
        for(size_t i=a;i<b;++i)if(!isInvisible(text[i])&&text[i]!=U'\r'){v+=text[i];at.push_back(i);}
        if(size_t c=tag_line::glued(v)){
            size_t e=at[c],p=e;while(p>a&&isWS(text[p-1]))--p;
            const int from=map?(*map)[p<e?p:p-1]:0;
            text.replace(p,e-p,U"\n\n");
            if(map){map->erase(map->begin()+long(p),map->begin()+long(e));map->insert(map->begin()+long(p),2,from);}
            b=p+1;
        }
        a=b+1;
    }
    if(!blank)return;
    size_t a=0;
    S prev;bool tag=false;
    while(a<=text.size()){
        size_t b=text.find(U'\n',a);if(b==S::npos)b=text.size();
        S line=text.substr(a,b-a);
        const bool now=isTagLine(line),more=tag&&!now&&isTagMore(prev,line);
        if(tag&&!now&&!more&&bodyLine(line))at.push_back(a);
        tag=now||more;prev=std::move(line);
        a=b+1;
    }
    for(size_t k=at.size();k--;){
        text.insert(at[k],1,U'\n');
        if(map)map->insert(map->begin()+long(at[k]),(*map)[at[k]-1]);
    }
}
std::u32string TidyProcess(const std::u32string& inRaw,const TidyOptions& opt,TidyReport* rep,std::vector<int>* outMap){
    S out=tidyProcessCore(inRaw,opt,rep,outMap);
    // 원문의 줄 간격을 지키는 두 옵션에서는 합쳐지는 것만 막고 빈 줄은 넣지 않음. [원문 문단 유지]는 이미 붙은 줄만 나눔
    if(opt.joinMode!=1)TidyTagGaps(out,outMap,opt.splitMode!=2);
    return out;
}

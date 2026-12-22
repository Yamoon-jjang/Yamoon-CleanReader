// 야문 클린리더 — 화면 기능을 돕는 계산 (플랫폼 독립, 헤더만)
//  - 바꾸기의 조사 맞춤: 이름을 바꿀 때 뒤에 붙은 조사를 새 이름의 받침에 맞춤 (서윤은 → 유나는)
//  - 목차의 회차 번호 확인: 빠진 번호·겹친 번호 찾기
//  - 정리 모드의 바뀐 곳 표시: 결과에서 바뀐 글자, 원본에서 지워진 글자 구간
//  - 결과 글을 고친 뒤: 위치 표 맞추기, 고친 내용을 원본에도 반영 (PatchMap, ApplyEdit)
// 정리 엔진(engine.cpp)과는 따로 둠: 여기를 고쳐도 정리 결과는 달라지지 않음.
// tests/check_reader_tools.py 가 이 파일을 그대로 컴파일해 시험함.
#pragma once
#include <string>
#include <vector>
#include <utility>
#include <cstddef>
#include <algorithm>

namespace rt {

// ---------------------------------------------------------------------------
// 조사 맞춤
inline bool Syl(wchar_t c) { return c >= 0xAC00 && c <= 0xD7A3; }
inline int Jong(wchar_t c) { return Syl(c) ? (int)((c - 0xAC00) % 28) : -1; }  // 0 받침 없음, 8 ㄹ
inline bool At(const std::wstring& t, size_t p, const wchar_t* w) {
    for (; *w; ++w, ++p) if (p >= t.size() || t[p] != *w) return false;
    return true;
}
inline size_t Len(const wchar_t* w) { size_t n = 0; while (w[n]) ++n; return n; }
inline bool In(wchar_t c, const wchar_t* set) { for (; *set; ++set) if (*set == c) return true; return false; }
// 조사 뒤에 이어져도 되는 글자 (서윤과의, 유나는요 같은 겹조사). 이 밖의 한글이 이어지면 조사가 아니라 다른 낱말로 봄
inline bool JosaTailOk(const std::wstring& t, size_t p) {
    if (p >= t.size() || !Syl(t[p])) return true;
    return In(t[p], L"의은는도만에요까");
}
// "로" 뒤에 이어져도 되는 말: 겹조사와 밖에·까지 (로는, 로도, 로밖에). 로봇·로비·로터리처럼 다른 글자가 이어지면 조사가 아니라 다른 낱말
inline bool RoTailOk(const std::wstring& t, size_t p) { return JosaTailOk(t, p) || At(t, p, L"밖에") || At(t, p, L"까지"); }
// 낱말이 끝나는 다·지·라 (유나다. / 유나지? / 유나라,). 뒤에 한글이 이어지면(유나다운) 조사로 보지 않음
inline bool WordEndCopula(const std::wstring& t, size_t p) { return p < t.size() && In(t[p], L"다지라") && (p + 1 >= t.size() || !Syl(t[p + 1])); }
struct JosaPair { const wchar_t* c; const wchar_t* v; };  // c: 받침 있는 말 뒤, v: 받침 없는 말 뒤
// 긴 것부터 (앞부분이 같은 짧은 조사보다 먼저 맞춰 봄)
inline const JosaPair* JosaPairs(size_t& n) {
    static const JosaPair k[] = {
        {L"은커녕", L"는커녕"}, {L"이로구나", L"로구나"}, {L"이로군", L"로군"}, {L"이지만", L"지만"}, {L"이라니", L"라니"}, {L"이라며", L"라며"},
        {L"이어서", L"여서"}, {L"이야말로", L"야말로"}, {L"이라고", L"라고"}, {L"이라는", L"라는"}, {L"이라서", L"라서"}, {L"이라면", L"라면"},
        {L"이라도", L"라도"}, {L"이든지", L"든지"}, {L"이나마", L"나마"}, {L"이에요", L"예요"}, {L"이었", L"였"},
        {L"이랑", L"랑"}, {L"이란", L"란"}, {L"이며", L"며"}, {L"이든", L"든"}, {L"이나", L"나"}, {L"이여", L"여"},
        {L"은", L"는"}, {L"을", L"를"}, {L"과", L"와"},
    };
    n = sizeof(k) / sizeof(k[0]);
    return k;
}
// 받침 있는 말 뒤에서만 바꾸는 서술격 꼴 (유나다 → 서윤이다 쪽은 "유나다운"처럼 다른 말일 수 있어 바꾸지 않음)
inline const JosaPair* CopulaPairs(size_t& n) {
    static const JosaPair k[] = {
        {L"이잖아", L"잖아"}, {L"이니까", L"니까"}, {L"이다", L"다"}, {L"이지", L"지"}, {L"이네", L"네"}, {L"이고", L"고"},
        {L"이면", L"면"}, {L"이냐", L"냐"},
    };
    n = sizeof(k) / sizeof(k[0]);
    return k;
}
// 받침 있는 이름 뒤의 "이"(서윤이는, 서윤이가)에 이어지는 조사의 첫 글자
inline bool AfterHypoI(const std::wstring& t, size_t p) {
    if (p >= t.size()) return false;
    static const wchar_t* follow[] = {L"는", L"가", L"를", L"도", L"의", L"랑", L"한테", L"에게", L"에", L"와", L"만", L"처럼", L"보다",
                                      L"까지", L"부터", L"조차", L"마저", L"께", L"하고", L"네"};
    for (const wchar_t* f : follow) if (At(t, p, f)) return true;
    return false;
}
// 받침 꼴(은·을·과·이…)은 받침 있는 말 뒤에서만, 받침 없는 꼴(는·를·와·가…)은 받침 없는 말 뒤에서만 조사로 봄.
// (찾을 말의 받침과 맞지 않는 글자는 조사가 아니라 다른 낱말: "나" 뒤의 "이가"는 "나이가")
// 이름 바로 뒤(pos)에 조사가 붙어 있는지 ("온전한 단어만"과 함께 쓸 때 조사는 단어 경계로 봄). oldLast: 찾을 말의 끝 글자
inline bool ParticleAt(const std::wstring& t, size_t pos, wchar_t oldLast) {
    if (pos >= t.size() || !Syl(t[pos]) || !Syl(oldLast)) return false;
    const bool oldB = Jong(oldLast) > 0, oldR = Jong(oldLast) == 8;
    size_t n;
    const JosaPair* k = JosaPairs(n);
    for (size_t i = 0; i < n; ++i) {
        const wchar_t* f = oldB ? k[i].c : k[i].v;
        if (At(t, pos, f) && JosaTailOk(t, pos + Len(f))) return true;
    }
    if (oldB) { k = CopulaPairs(n); for (size_t i = 0; i < n; ++i) if (At(t, pos, k[i].c)) return true; }
    {
        const wchar_t* ro = (oldB && !oldR) ? L"으로" : L"로";
        if (At(t, pos, ro)) {
            size_t q = pos + Len(ro);
            if (RoTailOk(t, q) || At(t, q, L"부터") || At(t, q, L"서") || At(t, q, L"써")) return true;
        }
    }
    if (!oldB && WordEndCopula(t, pos)) return true;
    if (At(t, pos, oldB ? L"이" : L"가") || At(t, pos, oldB ? L"아" : L"야")) return true;
    if (!oldB && (At(t, pos, L"였") || At(t, pos, L"예요"))) return true;
    for (const wchar_t* w : {L"의", L"도", L"만", L"에게", L"에서", L"에", L"한테", L"께", L"처럼", L"보다", L"까지", L"부터", L"조차",
                             L"마저", L"하고", L"밖에", L"네"})
        if (At(t, pos, w)) return true;
    return false;
}
// 이름 바로 뒤(pos)의 조사를 새 이름 끝 글자(newLast)의 받침에 맞춤. oldLast: 찾을 말의 끝 글자.
// 바꿔야 하면 t[pos .. pos+반환값)을 part로 바꾸면 됨. 바꿀 것이 없으면 0.
inline size_t FixJosa(const std::wstring& t, size_t pos, wchar_t oldLast, wchar_t newLast, std::wstring& part) {
    part.clear();
    if (!Syl(newLast) || !Syl(oldLast) || pos >= t.size() || !Syl(t[pos])) return 0;
    const int jg = Jong(newLast);
    const bool hasB = jg > 0, rieul = jg == 8;
    const bool oldB = Jong(oldLast) > 0, oldR = Jong(oldLast) == 8;  // 지금 글에 쓰인 꼴은 찾을 말의 받침에 맞는 꼴이어야 조사
    auto put = [&](size_t len, const wchar_t* want, const std::wstring& rest) -> size_t {
        std::wstring w = std::wstring(want) + rest;
        if (t.compare(pos, len, w) == 0) return 0;  // 이미 맞음
        part = w;
        return len;
    };
    // 1) 으로 / 로 (ㄹ 받침 뒤는 "로")
    for (const wchar_t* tail : {L"부터", L"서", L"써", L""}) {
        std::wstring cur = std::wstring((oldB && !oldR) ? L"으로" : L"로") + tail;
        if (At(t, pos, cur.c_str()) && RoTailOk(t, pos + cur.size())) return put(cur.size(), (hasB && !rieul) ? L"으로" : L"로", tail);
    }
    size_t n;
    const JosaPair* k = JosaPairs(n);
    if (oldB) {
    // 2) 받침 뒤 꼴로 쓰여 있음 (서윤은, 서윤이라고, 서윤이었다)
    for (size_t i = 0; i < n; ++i) {
        size_t L = Len(k[i].c);
        if (At(t, pos, k[i].c) && (L > 1 || JosaTailOk(t, pos + L))) return put(L, hasB ? k[i].c : k[i].v, L"");
    }
    if (At(t, pos, L"이야")) return put(2, hasB ? L"이야" : L"야", L"");
    const JosaPair* cp = CopulaPairs(n);
    for (size_t i = 0; i < n; ++i)
        if (At(t, pos, cp[i].c)) return put(Len(cp[i].c), hasB ? cp[i].c : cp[i].v, L"");
    if (t[pos] == L'이') {
        if (AfterHypoI(t, pos + 1)) return hasB ? 0 : put(1, L"", L"");          // 서윤이는 → 유나는
        if (pos + 1 >= t.size() || !Syl(t[pos + 1])) return put(1, hasB ? L"이" : L"가", L"");  // 서윤이 웃었다 → 유나가
        return 0;
    }
    if (t[pos] == L'아' && (pos + 1 >= t.size() || !Syl(t[pos + 1]))) return put(1, hasB ? L"아" : L"야", L"");  // 부르는 말
    return 0;
    }
    // 3) 받침 없는 말 뒤 꼴로 쓰여 있음 (유나는, 유나라고, 유나였다)
    k = JosaPairs(n);
    for (size_t i = 0; i < n; ++i) {
        size_t L = Len(k[i].v);
        bool past = k[i].v[0] == L'였';  // 유나였다·유나였고: 뒤에 늘 어미가 붙음
        if (At(t, pos, k[i].v) && (L > 1 || past || JosaTailOk(t, pos + L))) return put(L, hasB ? k[i].c : k[i].v, L"");
    }
    if (WordEndCopula(t, pos)) return hasB ? put(1, L"이", std::wstring(1, t[pos])) : 0;  // 유나다. → 서윤이다.
    if (t[pos] == L'가' && JosaTailOk(t, pos + 1)) return put(1, hasB ? L"이" : L"가", L"");
    if (t[pos] == L'야' && (pos + 1 >= t.size() || !Syl(t[pos + 1]))) {
        if (!hasB) return 0;
        // 유나야, / 유나야! → 서윤아 (부르는 말)   ·   유나야. / 유나야? → 서윤이야 (…이다)
        wchar_t nx = pos + 1 < t.size() ? t[pos + 1] : L'\r';
        bool copula = In(nx, L".?…\"”'’」』");
        return put(1, copula ? L"이야" : L"아", L"");
    }
    return 0;
}

// ---------------------------------------------------------------------------
// 목차: 회차 번호 확인
inline bool TDigit(char32_t c) { return (c >= '0' && c <= '9') || (c >= 0xFF10 && c <= 0xFF19); }
inline int TDigitVal(char32_t c) { return c <= '9' ? (int)(c - '0') : (int)(c - 0xFF10); }
// 목차 제목 줄에서 회차 번호와 단위. 번호가 없으면 -1
// 제12화 / 12화 / [제3화] / 第5章 / 12話 / Chapter 7 / EP.3 / Episode 4 / #12
inline long TocNumber(const std::u32string& line, char32_t& unit) {
    unit = 0;
    size_t i = 0, n = line.size();
    auto sp = [&](char32_t c) { return c == ' ' || c == '\t' || c == 0x3000 || c == 0xA0; };
    bool hash = false;
    for (int k = 0; i < n && k < 8; ++k) {
        char32_t c = line[i];
        if (c == '#' || c == 0xFF03) hash = true;
        if (sp(c) || c == '[' || c == 0x3010 || c == '<' || c == 0x3008 || c == 0x300A || c == 0x300C || c == 0x300E || c == '(' ||
            c == 0xFF08 || c == '#' || c == 0xFF03 || c == 0x25C6 || c == 0x2605 || c == 0x25A0 || c == 0x203B || c == '-' || c == '=' || c == '*') { ++i; continue; }
        break;
    }
    auto lowerAt = [&](size_t p, const char* w) {
        for (; *w; ++w, ++p) {
            if (p >= n) return false;
            char32_t c = line[p];
            if (c >= 'A' && c <= 'Z') c += 32;
            if (c != (char32_t)*w) return false;
        }
        return true;
    };
    size_t j = i;
    char32_t engUnit = 0;
    for (const char* w : {"chapter", "episode", "chap.", "ch.", "ep.", "ep"}) {
        if (lowerAt(i, w)) { j = i + std::char_traits<char>::length(w); engUnit = 'C'; break; }
    }
    if (engUnit) { while (j < n && (sp(line[j]) || line[j] == '.')) ++j; }
    else if (j < n && (line[j] == U'제' || line[j] == U'第')) { ++j; while (j < n && sp(line[j])) ++j; }
    size_t d = j;
    long v = 0;
    while (j < n && TDigit(line[j]) && j - d < 7) { v = v * 10 + TDigitVal(line[j]); ++j; }
    if (j == d) return -1;
    if (engUnit) { unit = 'C'; return v; }
    while (j < n && sp(line[j])) ++j;
    if (hash && j < n && !(line[j] == U'화' || line[j] == U'話' || line[j] == U'话' || line[j] == U'장' || line[j] == U'章' || line[j] == U'回')) { unit = '#'; return v; }
    if (j >= n) { if (hash) { unit = '#'; return v; } return -1; }
    char32_t u = line[j];
    if (u == U'話' || u == U'话') u = U'화';
    if (u == U'화' || u == U'回' || u == U'章' || u == U'장' || u == U'편' || u == U'부' || u == U'권') { unit = u; return v; }
    return -1;
}
struct TocCheck {
    std::vector<int> dup;                                   // 목차 항목 번호: 앞에 같은 번호가 이미 있음
    std::vector<std::pair<int, std::pair<long, long>>> gap; // (이 항목 앞에, 빠진 번호 from~to)
    int counted = 0;                                        // 번호로 확인한 항목 수
    long missingTotal = 0;
};
// nums[k]: k번째 목차 항목의 번호(-1 없음), units[k]: 단위. 가장 많이 쓴 단위의 항목만 봄
// 번호가 크게 줄면(새 권·새 부) 새로 셈, 50 넘게 뛰면 다른 묶음으로 보고 빠짐으로 치지 않음
inline TocCheck CheckTocNumbers(const std::vector<long>& nums, const std::vector<char32_t>& units) {
    TocCheck r;
    std::vector<std::pair<char32_t, int>> cnt;
    for (size_t k = 0; k < nums.size(); ++k) {
        if (nums[k] < 0) continue;
        bool f = false;
        for (auto& c : cnt) if (c.first == units[k]) { c.second++; f = true; }
        if (!f) cnt.push_back({units[k], 1});
    }
    char32_t best = 0; int bn = 0;
    for (auto& c : cnt) if (c.second > bn) { bn = c.second; best = c.first; }
    if (bn < 5) return r;
    r.counted = bn;
    long prev = -1;
    std::vector<long> seen;  // 지금 묶음에서 나온 번호
    for (size_t k = 0; k < nums.size(); ++k) {
        if (nums[k] < 0 || units[k] != best) continue;
        long v = nums[k];
        if (prev >= 0 && v < prev && v <= 1) { seen.clear(); seen.push_back(v); prev = v; continue; }  // 새 권·새 부: 0·1화부터 다시
        bool inSeries = false;
        for (long s : seen) if (s == v) { inSeries = true; break; }
        if (prev >= 0 && inSeries) { r.dup.push_back((int)k); continue; }
        if (prev >= 0 && v > prev + 1 && v - prev <= 50) {
            r.gap.push_back({(int)k, {prev + 1, v - 1}});
            r.missingTotal += v - prev - 1;
        } else if (prev >= 0 && (v < prev || v - prev > 50)) {
            seen.clear();  // 새 묶음
        }
        seen.push_back(v);
        prev = v;
    }
    return r;
}

// ---------------------------------------------------------------------------
// 정리 모드: 바뀐 곳 표시
inline bool ChgSpace(char32_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x3000 || c == 0xA0 || c == 0x2028 || c == 0x2029 || c == 0x85 || c == 0x0C;
}
inline bool ChgInvisible(char32_t u) {
    return u == 0x200B || u == 0x200C || u == 0x200D || u == 0xFEFF || u == 0x2060 || u == 0xAD || u == 0x180E ||
           u == 0x200E || u == 0x200F || (u >= 0x202A && u <= 0x202E) || (u >= 0x2061 && u <= 0x2064) ||
           (u >= 0x2066 && u <= 0x2069) || (u >= 0xFE00 && u <= 0xFE0F);
}
inline bool ChgSkip(char32_t c) { return ChgSpace(c) || ChgInvisible(c) || c < 0x20; }
typedef std::vector<std::pair<size_t, size_t>> Runs;
inline void AddRun(Runs& runs, size_t i) {
    if (!runs.empty() && runs.back().second == i) runs.back().second = i + 1;
    else runs.push_back({i, i + 1});
}
// 결과 out[lo,hi)에서 원문과 달라진 글자(따옴표·말줄임표 바꿈, 새로 넣은 글자 등)의 구간. 공백·줄바꿈은 셈하지 않음
inline void ChangedRuns(const std::u32string& src, const std::u32string& out, const std::vector<int>& outToSrc,
                        size_t lo, size_t hi, Runs& runs, size_t maxRuns) {
    runs.clear();
    if (hi > out.size()) hi = out.size();
    if (hi > outToSrc.size()) hi = outToSrc.size();
    for (size_t j = lo; j < hi && runs.size() < maxRuns; ++j) {
        char32_t c = out[j];
        if (ChgSkip(c)) continue;
        int s = outToSrc[j];
        if (s < 0 || (size_t)s >= src.size() || src[s] != c) AddRun(runs, j);
    }
}
// 원문 글자 가운데 결과에 남은 것 (결과 글자가 가리키는 원문 위치)
inline void CoveredMap(size_t srcSize, const std::vector<int>& outToSrc, std::vector<char>& cov) {
    cov.assign(srcSize, 0);
    for (int s : outToSrc) if (s >= 0 && (size_t)s < srcSize) cov[s] = 1;
}
// 원문 src[lo,hi)에서 정리하며 지운 글자의 구간 (쪽 번호·광고 줄·HTML 찌꺼기·괄호 한자 등). 공백·줄바꿈·합쳐진 자모는 셈하지 않음
inline void DeletedRuns(const std::u32string& src, const std::vector<char>& cov, size_t lo, size_t hi, Runs& runs, size_t maxRuns) {
    runs.clear();
    if (hi > src.size()) hi = src.size();
    if (hi > cov.size()) hi = cov.size();
    for (size_t i = lo; i < hi && runs.size() < maxRuns; ++i) {
        char32_t c = src[i];
        if (cov[i] || ChgSkip(c) || (c >= 0x1160 && c <= 0x11FF)) continue;
        AddRun(runs, i);
    }
}

// ---------------------------------------------------------------------------
// 결과 글을 직접 고친 뒤 원본↔결과 위치 표 맞추기 · 원본에도 반영 (v2.5.7)
// 결과 글이 a → b로 바뀌었을 때(읽기 모드 수정·목차 삽입·바꾸기), 두 글을 "같은 부분"과 "바뀐 부분"으로 나눈다.
// 고친 곳이 여러 군데여도 줄 단위로 맞춰(양쪽에 한 번씩만 나오는 줄을 기준으로) 사이사이 그대로인 부분은 정확히 맞춘다.
// 다시 정리하지 않으므로 빠름: 글 전체를 한 번 훑고, 바뀐 범위의 줄만 해시로 비교.
namespace patch_detail {
struct Tok { size_t s, e; unsigned long long h; };
inline void Tokens(const std::u32string& t, size_t a, size_t b, std::vector<Tok>& v) {
    v.clear();
    size_t s = a;
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = a; i < b; ++i) {
        h ^= (unsigned long long)t[i]; h *= 1099511628211ULL;
        if (t[i] == U'\n') { v.push_back({s, i + 1, h ^ (i + 1 - s)}); s = i + 1; h = 1469598103934665603ULL; }
    }
    if (s < b) v.push_back({s, b, h ^ (b - s)});
}
inline bool TokEq(const std::u32string& a, const Tok& x, const std::u32string& b, const Tok& y) {
    return x.h == y.h && x.e - x.s == y.e - y.s && a.compare(x.s, x.e - x.s, b, y.s, y.e - y.s) == 0;
}
}  // namespace patch_detail
// a[as,ae) ↔ b[bs,be): eq면 글자마다 같음, 아니면 바뀐 덩어리 (a 쪽을 지우고 b 쪽을 넣은 것)
struct DiffSeg { size_t as, ae, bs, be; bool eq; };
inline void DiffSegs(const std::u32string& a, const std::u32string& b, std::vector<DiffSeg>& out) {
    using namespace patch_detail;
    out.clear();
    const size_t n1 = a.size(), n2 = b.size();
    auto addEq = [&](size_t as, size_t bs, size_t n) {
        if (!n) return;
        if (!out.empty() && out.back().eq && out.back().ae == as && out.back().be == bs) { out.back().ae += n; out.back().be += n; return; }
        out.push_back({as, as + n, bs, bs + n, true});
    };
    auto addChg = [&](size_t as, size_t ae, size_t bs, size_t be) {  // 앞뒤 같은 글자는 떼어 eq로
        size_t x = 0;
        while (as + x < ae && bs + x < be && a[as + x] == b[bs + x]) ++x;
        size_t y = 0;
        while (y < ae - as - x && y < be - bs - x && a[ae - 1 - y] == b[be - 1 - y]) ++y;
        addEq(as, bs, x);
        if (ae - as - x - y || be - bs - x - y) {
            if (!out.empty() && !out.back().eq && out.back().ae == as + x && out.back().be == bs + x) { out.back().ae = ae - y; out.back().be = be - y; }
            else out.push_back({as + x, ae - y, bs + x, be - y, false});
        }
        addEq(ae - y, be - y, y);
    };
    size_t p = 0;
    while (p < n1 && p < n2 && a[p] == b[p]) ++p;
    size_t q = 0;
    while (q < n1 - p && q < n2 - p && a[n1 - 1 - q] == b[n2 - 1 - q]) ++q;
    addEq(0, 0, p);
    std::vector<Tok> ta, tb;
    Tokens(a, p, n1 - q, ta);
    Tokens(b, p, n2 - q, tb);
    std::vector<std::pair<size_t, size_t>> match;  // 같은 줄 (ta 번호, tb 번호)
    struct Range { size_t a0, a1, b0, b1; };
    std::vector<Range> work{{0, ta.size(), 0, tb.size()}};
    while (!work.empty()) {
        Range r = work.back(); work.pop_back();
        while (r.a0 < r.a1 && r.b0 < r.b1 && TokEq(a, ta[r.a0], b, tb[r.b0])) match.push_back({r.a0++, r.b0++});
        while (r.a0 < r.a1 && r.b0 < r.b1 && TokEq(a, ta[r.a1 - 1], b, tb[r.b1 - 1])) match.push_back({--r.a1, --r.b1});
        if (r.a0 >= r.a1 || r.b0 >= r.b1) continue;
        // 양쪽에 한 번씩만 나오는 줄 → 순서가 맞는 것(가장 긴 증가 수열)을 기준으로 나눔
        std::vector<std::pair<unsigned long long, size_t>> ha, hb;  // (해시, 번호)
        for (size_t i = r.a0; i < r.a1; ++i) ha.push_back({ta[i].h, i});
        for (size_t i = r.b0; i < r.b1; ++i) hb.push_back({tb[i].h, i});
        std::sort(ha.begin(), ha.end());
        std::sort(hb.begin(), hb.end());
        std::vector<std::pair<size_t, size_t>> uniq;  // (a 번호, b 번호)
        for (size_t i = 0, j = 0; i < ha.size() && j < hb.size();) {
            if (ha[i].first < hb[j].first) { ++i; continue; }
            if (hb[j].first < ha[i].first) { ++j; continue; }
            size_t i2 = i, j2 = j;
            while (i2 < ha.size() && ha[i2].first == ha[i].first) ++i2;
            while (j2 < hb.size() && hb[j2].first == hb[j].first) ++j2;
            if (i2 - i == 1 && j2 - j == 1 && TokEq(a, ta[ha[i].second], b, tb[hb[j].second])) uniq.push_back({ha[i].second, hb[j].second});
            i = i2; j = j2;
        }
        if (uniq.empty()) continue;  // 기준 줄이 없음: 이 범위는 통째로 바뀐 곳
        std::sort(uniq.begin(), uniq.end());
        std::vector<size_t> tail, prev(uniq.size(), (size_t)-1), tailIdx;  // 가장 긴 증가 수열 (b 번호)
        for (size_t k = 0; k < uniq.size(); ++k) {
            size_t v = uniq[k].second;
            size_t lo = 0, hi = tail.size();
            while (lo < hi) { size_t m = (lo + hi) / 2; if (tail[m] < v) lo = m + 1; else hi = m; }
            if (lo == tail.size()) { tail.push_back(v); tailIdx.push_back(k); } else { tail[lo] = v; tailIdx[lo] = k; }
            prev[k] = lo ? tailIdx[lo - 1] : (size_t)-1;
        }
        std::vector<std::pair<size_t, size_t>> anc;
        for (size_t k = tailIdx.empty() ? (size_t)-1 : tailIdx.back(); k != (size_t)-1; k = prev[k]) anc.push_back(uniq[k]);
        std::reverse(anc.begin(), anc.end());
        size_t pa = r.a0, pb = r.b0;
        for (auto& x : anc) {
            work.push_back({pa, x.first, pb, x.second});
            match.push_back(x);
            pa = x.first + 1; pb = x.second + 1;
        }
        work.push_back({pa, r.a1, pb, r.b1});
    }
    std::sort(match.begin(), match.end());
    size_t ca = p, cb = p;
    for (auto& m : match) {
        const Tok& x = ta[m.first];
        const Tok& y = tb[m.second];
        addChg(ca, x.s, cb, y.s);
        addEq(x.s, y.s, x.e - x.s);
        ca = x.e; cb = y.e;
    }
    addChg(ca, n1 - q, cb, n2 - q);
    addEq(n1 - q, n2 - q, q);
}
// 위치 표만 맞춤 (원본은 그대로): 같은 글자는 원래 원본 위치, 새로 넣은 글자는 그 자리(지운 곳·바로 뒤 글자)의 원본 위치
inline void PatchMap(const std::u32string& a, const std::vector<int>& am, const std::u32string& b, std::vector<int>& bm) {
    auto M = [&](size_t i) -> int { if (am.empty()) return 0; return am[i < am.size() ? i : am.size() - 1]; };
    std::vector<DiffSeg> segs;
    DiffSegs(a, b, segs);
    bm.clear();
    bm.reserve(b.size());
    for (auto& g : segs) {
        if (g.eq) for (size_t k = 0; k < g.ae - g.as; ++k) bm.push_back(M(g.as + k));
        else for (size_t k = g.bs; k < g.be; ++k) bm.push_back(M(g.as));
    }
}
// 고친 내용을 원본(src)의 같은 자리에도 반영하고 (newSrc), 고친 결과 b의 위치 표(bm: b 글자 → newSrc 위치)를 정확히 만든다.
//  - 결과에서 지운 글자: 그 글자가 온 원본 글자를 지움. 단, 남은 결과 글자도 가리키는 원본 글자(합쳐진 빈 줄 등)는 남김
//  - 결과에 넣은 글: 원본의 그 자리(지운 곳, 또는 바로 뒤 결과 글자가 온 원본 글자 앞)에 그대로 넣음
//  - 정리하며 이미 빠진 원본 글자(쪽 번호·광고 줄 등)는 지운 범위 안에 있을 때만 함께 지움
// oldPos: 원본 위치 → 새 원본 위치 (지운 글자는 그 자리 바로 뒤), 크기 src.size()+1
inline void ApplyEdit(const std::u32string& src, const std::u32string& a, const std::vector<int>& am, const std::u32string& b,
                      std::u32string& newSrc, std::vector<int>& bm, std::vector<int>* oldPos = nullptr) {
    const size_t ns = src.size(), n1 = a.size();
    auto M = [&](size_t i) -> size_t {
        if (am.empty()) return 0;
        int v = am[i < am.size() ? i : am.size() - 1];
        return v < 0 ? 0 : (size_t)v > ns ? ns : (size_t)v;
    };
    std::vector<DiffSeg> segs;
    DiffSegs(a, b, segs);
    // keep: 남은 결과 글자가 온 원본 글자 (지우면 안 됨). 정리하며 넣은 공백·줄바꿈은 옆 글자를 가리키기도 하므로,
    // 공백·줄바꿈 결과 글자는 원본의 공백·줄바꿈만 지킴. cov: 어떤 결과 글자든 가리키는 원본 글자
    auto WS = [](char32_t c) { return c == U' ' || c == U'\n' || c == U'\t' || c == U'\r' || c == 0x3000 || c == 0xA0; };
    std::vector<char> keep(ns + 1, 0), del(ns + 1, 0), cov(ns + 1, 0);
    for (size_t k = 0; k < n1; ++k) cov[M(k)] = 1;
    for (auto& g : segs) if (g.eq) for (size_t k = g.as; k < g.ae; ++k) { size_t v = M(k); if (v < ns && (!WS(a[k]) || WS(src[v]))) keep[v] = 1; }
    struct Ins { size_t at, order, bs, be; };
    std::vector<Ins> ins;
    for (size_t gi = 0; gi < segs.size(); ++gi) {
        const DiffSeg& g = segs[gi];
        if (g.eq) continue;
        size_t at;
        if (g.ae > g.as) {
            size_t lo = ns, hi = 0;
            for (size_t k = g.as; k < g.ae; ++k) { size_t v = M(k); lo = v < lo ? v : lo; hi = v > hi ? v : hi; }
            // 지운 범위 바로 뒤에 붙은, 어떤 결과 글자도 가리키지 않는 글자(정리하며 합친 자모 등)도 함께 (공백·줄바꿈은 그대로)
            while (hi + 1 < ns && !cov[hi + 1] && !WS(src[hi + 1])) ++hi;
            for (size_t s = lo; s <= hi && s < ns; ++s) if (!keep[s]) del[s] = 1;
            at = lo;
        } else {
            at = g.as < n1 ? M(g.as) : ns;
        }
        if (g.be > g.bs) ins.push_back({at, gi, g.bs, g.be});
    }
    std::stable_sort(ins.begin(), ins.end(), [](const Ins& x, const Ins& y) { return x.at < y.at; });
    std::vector<int> pos(ns + 1, 0);  // 원본 위치 → 새 원본 위치
    std::vector<int> insPos(segs.size(), -1);
    newSrc.clear();
    newSrc.reserve(ns + b.size() / 8 + 16);
    size_t ii = 0;
    for (size_t s = 0; s <= ns; ++s) {
        for (; ii < ins.size() && ins[ii].at == s; ++ii) {
            insPos[ins[ii].order] = (int)newSrc.size();
            newSrc.append(b, ins[ii].bs, ins[ii].be - ins[ii].bs);
        }
        pos[s] = (int)newSrc.size();
        if (s < ns && !del[s]) newSrc += src[s];
    }
    bm.clear();
    bm.reserve(b.size());
    for (size_t gi = 0; gi < segs.size(); ++gi) {
        const DiffSeg& g = segs[gi];
        if (g.eq) { for (size_t k = g.as; k < g.ae; ++k) bm.push_back(pos[M(k)]); }
        else for (size_t k = 0; k < g.be - g.bs; ++k) bm.push_back(insPos[gi] + (int)k);
    }
    if (oldPos) oldPos->swap(pos);
}

}  // namespace rt

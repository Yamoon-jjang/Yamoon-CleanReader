// 야문 클린리더 - 소리 내어 읽기(TTS)용 글 다듬기 (플랫폼 독립, 헤더만) (v2.11.0)
// 화면의 글을 문장으로 나누고, 음성 엔진이 읽을 말로 바꿈. 화면과 파일의 글은 건드리지 않음.
// 확실한 것만 바꾸고 애매하면 원문대로 읽힘. 시험: tests/check_tts_text.py
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>
#include "tag_line.h"

namespace tts_text {
typedef std::u32string U;
typedef std::vector<std::pair<U, U>> Dict;   // 원래 글 → 읽을 말 (고급 설정)

struct Seg {
    size_t a = 0, b = 0;      // 글에서의 자리 [a, b)
    U say;                    // 읽을 말
    const char* lang = "ko";
    int pause = 0;            // 읽은 뒤 쉬는 시간 (1/1000초)
    bool talk = false;        // 따옴표 속 대사 (대사를 나누어 읽을 때만)
    float speed = 1, pitch = 1, gain = 0;  // 감정 낭독: 빠르기 · 높낮이(배), 크기(dB)
    int more = 0;             // 감정 낭독: 더 쉬는 시간
};

inline bool Ws(char32_t c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0x3000 || c == 0xA0 || c == 0x0B || c == 0x0C || (c >= 0x2000 && c <= 0x200A); }
inline bool Invis(char32_t c) {
    return (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF || c == 0xAD || c == 0x180E ||
           (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0xE000 && c <= 0xF8FF) || c == 0xFFFD || (c < 0x20 && c != '\t' && c != '\n' && c != '\r');
}
inline bool Hg(char32_t c) { return c >= 0xAC00 && c <= 0xD7A3; }
inline bool Jamo(char32_t c) { return c >= 0x3131 && c <= 0x318E; }
inline bool Han(char32_t c) { return (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x20000 && c <= 0x2FFFF); }
inline bool Kana(char32_t c) { return (c >= 0x3041 && c <= 0x30FA) || c == 0x30FC || (c >= 0x31F0 && c <= 0x31FF); }
inline bool Dg(char32_t c) { return c >= '0' && c <= '9'; }
inline bool Up(char32_t c) { return c >= 'A' && c <= 'Z'; }
inline bool La(char32_t c) { return Up(c) || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7) || (c >= 0x400 && c <= 0x4FF); }
inline bool Letter(char32_t c) { return Hg(c) || Jamo(c) || Han(c) || Kana(c) || Dg(c) || La(c); }
inline bool In(char32_t c, const char32_t* s) { for (; *s; ++s) if (*s == c) return true; return false; }
inline bool Closer(char32_t c) { return In(c, U"\"'”’」』»›)）]］】〕〉》〗}｝"); }
inline bool Opener(char32_t c) { return In(c, U"\"'“‘「『«‹(（[［【〔〈《〖{｛"); }
inline bool Dots(char32_t c) { return c == 0x2026 || c == 0x2025 || c == 0x22EF || c == 0x30FB; }
inline bool Dash(char32_t c) { return c == 0x2014 || c == 0x2015 || c == 0x2013 || c == 0x2500 || c == 0x2501 || c == 0x2212; }
inline bool At(const U& s, size_t i, const U& w) { return s.compare(i, w.size(), w) == 0; }
inline char32_t Half(char32_t c) { return c >= 0xFF01 && c <= 0xFF5E ? c - 0xFEE0 : c; }

// ---------------------------------------------------------------- 숫자
inline U Sino(unsigned long long n) {   // 1234 → 천이백삼십사
    if (!n) return U"영";
    static const char32_t* dg = U"영일이삼사오육칠팔구";
    static const U unit[] = {U"", U"만", U"억", U"조", U"경"};
    U out;
    for (int g = 0; n && g < 5; ++g, n /= 10000) {
        unsigned c = (unsigned)(n % 10000);
        if (!c) continue;
        U t;
        static const unsigned pw[] = {1000, 100, 10, 1};
        static const U pn[] = {U"천", U"백", U"십", U""};
        for (int k = 0; k < 4; ++k) {
            unsigned q = c / pw[k] % 10;
            if (!q) continue;
            if (q > 1 || k == 3) t += dg[q];
            t += pn[k];
        }
        if (g == 1 && t == U"일") t.clear();  // 만 (일만이라 하지 않음)
        out = t + unit[g] + (out.empty() || !g ? U"" : U" ") + out;
    }
    return out;
}
inline U Native(unsigned n) {   // 1~99: 한, 두, … 스물한
    static const U one[] = {U"", U"한", U"두", U"세", U"네", U"다섯", U"여섯", U"일곱", U"여덟", U"아홉"};
    static const U ten[] = {U"", U"열", U"스물", U"서른", U"마흔", U"쉰", U"예순", U"일흔", U"여든", U"아흔"};
    if (n == 20) return U"스무";
    return ten[n / 10] + one[n % 10];
}
inline U Digits(const U& d) { static const char32_t* s = U"공일이삼사오육칠팔구"; U r; for (char32_t c : d) if (Dg(c)) r += s[c - '0']; return r; }
inline unsigned long long Num(const U& d) { unsigned long long v = 0; for (char32_t c : d) if (Dg(c)) v = v * 10 + (c - '0'); return v; }
inline U NumWord(const U& d) {   // 숫자 묶음 하나
    if (d.size() > 16 || (d.size() > 1 && d[0] == '0')) return Digits(d);
    return Sino(Num(d));
}
// 고유어로 세는 말: 세 명, 스무 살. 길이를 돌려줌 (0: 아님)
inline size_t NativeCounter(const U& s, size_t i) {
    static const U no[] = {U"시즌", U"시리즈", U"달러", U"개월", U"개국", U"개년", U"번지", U"대학", U"대대", U"명령", U"배럴", U"채널", U"줄기", U"판타", U"가지치", U"곳곳"};
    for (auto& w : no) if (At(s, i, w)) return 0;
    static const U yes[] = {U"시간", U"번째", U"사람", U"군데", U"가지", U"걸음", U"마리", U"그루", U"송이", U"켤레", U"자루", U"그릇", U"방울", U"모금", U"조각",
                            U"시", U"명", U"개", U"살", U"번", U"잔", U"권", U"벌", U"채", U"달", U"배", U"척", U"쌍", U"곳", U"줄", U"대", U"놈", U"분간"};
    for (auto& w : yes) if (At(s, i, w)) return w == U"분간" ? 0 : w.size();
    return 0;
}
inline U Numbers(const U& s) {
    static const U pair2[] = {U"", U"한두", U"두세", U"서너", U"네다섯", U"대여섯", U"예닐곱", U"일고여덟", U"여덟아홉"};
    struct Unit { U u; U r; };
    static const Unit units[] = {{U"km/h", U"킬로미터"}, {U"㎞", U"킬로미터"}, {U"㎏", U"킬로그램"}, {U"㎝", U"센티미터"}, {U"㎜", U"밀리미터"}, {U"㎡", U"제곱미터"}, {U"℃", U"도"}, {U"°C", U"도"},
                                 {U"km", U"킬로미터"}, {U"KM", U"킬로미터"}, {U"kg", U"킬로그램"}, {U"KG", U"킬로그램"}, {U"Kg", U"킬로그램"}, {U"cm", U"센티미터"}, {U"CM", U"센티미터"},
                                 {U"mm", U"밀리미터"}, {U"mg", U"밀리그램"}, {U"ml", U"밀리리터"}, {U"mL", U"밀리리터"}, {U"m", U"미터"}, {U"g", U"그램"}, {U"L", U"리터"}, {U"%", U"퍼센트"}, {U"％", U"퍼센트"}, {U"°", U"도"}};
    U o;
    auto digits = [&](size_t i, size_t& e) {   // 12, 1,234,567
        U d; e = i;
        while (e < s.size() && Dg(s[e])) d += s[e++];
        if (d.size() <= 3) while (e + 3 < s.size() && s[e] == ',' && Dg(s[e + 1]) && Dg(s[e + 2]) && Dg(s[e + 3]) && !(e + 4 < s.size() && Dg(s[e + 4]))) { d += s.substr(e + 1, 3); e += 4; }
        return d;
    };
    for (size_t i = 0; i < s.size();) {
        char32_t c = s[i];
        if ((c == '$' || c == 0x20A9 || c == 0xFFE6) && i + 1 < s.size() && Dg(s[i + 1])) {
            size_t e; U d = digits(i + 1, e); o += NumWord(d) + (c == '$' ? U" 달러" : U" 원"); i = e; continue;
        }
        if ((c == '+' || c == '-') && i + 1 < s.size() && Dg(s[i + 1]) && (i == 0 || Ws(s[i - 1]) || Opener(s[i - 1]) || s[i - 1] == ':')) { o += c == '+' ? U"플러스 " : U"마이너스 "; ++i; continue; }
        if (!Dg(c)) { o += c; ++i; continue; }
        size_t e; U d = digits(i, e);
        const bool afterWord = i > 0 && La(s[i - 1]);
        // 전화번호·번호: 010-1234-5678
        if (e < s.size() && s[e] == '-' && e + 1 < s.size() && Dg(s[e + 1])) {
            size_t p = i; int parts = 0; U r;
            for (;;) { size_t q; U x = digits(p, q); r += (parts ? U", " : U"") + Digits(x); ++parts; p = q; if (p + 1 < s.size() && s[p] == '-' && Dg(s[p + 1])) { ++p; continue; } break; }
            if (parts >= 3 || d[0] == '0') { o += r; i = p; continue; }
        }
        // 시각 12:30 (0~24시)
        if (e < s.size() && s[e] == ':' && d.size() <= 2 && e + 2 < s.size() && Dg(s[e + 1]) && Dg(s[e + 2]) && !(e + 3 < s.size() && Dg(s[e + 3])) && Num(d) <= 24 && Num(s.substr(e + 1, 2)) < 60) {
            unsigned h = (unsigned)Num(d), m = (unsigned)Num(s.substr(e + 1, 2));
            o += (h >= 1 && h <= 12 ? Native(h) : Sino(h)) + U" 시";
            if (m) o += U" " + Sino(m) + U" 분";
            i = e + 3; continue;
        }
        // 3/4 → 사분의 삼, 1200/3000 → 삼천 중 천이백
        if (e + 1 < s.size() && s[e] == '/' && Dg(s[e + 1])) {
            size_t q; U y = digits(e + 1, q);
            if (!(q < s.size() && s[q] == '/')) {
                o += Num(y) <= 10 && Num(d) < Num(y) ? Sino(Num(y)) + U"분의 " + Sino(Num(d)) : NumWord(y) + U" 중 " + NumWord(d);
                i = q; continue;
            }
        }
        // 3~4명 → 서너 명, 10~20분 → 십에서 이십분
        if (e + 1 < s.size() && (s[e] == '~' || s[e] == 0x301C || s[e] == 0x223C) && Dg(s[e + 1])) {
            size_t q; U y = digits(e + 1, q);
            size_t w = q; while (w < s.size() && s[w] == ' ') ++w;
            size_t nc = NativeCounter(s, w);
            unsigned long long x1 = Num(d), y1 = Num(y);
            if (nc && x1 >= 1 && x1 <= 8 && y1 == x1 + 1) { o += pair2[x1] + U" "; i = w; continue; }
            if (nc && x1 && x1 < 100 && y1 && y1 < 100) { o += Native((unsigned)x1) + U"에서 " + Native((unsigned)y1) + U" "; i = w; continue; }
            o += NumWord(d) + U"에서 "; i = e + 1; continue;
        }
        // 소수 3.14, 판 번호 1.2.3
        if (e + 1 < s.size() && s[e] == '.' && Dg(s[e + 1])) {
            U r = NumWord(d); size_t p = e;
            while (p + 1 < s.size() && s[p] == '.' && Dg(s[p + 1])) { U f; ++p; while (p < s.size() && Dg(s[p])) f += s[p++]; r += U" 점 " + (f.size() == 1 ? U(1, U"영일이삼사오육칠팔구"[f[0] - '0']) : Digits(f)); }
            o += r; i = p; d.clear(); e = p;
        }
        size_t w = e; while (w < s.size() && s[w] == ' ' && w - e < 1) ++w;
        bool unit = false;
        for (auto& x : units) if (At(s, w, x.u) && !(La(x.u.back()) && w + x.u.size() < s.size() && La(s[w + x.u.size()]))) {
            if (!d.empty()) o += NumWord(d);
            if (x.u == U"km/h") { U r = U"시속 "; size_t k = o.size(); while (k && !Ws(o[k - 1])) --k; o.insert(k, r); }
            o += U" " + x.r; i = w + x.u.size(); unit = true; break;
        }
        if (unit) continue;
        if (d.empty()) continue;
        if (!afterWord && d.size() <= 2 && d[0] != '0' && !(i > 0 && s[i - 1] == U'제')) {
            size_t nc = NativeCounter(s, w);
            if (nc) { o += (Num(d) == 1 && At(s, w, U"번째") ? U(U"첫") : Native((unsigned)Num(d))) + U" "; i = w; continue; }
        }
        if (e < s.size() && s[e] == U'월' && !(e + 1 < s.size() && s[e + 1] == U'급')) {
            if (Num(d) == 6) { o += U"유"; i = e; continue; }
            if (Num(d) == 10) { o += U"시"; i = e; continue; }
        }
        o += (afterWord ? U" " : U"") + NumWord(d);
        i = e;
    }
    return o;
}

// ---------------------------------------------------------------- 글자 다듬기
inline U Spell(char32_t c) {
    static const U n[] = {U"에이", U"비", U"씨", U"디", U"이", U"에프", U"지", U"에이치", U"아이", U"제이", U"케이", U"엘", U"엠", U"엔", U"오", U"피", U"큐", U"알", U"에스", U"티", U"유", U"브이", U"더블유", U"엑스", U"와이", U"제트"};
    return n[c - 'A'];
}
inline void Replace(U& s, const U& a, const U& b) {
    if (a.empty()) return;
    for (size_t p = s.find(a); p != U::npos; p = s.find(a, p + b.size())) s.replace(p, a.size(), b);
}
// 주소 (http://…, www.…)의 끝. 주소가 아니면 i
inline size_t UrlEnd(const U& s, size_t i) {
    static const U h[] = {U"http://", U"https://", U"www."};
    for (auto& w : h) if (At(s, i, w)) { size_t e = i; while (e < s.size() && !Ws(s[e]) && s[e] < 0x2E80 && !Closer(s[e])) ++e; return e; }
    return i;
}
inline char32_t Vowel(char32_t c) { return Hg(c) ? (c - 0xAC00) / 28 % 21 : 99; }
inline U SayKo(U s) {
    U o;
    // 괄호 속 한자·가나·영문 풀이: 흑탑(黑塔) → 흑탑. 한글·숫자가 든 괄호는 그대로 읽음
    for (size_t i = 0; i < s.size(); ++i) {
        if ((s[i] == '(' || s[i] == '[') && i && Hg(s[i - 1])) {
            char32_t cl = s[i] == '(' ? ')' : ']';
            size_t e = i + 1; bool only = true, any = false;
            while (e < s.size() && s[e] != cl) { if (Hg(s[e]) || Dg(s[e]) || Jamo(s[e])) only = false; if (Han(s[e]) || Kana(s[e]) || La(s[e])) any = true; ++e; }
            if (e < s.size() && only && any) { i = e; continue; }
        }
        o += s[i];
    }
    s.swap(o); o.clear();
    // 자모만 쓴 말
    static const std::pair<U, U> jm[] = {{U"ㅇㅋ", U"오케이"}, {U"ㅇㅇ", U"응"}, {U"ㄴㄴ", U"노노"}, {U"ㄷㄷ", U"덜덜"}, {U"ㄱㄱ", U"고고"}, {U"ㄹㅇ", U"리얼"}, {U"ㅁㅊ", U"미친"}, {U"ㄱㅅ", U"감사"}, {U"ㅊㅋ", U"축하"}};
    for (size_t i = 0; i < s.size();) {
        if (!Jamo(s[i])) { o += s[i++]; continue; }
        if (s[i] == U'ㅋ' || s[i] == U'ㅎ') { char32_t c = s[i]; while (i < s.size() && s[i] == c) ++i; o += c == U'ㅋ' ? U"크크" : U"흐흐"; if (i < s.size() && Letter(s[i])) o += ' '; continue; }
        if (In(s[i], U"ㅠㅜㅡ")) { ++i; continue; }
        bool hit = false;
        for (auto& p : jm) if (At(s, i, p.first)) { char32_t c = p.first[1]; i += p.first.size(); while (i < s.size() && s[i] == c) ++i; o += p.second; hit = true; break; }
        if (!hit) o += s[i++];
    }
    s.swap(o); o.clear();
    // 길게 늘인 소리: 꺄아아아악 → 꺄아악, 하하하하하 → 하하하
    for (size_t i = 0; i < s.size();) {
        size_t e = i; while (e < s.size() && s[e] == s[i]) ++e;
        size_t n = e - i;
        if (Hg(s[i]) && n >= 2 && In(s[i], U"아어오우이으에애") && i && Hg(s[i - 1]) && n >= 3) n = 1;
        else if (Hg(s[i]) && n >= 4) n = 3;
        o.append(n, s[i]); i = e;
    }
    s.swap(o); o.clear();
    // LV. 75 → 레벨 75 ("레벨: LV.75"는 한 번만)
    for (size_t i = 0; i < s.size();) {
        if ((s[i] == 'L' || s[i] == 'l') && (i == 0 || !La(s[i - 1])) && i + 1 < s.size() && (s[i + 1] == 'V' || s[i + 1] == 'v')) {
            size_t e = i + 2; if (e < s.size() && s[e] == '.') ++e; while (e < s.size() && s[e] == ' ') ++e;
            if (e < s.size() && Dg(s[e])) {
                size_t k = o.size(); while (k && (Ws(o[k - 1]) || o[k - 1] == ':')) --k;
                if (k >= 2 && o.compare(k - 2, 2, U"레벨") == 0) o.resize(k); else o += U"레벨";
                o += ' '; i = e; continue;
            }
        }
        o += s[i++];
    }
    s = Numbers(o); o.clear();
    // 대문자만 쓴 짧은 말은 글자 이름으로: HP → 에이치피
    for (size_t i = 0; i < s.size();) {
        size_t e = i; while (e < s.size() && La(s[e])) ++e;
        if (e == i) {
            if (s[i] >= 0x2160 && s[i] <= 0x216B) { o += Sino(s[i] - 0x215F); ++i; continue; }   // Ⅳ
            if (s[i] == '&') { o += U" 앤 "; ++i; continue; }
            o += s[i++]; continue;
        }
        U w = s.substr(i, e - i);
        if (w == U"OK") o += U"오케이";
        else if (w.size() <= 4 && std::all_of(w.begin(), w.end(), Up)) for (char32_t c : w) o += Spell(c);
        else o += w;
        i = e;
    }
    return o;
}
// 문장 하나를 읽을 말로. 읽을 것이 없으면 빈 글
inline U Say(const U& raw, const Dict& dict, const char** lang = nullptr) {
    U s;
    for (char32_t c : raw) if (!Invis(c)) s += Ws(c) ? U' ' : Half(c);
    for (auto& d : dict) Replace(s, d.first, d.second);
    U o;
    for (size_t i = 0; i < s.size();) { size_t e = UrlEnd(s, i); if (e > i) { i = e; o += ' '; } else o += s[i++]; }
    s.swap(o); o.clear();
    size_t hg = 0, kana = 0, han = 0, lat = 0;
    for (char32_t c : s) { hg += Hg(c) || Jamo(c); kana += Kana(c); han += Han(c); lat += La(c); }
    const char* lg = hg ? "ko" : kana ? "ja" : (lat > 4 && !han) ? "en" : "ko";
    if (lang) *lang = lg;
    if (!hg && !kana && han) return U();        // 한자만 있는 줄(중국어 원문 등)은 이 음성이 읽지 못함
    if (lg[0] == 'k') s = SayKo(s);
    const U comma = lg[0] == 'j' ? U"、" : U", ";
    for (size_t i = 0; i < s.size(); ++i) {
        char32_t c = s[i], prev = 0;
        for (size_t k = o.size(); k; --k) if (!Ws(o[k - 1])) { prev = o[k - 1]; break; }
        if (Letter(c) || c == ',' || c == 0x3001) { o += c; continue; }
        if (Ws(c)) { if (!o.empty() && o.back() != ' ') o += ' '; continue; }
        if (Dots(c) || Dash(c) || (c == '.' && i + 1 < s.size() && s[i + 1] == '.') || (c == '-' && i + 1 < s.size() && s[i + 1] == '-')) {   // 말줄임표·줄표: 잠깐 쉼
            size_t e = i; while (e < s.size() && (Dots(s[e]) || Dash(s[e]) || s[e] == '.' || s[e] == '-')) ++e;
            i = e - 1;
            if (prev && !In(prev, U",.!?、。")) o += comma;
            continue;
        }
        if (c == 0x3002) { o += c; continue; }
        if (In(c, U".!?")) {
            if (c == '.' && i + 1 < s.size() && Closer(s[i + 1]) && i + 2 < s.size() && Hg(s[i + 2])) continue;   // "좋아."라고 → 좋아 라고
            if (prev == '?' || (c != '?' && In(prev, U".!"))) continue;
            if (c == '?' && (prev == '!' || prev == '.')) { while (!o.empty() && In(o.back(), U" .!")) o.pop_back(); }
            if (prev == ',') while (!o.empty() && In(o.back(), U" ,")) o.pop_back();
            if (!o.empty()) o += c;
            continue;
        }
        if (c == ':' || c == ';') { if (prev && !In(prev, U",.!?")) o += comma; continue; }
        if (c == '\'' && i && La(s[i - 1]) && i + 1 < s.size() && La(s[i + 1])) { o += c; continue; }   // don't
        if (c == '-' && i && La(s[i - 1])) { o += ' '; continue; }
        if (c == '~' || c == 0x301C || c == 0x223C) continue;   // 늘임표
        if (Closer(c) && i + 1 < s.size() && Hg(s[i + 1])) continue;   // 「화염구」를 → 화염구를
        if (!o.empty() && o.back() != ' ') o += ' ';                 // 따옴표·괄호·장식 기호
    }
    s.swap(o); o.clear();
    for (char32_t c : s) {   // 빈칸·쉼표 겹침 정리
        if (In(c, U",.!?、。")) while (!o.empty() && o.back() == ' ') o.pop_back();
        if ((c == ',' || c == 0x3001) && (o.empty() || In(o.back(), U",.!?、。"))) continue;
        if (c == ' ' && o.empty()) continue;
        o += c;
    }
    while (!o.empty() && In(o.back(), U" ,、")) o.pop_back();
    if (std::none_of(o.begin(), o.end(), Letter)) return U();
    if (!In(o.back(), U".!?。")) o += lg[0] == 'j' ? U'。' : U'.';
    return o;
}

// ---------------------------------------------------------------- 줄·문장 나누기
inline U Trim(const U& t, size_t a, size_t b) {
    U r; for (size_t i = a; i < b; ++i) if (!Invis(t[i])) r += t[i];
    size_t x = 0, y = r.size(); while (x < y && Ws(r[x])) ++x; while (y > x && Ws(r[y - 1])) --y;
    return r.substr(x, y - x);
}
// 읽지 않고 건너뛰는 줄: 태그 줄, 번역기 정보 줄과 칸 표지, 주소만 있는 줄
inline bool SkipLine(const U& v) {
    static const U whole[] = {U"[작품 소개]", U"[소개 끝]", U"[간략 요약]", U"[요약 끝]"};
    for (auto& w : whole) if (v == w) return true;
    static const U head[] = {U"파일 이름 · ", U"원문 정보 · ", U"번역 결과 · "};
    for (auto& w : head) if (At(v, 0, w)) return true;
    if (tag_line::is(v)) return true;
    return !v.empty() && UrlEnd(v, 0) == v.size();
}
// 한 줄 [a,b)를 문장으로
inline std::vector<std::pair<size_t, size_t>> Sentences(const U& t, size_t a, size_t b) {
    std::vector<std::pair<size_t, size_t>> r;
    size_t s = a, vis = 0, soft = 0;
    for (size_t i = a; i < b; ++i) {
        char32_t c = t[i];
        if (Letter(c)) ++vis;
        if (vis > 40 && (c == ',' || c == 0x3001 || c == 0xFF0C || Dots(c))) soft = i + 1;
        bool cjk = c == 0x3002 || c == 0xFF01 || c == 0xFF1F;
        if (cjk || c == '.' || c == '!' || c == '?') {
            size_t e = i + 1; bool dots = false;
            while (e < b && (In(t[e], U".!?。！？") || Dots(t[e]) || Closer(t[e]) || Invis(t[e]))) { if (Dots(t[e])) dots = true; ++e; }
            bool gap = e >= b || Ws(t[e]);
            bool abbr = c == '.' && ((i > a && Dg(t[i - 1]) && vis <= 3) || (i > a && La(t[i - 1]) && (i < a + 2 || !La(t[i - 2]))) ||
                                     (i > a + 1 && La(t[i - 1]) && La(t[i - 2]) && (i < a + 3 || !La(t[i - 3])) && Up(t[i - 2])));   // 1.  J.  Mr.
            bool multi = c == '.' && e > i + 1 && t[i + 1] == '.';   // "그게... 사실은": 말줄임표
            (void)dots;
            if ((gap && !abbr && !multi && vis >= 5) || (cjk && vis >= 5 && e < b && !Closer(t[e]))) { r.push_back({s, e}); s = e; vis = 0; soft = 0; }
            i = e - 1;
            continue;
        }
        if (vis >= 100) {   // 아주 긴 문장: 쉼표나 빈칸에서 나눔
            size_t cut = soft > s ? soft : 0;
            if (!cut) for (size_t k = i; k > s + 20; --k) if (Ws(t[k])) { cut = k; break; }
            if (!cut && vis >= 160) cut = i + 1;
            if (cut) { r.push_back({s, cut}); s = cut; soft = 0; vis = 0; for (size_t k = s; k <= i; ++k) if (Letter(t[k])) ++vis; }
        }
    }
    if (s < b) {
        bool any = false; for (size_t k = s; k < b; ++k) if (Letter(t[k])) any = true;
        if (any || r.empty()) r.push_back({s, b}); else r.back().second = b;
    }
    for (auto& p : r) { while (p.first < p.second && (Ws(t[p.first]) || Invis(t[p.first]))) ++p.first; while (p.second > p.first && (Ws(t[p.second - 1]) || Invis(t[p.second - 1]))) --p.second; }
    r.erase(std::remove_if(r.begin(), r.end(), [](const std::pair<size_t, size_t>& p) { return p.first >= p.second; }), r.end());
    return r;
}
// 한 줄에서 대사인 곳들. 문장 속 짧은 인용("제국"이, "가자"라고)은 지문으로 봄. 닫히지 않은 따옴표로 시작한 줄은 줄 끝까지 대사
inline std::vector<std::pair<size_t, size_t>> Talks(const U& t, size_t a, size_t b) {
    std::vector<std::pair<size_t, size_t>> r;
    auto close = [](char32_t c) { return c == '"' ? U"\"”" : c == 0x201C ? U"”\"" : c == 0x300C ? U"」" : c == 0x300E ? U"』" : nullptr; };
    size_t first = a; while (first < b && (Ws(t[first]) || Invis(t[first]))) ++first;
    size_t last = b; while (last > first && (Ws(t[last - 1]) || Invis(t[last - 1]))) --last;
    for (size_t i = first; i < last; ++i) {
        const char32_t* q = close(t[i]);
        if (!q) continue;
        size_t e = i + 1; while (e < last && !In(t[e], q)) ++e;
        if (e >= last) { if (i == first) r.push_back({i, b}); break; }
        size_t k = e; while (k > i + 1 && (Ws(t[k - 1]) || Invis(t[k - 1]) || In(t[k - 1], U"'’”"))) --k;
        const bool said = k > i + 1 && (In(t[k - 1], U".!?。！？~～♡♥") || Dots(t[k - 1]) || Dash(t[k - 1]));   // 문장으로 끝남
        size_t n = e + 1; while (n < last && Invis(t[n])) ++n;
        const bool apart = (n >= last || Ws(t[n]) || close(t[n])) && (i == first || Ws(t[i - 1]) || Closer(t[i - 1]) || In(t[i - 1], U".!?,"));
        if (apart && (said || (i == first && n >= last))) r.push_back({i, e + 1});
        i = e;
    }
    return r;
}
// 글(줄 끝은 '\n')을 읽을 차례대로. split: 한 줄에 있는 대사와 지문도 나눔 (목소리를 나누거나 감정 낭독일 때). skip: 건너뛸 줄의 시작 자리들 (글 앞 목차 등, 오름차순)
inline std::vector<Seg> Segments(const U& t, const Dict& dict, const std::vector<size_t>& skip = {}, bool split = false) {
    std::vector<Seg> r;
    auto rest = [&](int ms) { if (!r.empty()) r.back().pause = std::max(r.back().pause, ms); };
    for (size_t a = 0; a <= t.size();) {
        size_t b = t.find(U'\n', a); if (b == U::npos) b = t.size();
        U v = Trim(t, a, b);
        if (v.empty()) rest(650);
        else if (SkipLine(v) || std::binary_search(skip.begin(), skip.end(), a)) {}
        else if (std::none_of(v.begin(), v.end(), Letter)) {
            bool quiet = std::all_of(v.begin(), v.end(), [](char32_t c) { return Dots(c) || c == '.' || Ws(c) || Closer(c) || Opener(c) || In(c, U"!?,"); });
            rest(quiet ? 1000 : 1500);   // "……"는 잠시, 장면 구분 줄은 길게 쉼
        } else {
            size_t first = r.size();
            std::vector<std::pair<std::pair<size_t, size_t>, bool>> part;
            if (split) {
                size_t from = a;
                for (auto& q : Talks(t, a, b)) {
                    if (std::any_of(t.begin() + (long)from, t.begin() + (long)q.first, Letter)) part.push_back({{from, q.first}, false});
                    part.push_back({q, true}); from = q.second;
                }
                if (part.empty() || std::any_of(t.begin() + (long)from, t.begin() + (long)b, Letter)) part.push_back({{from, b}, false});
            } else part.push_back({{a, b}, false});
            for (auto& pt : part) for (auto& p : Sentences(t, pt.first.first, pt.first.second)) {
                Seg g; g.a = p.first; g.b = p.second; g.talk = pt.second;
                g.say = Say(t.substr(g.a, g.b - g.a), dict, &g.lang);
                if (g.say.empty()) { if (r.size() > first) rest(700); continue; }
                size_t e = g.b; while (e > g.a && (Closer(t[e - 1]) || t[e - 1] == '.')) --e;
                bool trail = e > g.a && (Dots(t[e - 1]) || Dash(t[e - 1]));
                g.pause = trail ? 600 : 300;
                r.push_back(std::move(g));
            }
            if (r.size() > first) rest(400);
        }
        a = b + 1;
    }
    return r;
}
// ---------------------------------------------------------------- 감정 낭독
// 대사 옆 지문("버럭 소리쳤다")과 문장 부호를 보고 빠르기 · 높낮이 · 크기를 조금씩 바꿈. 뚜렷한 단서가 있을 때만 바꾸고 애매하면 그대로 둠.
// 범위는 발음이 뭉개지지 않는 것으로 확인한 만큼만: 빠르기 0.85~1.06, 높낮이 0.95~1.06, 크기 -2~+4dB
struct Mood { const char32_t* const* cue; float speed, pitch, gain; int more; };
inline const Mood* MoodOf(const U& s) {
    static const char32_t* const cold[] = {U"비웃", U"쓴웃음", U"차갑게", U"싸늘", U"냉정하게", U"냉랭", U"무뚝뚝", U"쏘아붙", nullptr};
    static const char32_t* const shout[] = {U"소리쳤", U"소리치며", U"소리를 질", U"소리 질", U"소리를 지르", U"외쳤", U"외치며", U"고함", U"버럭", U"호통", U"절규했", U"절규하", U"악을 썼", U"악을 쓰", U"비명을 질", U"비명을 지르", nullptr};
    static const char32_t* const hush[] = {U"속삭", U"귓속말", U"나직이", U"나직하게", U"나지막", U"중얼거렸", U"중얼거리며", U"읊조", U"작은 목소리", U"목소리를 낮", U"숨죽여", nullptr};
    static const char32_t* const cry[] = {U"흐느", U"울먹", U"훌쩍", U"울음을", U"울부짖", U"눈물을 흘", U"눈물을 글썽", U"떨리는 목소리", U"목이 메", U"목소리가 떨", nullptr};
    static const char32_t* const weak[] = {U"한숨을", U"한숨 쉬", U"힘없이", U"힘겹게", U"지친 목소리", U"신음", U"고통스", U"맥없이", nullptr};
    static const char32_t* const laugh[] = {U"웃음을 터", U"깔깔", U"킥킥", U"키득", U"웃으며", U"웃었", U"미소를 지", U"미소 지", U"신나게", U"들뜬 목소리", nullptr};
    static const char32_t* const rush[] = {U"다급", U"황급", U"허겁지겁", U"숨 가쁘게", U"깜짝 놀라", U"화들짝", U"놀라 물었", U"놀라서 물었", nullptr};
    static const Mood m[] = {{cold, .95f, .96f, 0, 0}, {shout, 1.0f, 1.05f, 4, 0}, {hush, .90f, .97f, -1, 0}, {cry, .90f, 1.0f, -1, 100}, {weak, .89f, .97f, -1, 150}, {laugh, 1.02f, 1.04f, 1, 0}, {rush, 1.05f, 1.04f, 1.5f, 0}};
    for (auto& k : m) for (auto c = k.cue; *c; ++c) {
        size_t p = s.find(*c);
        if (p == U::npos) continue;
        if (s.find(U"않", p) != U::npos && s.find(U"않", p) < p + 10) continue;   // 소리치지 않았다
        return &k;
    }
    return nullptr;
}
// 대사 [a, b) 옆 지문에서 단서를 찾음: 뒤 문장 먼저, 없으면 앞 문장 (앞 문장이 다른 대사에 딸린 것이면 보지 않음)
inline const Mood* MoodNear(const U& t, size_t a, size_t b) {
    auto sp = [&](size_t i) { return Ws(t[i]) || Invis(t[i]); };
    auto quote = [](char32_t c) { return In(c, U"\"“”「」『』"); };
    size_t i = b; while (i < t.size() && i < b + 8 && sp(i)) ++i;
    if (i < t.size() && i < b + 8 && !quote(t[i])) {
        size_t e = i; while (e < t.size() && e < i + 60 && !In(t[e], U".!?\n") && !quote(t[e])) ++e;
        if (const Mood* m = MoodOf(t.substr(i, e - i))) return m;
    }
    size_t e = a; while (e > 0 && a - e < 8 && sp(e - 1)) --e;
    if (!e || quote(t[e - 1])) return nullptr;
    size_t s = e; while (s > 0 && In(t[s - 1], U".!?")) --s;
    while (s > 0 && e - s < 60 && !In(t[s - 1], U".!?\n") && !quote(t[s - 1])) --s;
    size_t k = s; while (k > 0 && s - k < 8 && sp(k - 1)) --k;
    if (k > 0 && quote(t[k - 1])) return nullptr;
    const size_t from = e - s > 22 ? e - 22 : s;   // 앞 문장은 끝부분(어떻게 말했는지)만
    return MoodOf(t.substr(from, e - from));
}
// segs의 자리는 t에서 off만큼 뒤 (t에는 앞뒤 글이 더 들어 있을 수 있음)
inline void Feel(const U& t, size_t off, std::vector<Seg>& segs) {
    for (auto& g : segs) {
        const size_t a = off + g.a, b = off + g.b;
        int n = 0; bool noise = true, bang = false, dots = false;
        for (size_t i = a; i < b; ++i) {
            const char32_t c = t[i];
            if (Letter(c)) { ++n; if (!In(c, U"으윽크끄읏응흑엉아악하앙훌쩍흐끅헉헙흡ㅠㅜ")) noise = false; }
            if (c == '!' || c == 0xFF01) bang = true;
            if (Dots(c) || (c == '.' && i + 1 < b && t[i + 1] == '.')) dots = true;
        }
        if (!n) continue;
        if (!g.talk) { if (bang && n <= 8) g.gain = 2; continue; }   // 지문은 담담하게. "쿵!" 같은 소리말만 조금 크게
        size_t qa = a, qb = b;                                      // 이 문장이 든 대사 전체
        size_t la = a; while (la > 0 && t[la - 1] != '\n') --la;
        size_t lb = b; while (lb < t.size() && t[lb] != '\n') ++lb;
        for (auto& q : Talks(t, la, lb)) if (q.first <= a && b <= q.second) { qa = q.first; qb = q.second; }
        const Mood* m = MoodNear(t, qa, qb);
        float sp = 1, pi = 1, db = 0; int more = 0;
        if (m) { sp = m->speed; pi = m->pitch; db = m->gain; more = m->more; }
        else if (bang) { pi = 1.04f; db = 2; }
        if (dots) { sp *= .94f; more += 150; }
        if (noise) { sp = std::max(.93f, std::min(1.0f, sp)); pi = 1; }   // 신음 · 울음소리는 꾸미지 않음 (크기와 쉼만)
        else if (n <= 3) sp = std::max(.92f, std::min(1.0f, sp));         // 아주 짧은 말은 뭉개지기 쉬움
        g.speed = std::max(.85f, std::min(1.06f, sp)); g.pitch = std::max(.95f, std::min(1.06f, pi));
        g.gain = std::max(-2.0f, std::min(4.0f, db)); g.more = more;
    }
}
// 만든 소리의 높낮이와 크기를 바꿈 (빠르기는 만들 때 speed / pitch로 맞춰 둠). 큰 소리는 눌러서 찢어지지 않게 함
inline void Shape(std::vector<short>& p, float pitch, float gain) {
    if (p.size() < 8) return;
    if (pitch != 1) {
        const size_t n = (size_t)((double)p.size() / pitch);
        std::vector<short> r(n);
        for (size_t i = 0; i < n; ++i) {
            const double x = (double)i * pitch; const size_t k = (size_t)x; const double f = x - (double)k;
            auto at = [&](size_t j) { return (double)p[std::min(j, p.size() - 1)]; };
            const double y0 = at(k ? k - 1 : 0), y1 = at(k), y2 = at(k + 1), y3 = at(k + 2);
            const double v = y1 + .5 * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3 + f * (3 * (y1 - y2) + y3 - y0)));
            r[i] = (short)std::max(-32767.0, std::min(32767.0, v));
        }
        p.swap(r);
    }
    if (gain != 0) {
        const double g = std::pow(10.0, gain / 20) / 32768;
        for (short& s : p) {
            double x = s * g, a = std::fabs(x);
            if (a > .7) x = (x < 0 ? -1 : 1) * (.7 + .27 * std::tanh((a - .7) / .27));
            s = (short)(x * 32767);
        }
    }
}
// 고급 설정의 "원래 글=읽을 말|원래 글=읽을 말"
inline bool ParseDict(const U& v, Dict& d) {
    d.clear();
    for (size_t a = 0; a < v.size();) {
        size_t b = v.find(U'|', a); if (b == U::npos) b = v.size();
        U it = Trim(v, a, b); a = b + 1;
        if (it.empty()) continue;
        size_t e = it.find(U'=');
        if (e == U::npos || e == 0) return false;
        U k = Trim(it, 0, e), w = Trim(it, e + 1, it.size());
        if (k.empty()) return false;
        d.push_back({k, w});
    }
    std::stable_sort(d.begin(), d.end(), [](const std::pair<U, U>& x, const std::pair<U, U>& y) { return x.first.size() > y.first.size(); });
    return true;
}
}  // namespace tts_text

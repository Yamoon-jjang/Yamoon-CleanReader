// 야문 클린리더 - 태그 줄 알아보기 (플랫폼 독립, 헤더만) (v2.11.0). 정리 엔진과 소리 내어 읽기가 함께 씀.
// "태그 : 무협, 회귀" "태그 · #무협 #회귀" "[태그] 무협 / 회귀" "■ 작품 태그 ▶ …" "Tags: …" "#무협 #회귀 #성장"
// 이름과 값 사이의 구분 문자는 목록을 두지 않음: 글자·숫자·문장 끝·따옴표가 아닌 것은 모두 구분 문자로 봄.
#pragma once
#include <string>
#include <string_view>

namespace tag_line {
typedef std::u32string_view V;
struct Info { bool tag = false; bool hash = false; size_t value = 0; };   // value: 값이 시작하는 자리. hash: 이름 없이 #낱말만 늘어놓은 줄

inline bool ws(char32_t c) { return c == ' ' || c == '\t' || c == 0x3000 || c == 0xA0 || (c >= 0x2000 && c <= 0x200A); }
inline bool in(char32_t c, const char32_t* s) { for (; *s; ++s) if (*s == c) return true; return false; }
inline bool hg(char32_t c) { return c >= 0xAC00 && c <= 0xD7A3; }
inline bool hash(char32_t c) { return c == '#' || c == 0xFF03; }
inline bool comma(char32_t c) { return in(c, U",，、､"); }
inline bool term(char32_t c) { return in(c, U".!?。！？…‥"); }
inline bool quote(char32_t c) { return in(c, U"\"'“”‘’「」『』«»‹›＂＇"); }
inline bool open(char32_t c) { return in(c, U"[［【〔〖(（{｛<＜〈《⟨⟪"); }
inline bool close(char32_t c) { return in(c, U"]］】〕〗)）}｝>＞〉》⟩⟫"); }
inline bool colon(char32_t c) { return in(c, U":：﹕︰∶꞉ː"); }
inline bool letter(char32_t c) {
    if (c < 0x80) return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    return hg(c) || (c >= 0x3131 && c <= 0x318E && c != 0x318D) || (c >= 0x3041 && c <= 0x30FA) || c == 0x30FC || (c >= 0x3400 && c <= 0x9FFF) ||
           (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7) || (c >= 0x370 && c <= 0x52F) || (c >= 0xFF10 && c <= 0xFF19) || (c >= 0xFF21 && c <= 0xFF3A) || (c >= 0xFF41 && c <= 0xFF5A);
}
inline V trim(V v) { while (!v.empty() && ws(v.front())) v.remove_prefix(1); while (!v.empty() && ws(v.back())) v.remove_suffix(1); return v; }
// 태그 이름의 길이 (없으면 0)
inline size_t label(V v) {
    static const char32_t* pre[] = {U"작품", U"소설", U"주요", U"관련", U"검색", U"장르", U"핵심", U"세부", U"추천"};
    static const char32_t* names[] = {U"해시태그", U"해쉬태그", U"태그", U"키워드", U"ハッシュタグ", U"タグ", U"キーワード", U"标签", U"標籤", U"关键词", U"關鍵詞", U"關鍵字",
                                      U"hashtags", U"hashtag", U"tags", U"tag", U"keywords", U"keyword"};
    auto starts = [&](size_t i, V w) {
        if (v.size() < i + w.size()) return false;
        for (size_t k = 0; k < w.size(); ++k) { char32_t c = v[i + k]; if (c >= 'A' && c <= 'Z') c += 32; if (c != w[k]) return false; }
        return true;
    };
    size_t i = 0;
    for (auto p : pre) if (starts(0, p)) { i = V(p).size(); while (i < v.size() && ws(v[i])) ++i; break; }
    for (size_t at : {i, size_t(0)}) for (auto n : names) if (starts(at, n)) {
        size_t e = at + V(n).size();
        if (e < v.size() && letter(v[e])) return 0;   // 태그를, 태그라는, tagged
        return e;
    }
    return 0;
}
// 짧은 낱말을 늘어놓은 값인지: "무협, 회귀" "무협/회귀" "#무협 #회귀". items: 낱말 수
inline bool list(V v, int& items, int maxWords = 3) {
    items = 0; int words = 0; size_t run = 0; bool inItem = false;
    for (char32_t c : v) {
        if (letter(c)) { if (!inItem) { ++items; inItem = true; words = 0; } if (!run) ++words; if (++run > 16 || words > maxWords) return false; continue; }
        if (ws(c)) { run = 0; continue; }
        if (quote(c)) return false;
        if (in(c, U"-‐'’_.&+") && run) continue;       // 낱말 안의 부호: SF-판타지
        inItem = false; run = 0;                          // 그 밖의 부호는 모두 낱말 사이
    }
    return items > 0;
}
// #낱말만 늘어놓은 줄 (둘 이상). 낱말 사이는 빈칸이나 부호
inline bool hashes(V v, int least = 2) {
    int n = 0; bool word = false, tok = false;
    for (char32_t c : v) {
        if (hash(c)) { tok = true; word = false; continue; }
        if (letter(c)) { if (!tok) return false; if (!word) { ++n; word = true; } continue; }
        if (ws(c) || comma(c)) { tok = false; word = false; continue; }
        if (tok && word && !quote(c)) continue;           // #SF-판타지, #회귀/빙의
        if (quote(c)) return false;
    }
    return n >= least;
}
inline Info look(V v) {   // v: 보이는 글자만 남긴 한 줄
    Info r;
    v = trim(v);
    if (v.empty()) return r;
    if (hash(v[0]) && hashes(v)) { r.tag = r.hash = true; return r; }
    size_t i = 0; bool br = false;
    while (i < v.size() && i < 6 && !letter(v[i])) { if (quote(v[i]) || term(v[i]) || comma(v[i])) return r; br |= open(v[i]); ++i; }   // ■ ▶ - [ 등 앞 장식
    size_t n = i < v.size() ? label(v.substr(i)) : 0;
    if (!n) return r;
    i += n;
    bool sep = false, col = false, end = false;
    while (i < v.size() && !letter(v[i]) && !hash(v[i])) {
        char32_t c = v[i];
        if (quote(c) || term(c) || comma(c)) { if (!col) return r; break; }
        if (!ws(c)) { sep = true; col |= colon(c); end |= close(c); }
        ++i;
    }
    V val = trim(v.substr(i));
    r.value = i;
    if (val.empty()) { r.tag = sep || br || v.size() == n; return r; }                    // "태그:" 또는 "[태그]"만 있는 줄
    if (hash(val[0]) && hashes(val, 1)) { r.tag = true; return r; }
    int items = 0; bool ls = list(val, items);
    bool endTerm = term(val.back()) || quote(val.back());
    if (br && !end && close(val.back())) { ls = list(val.substr(0, val.size() - 1), items); endTerm = false; }   // [태그 : 무협, 회귀]
    if (endTerm) { int k = 0; r.tag = sep && items >= 3 && list(val, k, 2); return r; }   // 문장으로 끝나면 이미 본문이 붙은 줄일 수 있음
    if (col) r.tag = !quote(val[0]);
    else if (sep) r.tag = ls;
    else r.tag = ls && items >= 2;                                                       // "태그 무협, 회귀"
    return r;
}
inline bool is(V v) { return look(v).tag; }
// 태그 뒤에 본문이 이미 붙어 버린 줄에서 본문이 시작하는 자리 (알 수 없으면 0). gap: 그 앞이 빈칸이면 참
// "#성장 #어두움이 소설은 …" "#성장 #어두움 그는 문을 …" "태그 : 무협, 회귀 이 작품은 …"
inline size_t glued(V v) {
    Info f = look(v);
    if (f.tag) return 0;
    size_t a = 0; while (a < v.size() && ws(v[a])) ++a;
    size_t b = v.size(); while (b > a && ws(v[b - 1])) --b;
    if (b - a < 12 || !(term(v[b - 1]) || quote(v[b - 1]))) return 0;
    size_t lead = a; while (lead < b && lead < a + 6 && !letter(v[lead]) && !hash(v[lead])) ++lead;
    const bool named = lead < b && !hash(v[lead]) && label(v.substr(lead)) > 0;
    if (!named && !hash(v[a])) return 0;
    auto intro = [&](size_t i) {   // 소개글의 첫머리: 이 소설은 / 본 작품은 …
        if (i + 3 > b || !(v[i] == U'이' || v[i] == U'본')) return false;
        size_t k = i + 1; while (k < b && ws(v[k])) ++k;
        for (V w : {V(U"소설"), V(U"작품"), V(U"이야기"), V(U"글"), V(U"책"), V(U"웹소설"), V(U"작")})
            if (v.substr(k, w.size()) == w && k + w.size() < b && in(v[k + w.size()], U"은는의에을이")) return k > i + 1 || v[i] == U'본';
        return false;
    };
    size_t first = v.find_first_of(U"#＃");
    if (first != V::npos && first < b) {
        int n = 0; size_t i = first, e = first;   // #낱말이 이어지는 데까지
        while (i < b && hash(v[i])) { size_t k = i + 1; while (k < b && !ws(v[k]) && !comma(v[k]) && !hash(v[k])) ++k; if (k == i + 1) return 0; ++n; e = k; while (k < b && (ws(v[k]) || comma(v[k]))) ++k; i = k; }
        if ((!named && n < 2) || i >= b || i == e) return 0;
        if (v.substr(i, b - i).find_first_of(U"#＃") != V::npos) return 0;
        if (e - 1 > first + 1 && intro(e - 1)) return e - 1;                                 // #어두움이 소설은
        if (in(v[e - 1], U"은는이가을를의에도와과로만고며")) return 0;                        // 마지막 태그에 본문 조각이 붙었는지 알 수 없음
        for (size_t k = e; k < i; ++k) if (comma(v[k])) return 0;
        return i;
    }
    // 쉼표로 늘어놓은 태그: 소개글 첫머리가 분명할 때만
    if (!named) return 0;
    for (size_t i = lead + 3; i + 3 < b; ++i) if (intro(i) && (ws(v[i - 1]) || hg(v[i - 1])) && is(v.substr(a, i - a))) return i;
    return 0;
}
}  // namespace tag_line

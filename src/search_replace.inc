// ---------------------------------------------------------------------------
// 찾기·바꾸기 창 (정리 결과 칸의 글을 직접 찾아 바꿈)
// 보이지 않는 서식 문자는 찾을 때 건너뛰고, 바꿀 때도 그 자리에 그대로 남김
static HWND g_rpFind, g_rpRepl, g_rpFindX, g_rpReplX, g_rpInfo;
static bool g_rpExpanded = false;
// 창을 닫았다 열어도 찾을 말·바꿀 말·옵션·기록은 그대로 (프로그램을 켜 둔 동안)
static wstring g_rpLastFind, g_rpLastRepl;
static std::vector<wstring> g_rpHistF, g_rpHistR;
static bool g_rpOpt[5] = {false, false, false, false, false};
static void RpSaveState() {
    auto txt = [](HWND c) { int n = GetWindowTextLengthW(c); wstring w(n + 1, 0); GetWindowTextW(c, &w[0], n + 1); w.resize(n); return w; };
    auto hist = [](HWND c) {
        std::vector<wstring> v;
        int n = (int)SendMessageW(c, CB_GETCOUNT, 0, 0);
        for (int i = 0; i < n; ++i) {
            int l = (int)SendMessageW(c, CB_GETLBTEXTLEN, i, 0);
            if (l <= 0) continue;
            wstring w(l + 1, 0);
            SendMessageW(c, CB_GETLBTEXT, i, (LPARAM)&w[0]);
            w.resize(l);
            v.push_back(w);
        }
        return v;
    };
    g_rpLastFind = txt(g_rpFind); g_rpLastRepl = txt(g_rpRepl);
    g_rpHistF = hist(g_rpFind); g_rpHistR = hist(g_rpRepl);
    int ids[] = {ID_RP_CASE, ID_RP_WORD, ID_RP_UP, ID_RP_REGEX, ID_RP_JOSA};
    for (int i = 0; i < 5; ++i) g_rpOpt[i] = Checked(GetDlgItem(g_rpWnd, ids[i]));
}
static void RpLoadState(HWND h) {
    for (auto& w : g_rpHistF) SendMessageW(g_rpFind, CB_ADDSTRING, 0, (LPARAM)w.c_str());
    for (auto& w : g_rpHistR) SendMessageW(g_rpRepl, CB_ADDSTRING, 0, (LPARAM)w.c_str());
    SetWindowTextW(g_rpFind, g_rpLastFind.c_str());
    SetWindowTextW(g_rpRepl, g_rpLastRepl.c_str());
    int ids[] = {ID_RP_CASE, ID_RP_WORD, ID_RP_UP, ID_RP_REGEX, ID_RP_JOSA};
    for (int i = 0; i < 5; ++i) SetToggle(GetDlgItem(h, ids[i]), g_rpOpt[i]);
}
static wstring g_rpUndoBefore, g_rpUndoAfter;  // 모두 바꾸기 되돌리기 (Ctrl+Z)
struct RpHit { size_t a, b; wstring rep; size_t e = 0; };  // a~b 찾은 말, a~e 바꿀 범위 (조사 맞춤이면 뒤 조사까지)
// All matches are stored in ascending source order. Reuse that order for O(log N)
// navigation rather than rescanning up to 200,000 matches on every Find click.
static size_t RpHitFrom(const std::vector<RpHit>& hits, size_t position) {
    return (size_t)(std::lower_bound(hits.begin(), hits.end(), position,
        [](const RpHit& h, size_t pos) { return h.a < pos; }) - hits.begin());
}
static bool RpWordCh(wchar_t c) {
    return iswalnum(c) || c == L'_' || (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0x3131 && c <= 0x318E) || (c >= 0x4E00 && c <= 0x9FFF) ||
           (c >= 0x3040 && c <= 0x30FF);
}
static wchar_t RpFold(wchar_t c) { return (c >= L'A' && c <= L'Z') ? (wchar_t)(c + 32) : (c >= 0xFF21 && c <= 0xFF3A) ? (wchar_t)(c + 32) : c; }
static wstring RpGet(HWND combo, HWND multi) {
    HWND e = g_rpExpanded ? multi : combo;
    int n = GetWindowTextLengthW(e);
    wstring s(n + 1, 0);
    GetWindowTextW(e, &s[0], n + 1);
    s.resize(n);
    wstring o;  // 줄 끝은 칸 안과 같이 \r 하나로
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\r' && i + 1 < s.size() && s[i + 1] == L'\n') { o += L'\r'; ++i; }
        else if (s[i] == L'\n') o += L'\r';
        else o += s[i];
    }
    return o;
}
// 결과 칸의 글 (칸 안의 위치와 같게 줄 끝은 \r)
static wstring RpHay() {
    wstring w = GetRichText(g_dst), o;
    o.reserve(w.size());
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] == L'\r' && i + 1 < w.size() && w[i + 1] == L'\n') { o += L'\r'; ++i; }
        else o += w[i];
    }
    return o;
}
static bool RpSearch(const wstring& hay, std::vector<RpHit>& hits, wstring& err) {
    hits.clear();
    wstring q = RpGet(g_rpFind, g_rpFindX), repl = RpGet(g_rpRepl, g_rpReplX);
    wstring q2;
    for (wchar_t c : q) if (!IsInvisibleCh((char32_t)c)) q2 += c;
    q = q2;
    if (q.empty()) { err = L"찾을 말을 적어 주세요."; return false; }
    bool cs = Checked(GetDlgItem(g_rpWnd, ID_RP_CASE)), word = Checked(GetDlgItem(g_rpWnd, ID_RP_WORD));
    bool rx = Checked(GetDlgItem(g_rpWnd, ID_RP_REGEX));
    // 조사 맞춤: 일반 찾기에서 찾을 말·바꿀 말이 모두 한글로 끝날 때만 (서윤 → 유나: 서윤은 → 유나는)
    const bool josa = !rx && Checked(GetDlgItem(g_rpWnd, ID_RP_JOSA)) && !q.empty() && rt::Syl(q.back()) && !repl.empty() && rt::Syl(repl.back());
    // 일반 글에는 보이지 않는 서식 문자가 거의 없다. 이때는 별도 위치표(글자당 size_t)를 만들지 않는다.
    bool stripped = false;
    for (wchar_t c : hay) if (IsInvisibleCh((char32_t)c)) { stripped = true; break; }
    wstring filtered;
    std::vector<size_t> vp;
    if (stripped) {
        filtered.reserve(hay.size()); vp.reserve(hay.size());
        for (size_t i = 0; i < hay.size(); ++i)
            if (!IsInvisibleCh((char32_t)hay[i])) { filtered += hay[i]; vp.push_back(i); }
    }
    const wstring& vis = stripped ? filtered : hay;
    auto wordOk = [&](size_t s, size_t e) {
        if (!word) return true;
        if (s > 0 && RpWordCh(vis[s - 1]) && RpWordCh(vis[s])) return false;
        if (e < vis.size() && RpWordCh(vis[e]) && RpWordCh(vis[e - 1]) && !(josa && rt::ParticleAt(vis, e, q.back()))) return false;  // 조사는 단어 경계로 봄
        return true;
    };
    auto add = [&](size_t s, size_t e, const wstring& rep) {
        RpHit h; h.a = stripped ? vp[s] : s; h.b = stripped ? vp[e - 1] + 1 : e; h.rep = rep; h.e = h.b;
        if (josa) {  // 뒤에 붙은 조사를 바꿀 말의 받침에 맞춤 (보이는 글 기준으로 보고, 바꿀 범위를 조사 끝까지 넓힘)
            wstring part;
            size_t used = rt::FixJosa(vis, e, q.back(), rep.back(), part);
            if (used) { h.e = stripped ? vp[e + used - 1] + 1 : e + used; h.rep += part; }
        }
        if (stripped) for (size_t k = h.a; k < h.e; ++k)
            if (IsInvisibleCh((char32_t)hay[k])) h.rep += hay[k];  // 서식 문자는 남김
        hits.push_back(h);
    };
    const size_t kMax = 200000;
    if (!rx) {
        wstring V, Q = q;
        const wstring* searchText = &vis;
        if (!cs) {
            V = vis;
            for (auto& c : V) c = RpFold(c);
            for (auto& c : Q) c = RpFold(c);
            searchText = &V;
        }
        size_t pos = 0;
        while (hits.size() < kMax) {
            size_t k = searchText->find(Q, pos);
            if (k == wstring::npos) break;
            if (wordOk(k, k + Q.size())) { add(k, k + Q.size(), repl); pos = k + Q.size(); }
            else pos = k + 1;
        }
        return true;
    }
    try {
        auto fl = std::regex::ECMAScript | (cs ? std::regex::flag_type(0) : std::regex::icase);
        // 정규식에 줄바꿈(\n 또는 여러 줄 칸의 줄바꿈)이 있으면 글 전체에서, 없으면 한 줄씩 찾음
        bool multi = q.find(L'\r') != wstring::npos || q.find(L"\\n") != wstring::npos;
        for (auto& c : q) if (c == L'\r') c = L'\n';
        std::wregex re(q, fl);
        auto fixRep = [](wstring r) {  // 바꿀 말의 \n 은 줄바꿈
            for (size_t k = 0; (k = r.find(L"\\n", k)) != wstring::npos;) r.replace(k, 2, L"\r");
            return r;
        };
        // 긴 글은 나눠서 찾음 (정규식 엔진이 아주 긴 글에서 멈추지 않도록)
        // 여러 줄: 빈 줄 묶음이 갈리지 않게 "줄바꿈 다음 글자" 자리에서 나눔 / 한 줄: 긴 줄은 공백에서 나눔
        // One-line patterns can scan vis directly; no full-document duplicate or
        // per-chunk temporary substrings are needed for regex iteration.
        wstring multiline;
        if (multi) {
            multiline = vis;
            for (auto& c : multiline) if (c == L'\r') c = L'\n';
        }
        const wstring& all = multi ? multiline : vis;
        auto run = [&](size_t base, size_t len) {
            auto first = all.cbegin() + (std::ptrdiff_t)base;
            auto last = first + (std::ptrdiff_t)len;
            for (std::wsregex_iterator it(first, last, re), end; it != end && hits.size() < kMax; ++it) {
                const std::wsmatch& m = *it;
                if (m.length(0) == 0) continue;
                size_t s = base + (size_t)m.position(0), e = s + (size_t)m.length(0);
                if (!wordOk(s, e)) continue;
                if ((vis[s] >= 0xDC00 && vis[s] <= 0xDFFF) || (vis[e - 1] >= 0xD800 && vis[e - 1] <= 0xDBFF)) continue;  // 이모지 반쪽
                wstring r = m.format(repl);
                for (auto& c : r) if (c == L'\n') c = L'\r';
                add(s, e, fixRep(r));
            }
        };
        const size_t kChunk = 2000;
        if (multi) {
            size_t pos = 0, N = all.size();
            while (pos < N && hits.size() < kMax) {
                size_t end = std::min(N, pos + kChunk * 2);
                if (end < N) {
                    size_t k = end, lim = std::min(N, end + kChunk * 2);
                    while (k < lim && !(all[k - 1] == L'\n' && all[k] != L'\n')) ++k;
                    if (k < lim) end = k;
                }
                run(pos, end - pos);
                pos = end;
            }
            return true;
        }
        size_t ls = 0;
        while (ls <= vis.size() && hits.size() < kMax) {  // 한 줄씩 (^ $ 가 줄 처음·끝)
            size_t le = vis.find(L'\r', ls);
            if (le == wstring::npos) le = vis.size();
            size_t pos = ls;
            while (pos < le) {
                size_t end = le;
                if (le - pos > kChunk) {
                    end = pos + kChunk;
                    size_t k = end;
                    while (k > pos + kChunk / 2 && vis[k - 1] != L' ') --k;
                    if (k > pos + kChunk / 2) end = k;
                }
                run(pos, end - pos);
                pos = end;
            }
            ls = le + 1;
        }
    } catch (...) {
        err = L"정규식 문법이 맞지 않거나 너무 복잡합니다.";
        hits.clear();
        return false;
    }
    return true;
}
// 같은 문서·같은 검색 조건에서는 전체 텍스트 추출과 정규식/일반 검색을 반복하지 않는다.
// 문서 내용 변경은 SetRichText 및 결과 칸 EN_CHANGE에서 g_rpTextSerial로 감지한다.
static wstring g_rpCacheHay, g_rpCacheFind, g_rpCacheRepl, g_rpCacheError;
static std::vector<RpHit> g_rpCacheHits;
static unsigned long long g_rpCacheSerial = 0, g_rpCacheGen = 0;  // g_rpCacheGen: 찾은 결과가 새로 만들어질 때마다 (찾은 곳 목록이 따라감)
static bool g_rpCacheValid = false, g_rpCacheOk = false;
static bool g_rpCacheCase = false, g_rpCacheWord = false, g_rpCacheRegex = false, g_rpCacheJosa = false;
static bool RpSearchCached(wstring& err) {
    const wstring q = RpGet(g_rpFind, g_rpFindX), t = RpGet(g_rpRepl, g_rpReplX);
    const bool cs = Checked(GetDlgItem(g_rpWnd, ID_RP_CASE));
    const bool word = Checked(GetDlgItem(g_rpWnd, ID_RP_WORD));
    const bool rx = Checked(GetDlgItem(g_rpWnd, ID_RP_REGEX));
    const bool josa = Checked(GetDlgItem(g_rpWnd, ID_RP_JOSA));
    const bool searchChanged = !g_rpCacheValid || g_rpCacheSerial != g_rpTextSerial ||
        g_rpCacheFind != q || g_rpCacheCase != cs ||
        g_rpCacheWord != word || g_rpCacheRegex != rx || g_rpCacheJosa != josa;
    if (searchChanged) {
        g_rpCacheHay = RpHay();
        g_rpCacheOk = RpSearch(g_rpCacheHay, g_rpCacheHits, g_rpCacheError);
        g_rpCacheFind = q; g_rpCacheRepl = t;
        g_rpCacheCase = cs; g_rpCacheWord = word; g_rpCacheRegex = rx; g_rpCacheJosa = josa;
        g_rpCacheSerial = g_rpTextSerial;
        g_rpCacheValid = true;
        ++g_rpCacheGen;
    } else if (g_rpCacheRepl != t) {
        // Literal search positions do not depend on the replacement text.
        // Keep original invisible characters inside every match, as before.
        if (!rx && !josa && g_rpCacheOk) {
            for (auto& h : g_rpCacheHits) {
                h.rep = t;
                for (size_t k = h.a; k < h.e; ++k)
                    if (IsInvisibleCh((char32_t)g_rpCacheHay[k])) h.rep += g_rpCacheHay[k];
            }
        } else {
            // Regex replacement can contain capture references ($1 etc.).
            // Re-evaluate those formats without extracting the document again.
            // (조사 맞춤도 바꿀 말의 받침에 따라 바꿀 범위가 달라지므로 다시 찾음)
            g_rpCacheOk = RpSearch(g_rpCacheHay, g_rpCacheHits, g_rpCacheError);
            ++g_rpCacheGen;
        }
        g_rpCacheRepl = t;
    }
    err = g_rpCacheError;
    return g_rpCacheOk;
}
static void RpInfo(const wstring& s) { SetWindowTextW(g_rpInfo, s.c_str()); }
// ---------------------------------------------------------------------------
// 찾은 곳 모두 표시: 지금 고른 곳은 파란 바탕, 나머지는 노란 바탕 (어두운 배색은 어두운 황토·진한 파랑)
// 글 전체를 칠하지 않고 화면에 보이는 부분(앞뒤 한 화면 여유)만 칠함 — 큰 글에서 찾은 곳이 수만 곳이어도
// 걸리는 시간이 같음. 찾기 창이 열려 있는 동안 짧은 간격으로 보이는 범위·글·찾은 결과·고른 곳·배색을 확인해
// 달라졌을 때만 다시 칠함 (창 크기·전체 화면·글자 크기·줄 간격·쪽 넘김·휠·목차 이동 모두 같은 방식).
// 색은 화면 표시일 뿐: 저장하는 글에는 들어가지 않고, 되돌리기(Ctrl+Z) 기록에도 남기지 않음.
static long g_rpMarkLo = -1, g_rpMarkHi = -1;   // 지금 칠해 둔 범위 (이 안의 바탕색만 바꿈)
static unsigned long long g_rpMarkSerial = 0;
static size_t g_rpMarkCount = 0;
static LONG g_rpMarkSelA = -1, g_rpMarkSelB = -1;
static COLORREF g_rpMarkCur = 0, g_rpMarkOther = 0;
static bool g_rpSelHidden = false;
static HWND g_rpMarkWnd = nullptr;   // 칠한 글 칸 (모드를 바꾸며 글 칸이 새로 만들어지면 지난 상태는 버림)
static void RpMarkFollowWnd() {
    if (g_rpMarkWnd == g_dst) return;
    g_rpMarkWnd = g_dst; g_rpMarkLo = g_rpMarkHi = -1; g_rpSelHidden = false; g_rpMarkCount = 0; g_rpMarkSelA = g_rpMarkSelB = -1;
}
static const size_t kRpMarkMax = 2000;  // 한 번에 칠하는 곳 수의 상한 (한 글자 찾기처럼 화면에 아주 많을 때)
static void RpMarkColors(COLORREF& other, COLORREF& cur) {
    COLORREF fg, bg;
    if (g_reading) ViewColors(fg, bg); else { fg = col::editText; bg = col::editBg; }
    double lum = (0.299 * GetRValue(bg) + 0.587 * GetGValue(bg) + 0.114 * GetBValue(bg)) / 255.0;
    if (lum < 0.45) { other = RGB(102, 82, 22); cur = RGB(30, 80, 200); }   // 어두운 배색: 글자색은 그대로 두고 읽히는 어두운 색
    else { other = RGB(255, 232, 120); cur = RGB(110, 170, 255); }        // 밝은 배색: 노랑 · 파랑
}
static bool RpSetBack(ITextDocument* doc, long a, long b, long color) {
    ITextRange* r = nullptr;
    if (FAILED(doc->Range(a, b, &r)) || !r) return false;
    bool ok = false;
    ITextFont* f = nullptr;
    if (SUCCEEDED(r->GetFont(&f)) && f) { ok = SUCCEEDED(f->SetBackColor(color)); f->Release(); }
    r->Release();
    return ok;
}
static void RpShowSel(bool show) {  // 지금 고른 곳이 찾은 곳이면 선택 표시 대신 파란 바탕이 보이게
    if (g_rpSelHidden == !show || !g_dst) return;
    SendMessageW(g_dst, EM_HIDESELECTION, show ? FALSE : TRUE, 0);
    g_rpSelHidden = !show;
}
// 칠해 둔 범위를 원래 바탕(자동)으로. 글에 다른 바탕색은 없으므로 범위가 조금 어긋나도(글을 고친 뒤) 해가 없음
static void RpMarkPaint(long lo, long hi, const std::vector<RpHit>* hits, LONG selA, LONG selB, COLORREF other, COLORREF cur) {
    ITextDocument* doc = TomDocOf(g_dst);
    if (!doc) return;
    bool ol = g_loading, os = g_syncing;
    g_loading = true; g_syncing = true;  // 바뀜·선택 알림 무시 (글은 그대로)
    {
        RoUnlock unlock(g_dst);
        doc->Undo(tomSuspend, nullptr);
        if (g_rpMarkLo >= 0) RpSetBack(doc, g_rpMarkLo, g_rpMarkHi, tomAutoColor);
        g_rpMarkLo = g_rpMarkHi = -1;
        if (hits) {
            size_t i = RpHitFrom(*hits, (size_t)lo), n = 0;
            // 범위 앞에서 시작해 범위 안으로 들어오는 곳
            if (i > 0 && (*hits)[i - 1].b > (size_t)lo) --i;
            for (; i < hits->size() && (*hits)[i].a < (size_t)hi && n < kRpMarkMax; ++i, ++n) {
                const RpHit& h = (*hits)[i];
                bool now = (LONG)h.a == selA && (LONG)h.b == selB;
                RpSetBack(doc, (long)h.a, (long)h.b, (long)(now ? cur : other));
            }
            g_rpMarkLo = lo; g_rpMarkHi = hi;
        }
        doc->Undo(tomResume, nullptr);
    }
    doc->Release();
    g_loading = ol; g_syncing = os;
}
static void RpMarkClear() {
    RpMarkFollowWnd();
    if (g_rpMarkLo >= 0) RpMarkPaint(0, 0, nullptr, -1, -1, 0, 0);
    RpShowSel(true);
    g_rpMarkCount = 0; g_rpMarkSelA = g_rpMarkSelB = -1;
}
static void RpMarkTick() {
    if (!g_rpWnd || !g_dst) return;
    RpMarkFollowWnd();
    // 글이 바뀌었으면(읽기·정리 모드 전환, 다시 정리, 직접 고침) 잠깐(0.3초) 그대로일 때 같은 조건으로 다시 찾아 표시
    static unsigned long long staleSerial = 0;
    static DWORD staleSince = 0;
    if (!g_busy && g_rpCacheValid && g_rpCacheSerial != g_rpTextSerial && !g_text.empty() && !RpGet(g_rpFind, g_rpFindX).empty()) {
        if (staleSerial != g_rpTextSerial) { staleSerial = g_rpTextSerial; staleSince = GetTickCount(); }
        else if (GetTickCount() - staleSince >= 300) { wstring err; RpSearchCached(err); }
    }
    const bool valid = !g_busy && g_rpCacheValid && g_rpCacheOk && g_rpCacheSerial == g_rpTextSerial && !g_rpCacheHits.empty();
    if (!valid) { if (g_rpMarkLo >= 0 || g_rpSelHidden) RpMarkClear(); return; }
    RECT rc; GetClientRect(g_dst, &rc);
    POINTL p0 = {0, 0}, p1 = {rc.right > 1 ? rc.right - 1 : 0, rc.bottom > 1 ? rc.bottom - 1 : 0};
    long first = (long)SendMessageW(g_dst, EM_CHARFROMPOS, 0, (LPARAM)&p0);
    long last = (long)SendMessageW(g_dst, EM_CHARFROMPOS, 0, (LPARAM)&p1);
    if (last < first) std::swap(first, last);
    CHARRANGE cr; SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
    COLORREF other, cur; RpMarkColors(other, cur);
    const auto& hits = g_rpCacheHits;
    // 고른 곳이 찾은 곳인지
    size_t k = RpHitFrom(hits, (size_t)std::max(0L, cr.cpMin));
    bool selIsHit = k < hits.size() && (LONG)hits[k].a == cr.cpMin && (LONG)hits[k].b == cr.cpMax;
    const bool same = g_rpMarkLo >= 0 && first >= g_rpMarkLo && last <= g_rpMarkHi && g_rpMarkSerial == g_rpCacheSerial &&
                      g_rpMarkCount == hits.size() && g_rpMarkSelA == cr.cpMin && g_rpMarkSelB == cr.cpMax &&
                      g_rpMarkCur == cur && g_rpMarkOther == other;
    if (!same) {
        long span = std::max(800L, last - first);
        long lo = std::max(0L, first - span), hi = last + span;
        RpMarkPaint(lo, hi, &hits, cr.cpMin, cr.cpMax, other, cur);
        g_rpMarkSerial = g_rpCacheSerial; g_rpMarkCount = hits.size();
        g_rpMarkSelA = cr.cpMin; g_rpMarkSelB = cr.cpMax; g_rpMarkCur = cur; g_rpMarkOther = other;
    }
    RpShowSel(!selIsHit);
}
// 바꿀 수 있나: 정리 모드는 결과 칸 전체가 보일 때, 읽기 모드는 늘 (글 전체가 보이므로)
static bool RpEditable() { return !g_busy && !g_text.empty() && (g_reading || !g_preview); }
// 바꾼 뒤: 정리 결과(g_out)·위치 표에 옮길 글이 있다고 표시만 함.
// 실제로 옮기는 일은 저장·결과 복사·모드 전환·책갈피·목차 삽입 때 EditCommit이 한 번에 함 (v2.5.7: 큰 글에서 바꿀 때마다 글 전체를 훑지 않게)
static void RpCommit() {
    g_editPending = true;
}
// 찾은 곳이 찾기·바꾸기 창에 가려지면 창을 글 칸의 위·아래 반대쪽으로 옮김
static void RpKeepVisible() {
    if (!g_rpWnd) return;
    CHARRANGE cr; SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
    POINTL pl = {0, 0};
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pl, cr.cpMin);
    POINT pt = {pl.x, pl.y};
    ClientToScreen(g_dst, &pt);
    RECT wr, dr; GetWindowRect(g_rpWnd, &wr); GetWindowRect(g_dst, &dr);
    int lh = S(40);
    if (pt.y + lh < wr.top || pt.y > wr.bottom || pt.x < wr.left - S(20) || pt.x > wr.right) return;
    int h = wr.bottom - wr.top;
    int top = (wr.top - dr.top < (dr.bottom - dr.top) / 3) ? dr.bottom - h - S(8) : dr.top + S(8);
    if (top < dr.top) top = dr.top;
    SetWindowPos(g_rpWnd, nullptr, wr.left, top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
// 찾은 곳(a~b)이 글 칸 화면 안에 다 보이는지
static bool RpOnScreen(long a, long b) {
    RECT fr; SendMessageW(g_dst, EM_GETRECT, 0, (LPARAM)&fr);
    const long e = b > a ? b - 1 : a;
    POINTL pa = {}, pe = {};
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pa, a);
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pe, e);
    int lh = S(20);  // 끝 글자 줄의 높이 (다음 줄 첫 글자와의 거리)
    long line = (long)SendMessageW(g_dst, EM_EXLINEFROMCHAR, 0, e);
    long nx = (long)SendMessageW(g_dst, EM_LINEINDEX, line + 1, 0);
    if (nx > e) {
        POINTL pn = {}; SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pn, nx);
        if (pn.y > pe.y) lh = pn.y - pe.y;
    }
    return pa.y >= fr.top && pe.y + lh <= fr.bottom;
}
// 화면 밖의 찾은 곳으로 화면(쪽)을 옮김: 찾은 줄이 화면 위에서 1/3쯤에 오게 (앞 문맥이 조금 보이도록)
static void RpReveal(long a, long b) {
    if (RpOnScreen(a, b)) return;
    RECT fr; SendMessageW(g_dst, EM_GETRECT, 0, (LPARAM)&fr);
    const int room = (fr.bottom - fr.top) / 3;
    long line = (long)SendMessageW(g_dst, EM_EXLINEFROMCHAR, 0, a);
    POINTL pa = {}; SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pa, (long)SendMessageW(g_dst, EM_LINEINDEX, line, 0));
    long t = line;
    for (long k = line - 1; k >= 0 && line - k < 400; --k) {
        POINTL p = {}; SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&p, (long)SendMessageW(g_dst, EM_LINEINDEX, k, 0));
        if (pa.y - p.y > room) break;
        t = k;
    }
    ScrollToChar(g_dst, (long)SendMessageW(g_dst, EM_LINEINDEX, t, 0));
}
// ---------------------------------------------------------------------------
// 찾은 곳 목록: 찾기 창 아래에 펼침. 찾은 곳마다 번호 · 글에서의 위치(%) · 그곳이 속한 회차 · 앞뒤 글.
// 목록은 필요한 줄만 그때그때 만들어 보여 주므로(가상 목록) 찾은 곳이 수십만 곳이어도 바로 뜸.
static HWND g_rpList = nullptr;
static bool g_rpListOn = false;
static unsigned long long g_rpListGen = ~0ULL;            // 목록이 보여 주는 찾은 결과
static unsigned long long g_rpChapSerial = ~0ULL;         // 회차 표가 만들어진 글
static std::vector<size_t> g_rpChapAt;                    // 회차 제목 줄이 시작하는 곳 (찾을 글 기준)
static std::vector<wstring> g_rpChapName;
static bool g_rpListSyncing = false;                      // 목록 고름을 코드에서 바꾸는 중 (이동 알림 무시)
static void RpChapters() {  // 찾을 글에서 회차 제목 줄 (읽기 모드 목차와 같은 판별)
    if (g_rpChapSerial == g_rpCacheSerial) return;
    g_rpChapSerial = g_rpCacheSerial;
    g_rpChapAt.clear(); g_rpChapName.clear();
    const wstring& hay = g_rpCacheHay;
    // 글 앞 목차 덩어리 (v2.5.6): 그 안의 회차 제목 줄은 회차로 치지 않음 (읽기 모드 목차와 같게)
    size_t skipA = 0, skipB = 0;
    {
        U32 head;
        std::vector<std::pair<size_t, size_t>> at;  // (head 안 위치, hay 안 위치)
        ForEachLine(hay, 0, hay.size(), L'\r', [&](size_t a0, size_t i) {
            at.push_back({head.size(), a0});
            U32 L = WToU32(hay.data() + a0, std::min<size_t>(i - a0, 200));
            head += L; head += '\n';
            return at.size() < 80 && i + 1 < 12000;
        });
        TocBlock blk = FindTocBlock(head);
        if (blk.found)
            for (auto& p : at) {
                if (p.first == blk.a) skipA = p.second;
                if (p.first < blk.b) skipB = p.second + 1;
            }
    }
    ForEachLine(hay, 0, hay.size(), L'\r', [&](size_t a, size_t i) {
        if (a >= skipA && a < skipB) return true;
        if (i > a && i - a <= 120) {
            U32 L = WToU32(hay.data() + a, i - a);
            if (IsChapterLine(L, 0, L.size())) {
                U32 t;
                for (char32_t c : L) if (!IsInvisibleCh(c) && t.size() < 40) t += c;
                size_t s0 = 0; while (s0 < t.size() && (t[s0] == ' ' || t[s0] == 0x3000 || t[s0] == '\t')) ++s0;
                g_rpChapAt.push_back(a);
                g_rpChapName.push_back(U32ToW(t.substr(s0), false));
            }
        }
        return true;
    });
}
static wstring RpListCell(size_t i, int col) {
    const auto& hits = g_rpCacheHits;
    if (i >= hits.size()) return L"";
    const RpHit& h = hits[i];
    const wstring& hay = g_rpCacheHay;
    if (col == 0) return std::to_wstring(i + 1);
    if (col == 1) {
        int pct = hay.empty() ? 0 : (int)((double)h.a * 100.0 / (double)hay.size());
        return std::to_wstring(pct) + L"%";
    }
    if (col == 2) {
        size_t k = (size_t)(std::upper_bound(g_rpChapAt.begin(), g_rpChapAt.end(), h.a) - g_rpChapAt.begin());
        return k ? g_rpChapName[k - 1] : wstring(L"(첫 회차 앞)");
    }
    // 앞뒤 글: 찾은 말을 «»로 감싸 한 줄로 (줄바꿈은 ¶ 대신 띄어쓰기, 보이지 않는 글자는 뺌)
    auto piece = [&](size_t x, size_t y) {
        wstring o;
        for (size_t q = x; q < y && q < hay.size(); ++q) {
            wchar_t c = hay[q];
            if (IsInvisibleCh((char32_t)c)) continue;
            if (c == L'\r' || c == L'\t') c = L' ';
            if (c == L' ' && !o.empty() && o.back() == L' ') continue;
            o += c;
        }
        return o;
    };
    size_t from = h.a > 14 ? h.a - 14 : 0;  // 앞 글은 짧게: 좁은 칸에서도 찾은 말이 보이게
    if (from > 0 && from < hay.size() && hay[from] >= 0xDC00 && hay[from] <= 0xDFFF) ++from;
    size_t to = std::min(hay.size(), h.b + 48);
    if (to < hay.size() && to > 0 && hay[to - 1] >= 0xD800 && hay[to - 1] <= 0xDBFF) ++to;
    wstring pre = piece(from, h.a), mid = piece(h.a, h.b), post = piece(h.b, to);
    size_t lead = pre.find_first_not_of(L' ');
    pre = lead == wstring::npos ? L"" : pre.substr(lead);
    return (from > 0 ? L"…" : L"") + pre + L"«" + mid + L"»" + post + (to < hay.size() ? L"…" : L"");
}
static void RpListSelect(size_t idx) {  // 지금 고른 찾은 곳을 목록에서도 고름
    if (!g_rpList || !g_rpListOn || idx >= g_rpCacheHits.size()) return;
    g_rpListSyncing = true;
    ListView_SetItemState(g_rpList, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_SetItemState(g_rpList, (int)idx, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(g_rpList, (int)idx, FALSE);
    g_rpListSyncing = false;
}
static void RpListRefresh(bool force = false) {
    if (!g_rpList || !g_rpListOn) return;
    const bool fresh = g_rpCacheValid && g_rpCacheOk && g_rpCacheSerial == g_rpTextSerial;
    unsigned long long gen = fresh ? g_rpCacheGen : 0;
    if (!force && gen == g_rpListGen) return;
    g_rpListGen = gen;
    if (fresh) RpChapters();
    g_rpListSyncing = true;
    ListView_SetItemCountEx(g_rpList, fresh ? (int)g_rpCacheHits.size() : 0, LVSICF_NOSCROLL);
    g_rpListSyncing = false;
    InvalidateRect(g_rpList, nullptr, TRUE);
    if (fresh && !g_rpCacheHits.empty()) {
        CHARRANGE cr; SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
        size_t k = RpHitFrom(g_rpCacheHits, (size_t)std::max(0L, cr.cpMin));
        if (k < g_rpCacheHits.size() && (LONG)g_rpCacheHits[k].a == cr.cpMin) RpListSelect(k);
    }
}
// 찾은 곳 하나를 지금 고른 곳으로 만들고 그 자리가 보이게 함.
// 찾은 곳 모두 표시 중에는 선택 표시를 감춰 두는데(EM_HIDESELECTION), 감춘 동안은 RichEdit가 고른 곳으로
// 화면을 옮기지 않아 [찾기]를 눌러도 쪽이 넘어가지 않았음 — 선택 표시를 먼저 되살리고 화면은 직접 옮김
static void RpGoHit(const RpHit& hh) {
    RpShowSel(true);
    RpReveal((long)hh.a, (long)hh.b);
    SendMessageW(g_dst, EM_SETSEL, hh.a, hh.b);
    if (!RpOnScreen((long)hh.a, (long)hh.b)) SendMessageW(g_dst, EM_SCROLLCARET, 0, 0);
    RpKeepVisible();
    RpMarkTick();  // 새로 고른 곳은 파란 바탕, 앞서 고른 곳은 노란 바탕으로 (선택 표시는 다시 감춤)
    if (g_rpListOn && !g_rpListSyncing) RpListSelect(RpHitFrom(g_rpCacheHits, hh.a));
}
static void RpListPick(int i) {  // 목록에서 고른 곳으로 이동
    if (i < 0) return;
    if (!(g_rpCacheValid && g_rpCacheOk && g_rpCacheSerial == g_rpTextSerial)) { RpInfo(L"글이 바뀌어 목록을 새로 만듭니다."); return; }
    if ((size_t)i >= g_rpCacheHits.size()) return;
    RpGoHit(g_rpCacheHits[i]);
    RpInfo(std::to_wstring(i + 1) + L" / " + std::to_wstring(g_rpCacheHits.size()) + L"곳");
}
static void RpRemember(HWND combo) {  // 찾은 말 기록 (이번에 켠 동안)
    wchar_t buf[1024]; GetWindowTextW(combo, buf, 1024);
    if (!buf[0]) return;
    int at = (int)SendMessageW(combo, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)buf);
    if (at == 0) return;
    if (at > 0) SendMessageW(combo, CB_DELETESTRING, at, 0);
    SendMessageW(combo, CB_INSERTSTRING, 0, (LPARAM)buf);
    SetWindowTextW(combo, buf);
    while (SendMessageW(combo, CB_GETCOUNT, 0, 0) > 15) SendMessageW(combo, CB_DELETESTRING, 15, 0);
}
// 찾을 말을 적는 동안 바로 찾아 보여 줌 (지금 고른 곳부터)
static void RpFindIncr() {
    wstring err;
    if (RpGet(g_rpFind, g_rpFindX).empty()) { RpInfo(L""); return; }
    if (!RpSearchCached(err)) { RpInfo(err); return; }
    const auto& hits = g_rpCacheHits;
    if (hits.empty()) { RpInfo(L"찾는 말이 없습니다."); return; }
    CHARRANGE cr; SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
    const size_t idx = RpHitFrom(hits, (size_t)std::max(0L, cr.cpMin));
    int pick = idx == hits.size() ? 0 : (int)idx;
    RpGoHit(hits[pick]);
    RpInfo(std::to_wstring(pick + 1) + L" / " + std::to_wstring(hits.size()) + L"곳");
}
static bool RpFindNext(bool quiet = false) {
    wstring err;
    if (!RpSearchCached(err)) { RpInfo(err); return false; }
    const auto& hits = g_rpCacheHits;
    if (!g_rpExpanded) RpRemember(g_rpFind);
    if (hits.empty()) { RpInfo(L"찾는 말이 없습니다."); return false; }
    CHARRANGE cr; SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
    bool up = Checked(GetDlgItem(g_rpWnd, ID_RP_UP));
    int pick = -1;
    bool wrapped = false;
    if (!up) {
        const size_t idx = RpHitFrom(hits, (size_t)std::max(0L, cr.cpMax));
        if (idx == hits.size()) { pick = 0; wrapped = true; }
        else pick = (int)idx;
    } else {
        const size_t idx = RpHitFrom(hits, (size_t)std::max(0L, cr.cpMin));
        if (idx == 0) { pick = (int)hits.size() - 1; wrapped = true; }
        else pick = (int)idx - 1;
    }
    RpGoHit(hits[pick]);
    if (!quiet || wrapped)
        RpInfo(std::to_wstring(pick + 1) + L" / " + std::to_wstring(hits.size()) + L"곳" +
               (wrapped ? (up ? L"   (처음까지 찾아서 끝에서부터 다시 찾음)" : L"   (끝까지 찾아서 처음부터 다시 찾음)") : L""));
    return true;
}
static void RpReplaceOne() {
    if (!RpEditable()) { RpInfo(L"전체 글을 바꾸려면 읽기 모드에서 실행해야 합니다."); return; }
    wstring err;
    if (!RpSearchCached(err)) { RpInfo(err); return; }
    const auto& hits = g_rpCacheHits;
    CHARRANGE cr; SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
    const size_t idx = RpHitFrom(hits, (size_t)std::max(0L, cr.cpMin));
    if (idx < hits.size()) {
        const RpHit& hh = hits[idx];
        if ((LONG)hh.a == cr.cpMin && (LONG)hh.b == cr.cpMax) {  // 지금 고른 곳이 찾은 말이면 바꿈
            RpMarkClear();  // 바꾼 글이 찾은 곳의 바탕색을 이어받지 않게
            bool ro = (GetWindowLongW(g_dst, GWL_STYLE) & ES_READONLY) != 0;  // 읽기 모드 칸은 잠깐 풀었다가 다시 잠금
            if (ro) SendMessageW(g_dst, EM_SETREADONLY, FALSE, 0);
            const wstring replacement = hh.rep;  // EN_CHANGE 중 검색 캐시가 갱신되어도 유효한 복사본
            if (hh.e > hh.b) { bool os = g_syncing; g_syncing = true; SendMessageW(g_dst, EM_SETSEL, hh.a, hh.e); g_syncing = os; }  // 조사까지
            SendMessageW(g_dst, EM_REPLACESEL, TRUE, (LPARAM)replacement.c_str());
            if (ro) SendMessageW(g_dst, EM_SETREADONLY, TRUE, 0);
            g_dstDirty = true;
            RpCommit();
            RpFindNext(true);
            // 다음 찾기에서 이미 갱신된 검색 결과를 그대로 재사용한다.
            wstring e2;
            if (RpSearchCached(e2))
                RpInfo(L"1곳을 바꿨습니다.  남은 곳: " + std::to_wstring(g_rpCacheHits.size()));
            else RpInfo(e2);
            return;
        }
    }
    RpFindNext();
}
static void RpRememberBoth() { if (!g_rpExpanded) { RpRemember(g_rpFind); RpRemember(g_rpRepl); } }
static void RpReplaceAll() {
    if (!RpEditable()) { RpInfo(L"전체 글을 바꾸려면 읽기 모드에서 실행해야 합니다."); return; }
    wstring err;
    if (!RpSearchCached(err)) { RpInfo(err); return; }
    const auto& hay = g_rpCacheHay;
    const auto& hits = g_rpCacheHits;
    if (hits.empty()) { RpInfo(L"찾는 말이 없습니다."); return; }
    RpMarkClear();
    wstring before = GetRichText(g_dst), out;
    out.reserve(hay.size());
    size_t at = 0;
    for (auto& hh : hits) { if (hh.a < at) continue; out.append(hay, at, hh.a - at); out += hh.rep; at = hh.e; }  // (조사까지 넓힌 범위와 겹치는 곳은 건너뜀)
    out.append(hay, at, wstring::npos);
    wstring crlf;  // 칸에 넣을 글: 줄 끝 \r\n
    crlf.reserve(out.size() + out.size() / 20);
    for (wchar_t c : out) { if (c == L'\r') crlf += L"\r\n"; else crlf += c; }
    long top = TopChar(g_dst);
    SetRichText(g_dst, crlf);
    ScrollToChar(g_dst, top);
    g_dstDirty = true;
    RpCommit();
    g_rpUndoBefore = before;
    g_rpUndoAfter = GetRichText(g_dst);
    RpInfo(std::to_wstring(hits.size()) + L"곳을 바꿨습니다" + (hits.size() >= 200000 ? L" (한 번에 20만 곳까지, 다시 누르면 이어서 바꿈)" : L"") + L".  되돌리려면 결과 칸에서 Ctrl+Z");
    SetStatus(std::to_wstring(hits.size()) + L"곳을 바꿨습니다. 저장해야 파일에 남습니다.");
}
// 결과 칸 Ctrl+Z: 바로 앞에 한 "모두 바꾸기" 되돌리기
static bool RpUndoAll() {
    if (g_rpUndoAfter.empty()) return false;
    if (GetRichText(g_dst) != g_rpUndoAfter) { g_rpUndoAfter.clear(); g_rpUndoBefore.clear(); return false; }
    RpMarkClear();
    long top = TopChar(g_dst);
    wstring b = g_rpUndoBefore;
    g_rpUndoAfter.clear(); g_rpUndoBefore.clear();
    SetRichText(g_dst, b);
    ScrollToChar(g_dst, top);
    g_dstDirty = true;
    RpCommit();
    SetStatus(L"모두 바꾸기를 되돌렸습니다.");
    if (g_rpWnd) RpInfo(L"모두 바꾸기를 되돌렸습니다.");
    return true;
}
static void RpAddRule() {
    wstring f = RpGet(g_rpFind, g_rpFindX), t = RpGet(g_rpRepl, g_rpReplX);
    if (f.empty()) { RpInfo(L"찾을 말을 적어 주세요."); return; }
    if (f.find(L'\r') != wstring::npos || t.find(L'\r') != wstring::npos) { RpInfo(L"여러 줄로 된 말은 규칙으로 저장할 수 없습니다."); return; }
    bool rx = Checked(GetDlgItem(g_rpWnd, ID_RP_REGEX));
    RuleItem r; r.kind = rx ? 2 : 0; r.f = f; r.t = t; r.on = true;
    if (!RuleStorable(r)) { RpInfo(L"이 말은 규칙으로 저장할 수 없습니다. (앞뒤 공백, #로 시작하는 말, => 가 든 말)"); return; }
    if (rx) { try { std::wregex re(f, std::regex::ECMAScript); } catch (...) { RpInfo(L"정규식 문법이 맞지 않습니다."); return; } }
    if (!g_text.empty() && ResultOnlyEdits() &&
        MessageBoxW(g_rpWnd, L"규칙으로 저장하면 글을 다시 정리합니다.\n결과 칸에서 직접 고친 내용은 없어집니다. 계속할까요?", L"규칙으로 저장", MB_ICONQUESTION | MB_OKCANCEL) != IDOK)
        return;
    std::vector<wstring> cm;
    std::vector<RuleItem> v = RulesFromText(LoadRulesText(), &cm);
    for (auto& x : v) if (x.kind == r.kind && x.f == r.f && x.t == r.t) { RpInfo(L"이미 목록에 있는 규칙입니다."); return; }
    v.push_back(r);
    if (!SaveRuleItems(v, cm, g_rpWnd)) return;
    RpInfo(L"규칙으로 저장했습니다. 이 글과 앞으로 정리하는 모든 글에 자동으로 적용됩니다.");
    OptionChanged();
}
// 찾기·바꾸기 창이 놓일 수 있는 화면 영역 (창이 있는 모니터 기준, 전체 화면이면 모니터 전체)
static RECT RpScreenArea() {
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    return g_fullscreen ? mi.rcMonitor : mi.rcWork;
}
// 찾기·바꾸기 창을 프로그램 창(전체 화면이면 화면) 가운데에 놓음
static void RpPlaceCenter(HWND w) {
    if (!w || !g_hwnd) return;
    RECT wr; GetWindowRect(w, &wr);
    RECT mr; GetClientRect(g_hwnd, &mr);
    MapWindowPoints(g_hwnd, nullptr, (POINT*)&mr, 2);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int x = mr.left + (mr.right - mr.left - ww) / 2, y = mr.top + (mr.bottom - mr.top - wh) / 2;
    RECT wa = RpScreenArea();
    if (x + ww > wa.right) x = wa.right - ww;
    if (x < wa.left) x = wa.left;
    if (y + wh > wa.bottom) y = wa.bottom - wh;
    if (y < wa.top) y = wa.top;
    SetWindowPos(w, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static RECT g_rpOptBox;  // 옵션 묶음 테두리
static int RpBaseH();
// 입력 칸(선택목록)을 단추와 같은 높이로 맞추고, 안의 글 칸은 세로 가운데에 둠
static void RpFitCombo(HWND c, int x, int y, int w, int height) {
    MoveWindow(c, x, y, w, S(300), TRUE);
    RECT cr; GetWindowRect(c, &cr);
    int now = cr.bottom - cr.top;
    if (now != height) {
        int item = (int)SendMessageW(c, CB_GETITEMHEIGHT, (WPARAM)-1, 0);
        if (item > 0) SendMessageW(c, CB_SETITEMHEIGHT, (WPARAM)-1, std::max(8, item + height - now));
    }
    COMBOBOXINFO ci = {sizeof(ci)};
    if (!GetComboBoxInfo(c, &ci) || !ci.hwndItem || ci.hwndItem == c) return;
    HDC dc = GetDC(ci.hwndItem);
    HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(ci.hwndItem, WM_GETFONT, 0, 0));
    TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
    SelectObject(dc, old); ReleaseDC(ci.hwndItem, dc);
    RECT er; GetWindowRect(ci.hwndItem, &er);
    MapWindowPoints(nullptr, c, (POINT*)&er, 2);
    int th = tm.tmHeight + 2;
    if (th < height) MoveWindow(ci.hwndItem, er.left, (height - th) / 2, er.right - er.left, th, TRUE);
}
static void RpLayout(HWND h) {
    RECT rc; GetClientRect(h, &rc);
    int W = rc.right, p = S(18), lw = S(58), bw = S(104), bh = S(30), gap = S(8);
    int bx = W - p - bw, fx = p + lw, fw = bx - S(16) - fx;
    RpFitCombo(g_rpFind, fx, S(18), fw, bh);               // [찾기] 단추와 같은 높이
    RpFitCombo(g_rpRepl, fx, S(18) + bh + gap, fw, bh);    // [바꾸기] 단추와 같은 높이
    MoveWindow(GetDlgItem(h, ID_RP_L1), p, S(18) + (bh - S(20)) / 2, lw, S(20), TRUE);
    MoveWindow(GetDlgItem(h, ID_RP_L2), p, S(18) + bh + gap + (bh - S(20)) / 2, lw, S(20), TRUE);
    // 옵션 묶음: 위는 [모두 바꾸기], 아래는 [확장] 단추와 나란히
    int oy = S(18) + 2 * (bh + gap), oh = 3 * bh + 2 * gap, ow = bx - S(16) - p, cw = (ow - S(24)) / 2;
    g_rpOptBox = {p, oy, p + ow, oy + oh};
    int r1 = oy + S(9), r2 = oy + (oh - S(24)) / 2, r3 = oy + oh - S(9) - S(24);
    MoveWindow(GetDlgItem(h, ID_RP_CASE), p + S(12), r1, cw, S(24), TRUE);
    MoveWindow(GetDlgItem(h, ID_RP_UP), p + S(12) + cw, r1, cw, S(24), TRUE);
    MoveWindow(GetDlgItem(h, ID_RP_WORD), p + S(12), r2, cw, S(24), TRUE);
    MoveWindow(GetDlgItem(h, ID_RP_REGEX), p + S(12) + cw, r2, cw, S(24), TRUE);
    MoveWindow(GetDlgItem(h, ID_RP_JOSA), p + S(12), r3, ow - S(24), S(24), TRUE);
    MoveWindow(g_rpInfo, p + S(2), oy + oh + S(5), W - p * 2 - S(2), S(20), TRUE);  // 단추 아래까지 창 폭 전체를 씀 (긴 안내가 잘리지 않게)
    int ids[] = {ID_RP_NEXT, ID_RP_REPLACE, ID_RP_ALL, ID_RP_COUNT, ID_RP_EXPAND};
    for (int i = 0; i < 5; ++i) MoveWindow(GetDlgItem(h, ids[i]), bx, S(18) + i * (bh + gap), bw, bh, TRUE);
    int ey = RpBaseH() - S(4);
    int listH = g_rpListOn ? S(272) : 0;
    if (g_rpList) {
        MoveWindow(g_rpList, p, ey + (g_rpExpanded ? S(300) : 0), W - p * 2, std::max(0, listH - S(14)), TRUE);
        ShowWindow(g_rpList, g_rpListOn ? SW_SHOW : SW_HIDE);
        int cw0 = S(46), cw1 = S(50), cw2 = S(128);
        RECT lr; GetClientRect(g_rpList, &lr);
        ListView_SetColumnWidth(g_rpList, 0, cw0);
        ListView_SetColumnWidth(g_rpList, 1, cw1);
        ListView_SetColumnWidth(g_rpList, 2, cw2);
        // 세로 스크롤 막대 자리를 늘 빼고 잼 (목록이 길어져 막대가 생겨도 가로 막대가 생기지 않게)
        ListView_SetColumnWidth(g_rpList, 3, std::max<int>(S(120), lr.right - cw0 - cw1 - cw2 - GetSystemMetrics(SM_CXVSCROLL) - S(2)));
    }
    if (g_rpExpanded) {
        int eh = (rc.bottom - listH - ey - S(16) - S(48)) / 2;
        MoveWindow(GetDlgItem(h, ID_RP_L3), p, ey, W - p * 2, S(22), TRUE);
        MoveWindow(g_rpFindX, p, ey + S(24), W - p * 2, eh, TRUE);
        MoveWindow(GetDlgItem(h, ID_RP_L4), p, ey + S(24) + eh + S(4), W - p * 2, S(22), TRUE);
        MoveWindow(g_rpReplX, p, ey + S(24) + eh + S(28), W - p * 2, eh, TRUE);
    }
    for (int id : {ID_RP_L3, ID_RP_L4}) ShowWindow(GetDlgItem(h, id), g_rpExpanded ? SW_SHOW : SW_HIDE);
    ShowWindow(g_rpFindX, g_rpExpanded ? SW_SHOW : SW_HIDE);
    ShowWindow(g_rpReplX, g_rpExpanded ? SW_SHOW : SW_HIDE);
    EnableWindow(g_rpFind, !g_rpExpanded);
    EnableWindow(g_rpRepl, !g_rpExpanded);
}
// 찾기 창 기본 높이: 단추 다섯 개 줄 + 알림 줄
static int RpBaseH() {
    int bh = S(30), gap = S(8);
    return S(18) + 5 * (bh + gap) - gap + S(5) + S(20) + S(7);
}
static int RpClientH(bool expanded) { return RpBaseH() + (expanded ? S(300) : 0) + (g_rpListOn ? S(272) : 0); }
static void RpResize(HWND h) {  // 확장·목록을 켜고 끌 때 창 높이를 맞춤 (화면 아래로 넘치지 않게)
    RECT wr; GetWindowRect(h, &wr);
    RECT cr = {0, 0, 10, RpClientH(g_rpExpanded)};
    AdjustWindowRectEx(&cr, (DWORD)GetWindowLongW(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongW(h, GWL_EXSTYLE));
    int nh = cr.bottom - cr.top, ny = wr.top;
    RECT wa = RpScreenArea();
    if (ny + nh > wa.bottom) ny = std::max<int>(wa.top, wa.bottom - nh);
    SetWindowPos(h, nullptr, wr.left, ny, wr.right - wr.left, nh, SWP_NOZORDER);
    RpLayout(h);
}
static void RpSetList(HWND h, bool on) {
    if (on == g_rpListOn) return;
    g_rpListOn = on;
    SetWindowTextW(GetDlgItem(h, ID_RP_COUNT), on ? L"목록 닫기" : L"찾은 곳 목록");
    RpResize(h);
    if (on) { g_rpListGen = ~0ULL; RpListRefresh(true); }
}
static void RpSetExpanded(HWND h, bool on) {
    if (on == g_rpExpanded) return;
    // 한 줄 칸 ↔ 여러 줄 칸 내용 옮기기
    if (on) {
        wchar_t buf[1024];
        GetWindowTextW(g_rpFind, buf, 1024); SetWindowTextW(g_rpFindX, buf);
        GetWindowTextW(g_rpRepl, buf, 1024); SetWindowTextW(g_rpReplX, buf);
    }
    g_rpExpanded = on;
    SetWindowTextW(GetDlgItem(h, ID_RP_EXPAND), on ? L"축소" : L"확장");
    RpResize(h);  // 화면 아래로 넘치지 않게
    SetFocus(on ? g_rpFindX : g_rpFind);
    if (on) {  // 옮겨 온 글은 골라 둠: 바로 Enter를 치면 그 글 대신 줄바꿈이 들어감
        SendMessageW(g_rpFindX, EM_SETSEL, 0, -1);
        SendMessageW(g_rpReplX, EM_SETSEL, 0, -1);
    }
}
static void RpUpdateState() {
    if (!g_rpWnd) return;
    // 정리 미리보기에서도 클릭을 허용하고, 실제 실행 전에 전환 동의를 받는다.
    const bool available = !g_busy && !g_text.empty();
    for (int id : {ID_RP_REPLACE, ID_RP_ALL})
        EnableWindow(GetDlgItem(g_rpWnd, id), available);
    if (available && g_preview && !g_reading && GetWindowTextLengthW(g_rpInfo) == 0)
        RpInfo(L"큰 파일: 바꾸기 시 읽기 모드 전환을 확인합니다.");
}
// 큰 파일 정리 미리보기는 전체 글이 아니므로 확인받은 뒤 전체 글에서 실행한다.
// 찾기 창을 재생성하지 않으므로 찾기/바꾸기 문자열, 옵션, 확장 입력이 유지된다.
static void RpRunReplaceAction(bool all) {
    if (g_preview && !g_reading && !g_busy && !g_text.empty()) {
        if (RpGet(g_rpFind, g_rpFindX).empty()) {
            RpInfo(L"찾을 말을 적어 주세요.");
            return;
        }
        const wstring action = all ? L"모두 바꾸기" : L"바꾸기";
        const wstring prompt =
            L"정리 모드에서는 큰 파일의 앞부분만 화면에 보여 줍니다.\n\n"
            L"현재 찾을 말·바꿀 말·검색 옵션을 그대로 유지한 채 읽기 모드로 전환해\n"
            L"전체 글에서 [" + action + L"] 작업을 실행할까요?\n\n"
            L"[예] 읽기 모드 전환 후 " + action + L" 실행\n"
            L"[아니요] 모드·검색창·본문 유지";
        if (MessageBoxW(g_rpWnd, prompt.c_str(), L"전체 글 바꾸기 · 읽기 모드 전환", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return;
        CHARRANGE oldSel = {};
        SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&oldSel);
        KillTimer(g_rpWnd, 7);
        SetReading(true); // 전체 글 로드 및 검색 캐시 자동 무효화
        if (!g_reading || !RpEditable()) {
            RpInfo(L"읽기 모드에서 전체 글을 준비하지 못했습니다. 다시 시도해 주세요.");
            return;
        }
        RpUpdateState();
        if (all) {
            RpRememberBoth();
            RpReplaceAll();
        } else {
            wstring err;
            if (!RpSearchCached(err)) { RpInfo(err); return; }
            const auto& hits = g_rpCacheHits;
            if (hits.empty()) { RpInfo(L"찾는 말이 없습니다."); return; }
            const size_t idx = RpHitFrom(hits, (size_t)std::max(0L, oldSel.cpMin));
            const size_t pick = idx == hits.size() ? 0 : idx;
            RpGoHit(hits[pick]);
            RpRememberBoth();
            RpReplaceOne();
        }
        if (IsWindow(g_rpWnd)) SetFocus(g_rpExpanded ? g_rpFindX : g_rpFind);
        return;
    }
    if (!RpEditable()) {
        RpInfo(g_busy ? L"글을 정리하는 중입니다. 완료 후 다시 시도하세요." : L"먼저 파일을 열거나 글을 붙여넣으세요.");
        return;
    }
    RpRememberBoth();
    if (all) RpReplaceAll();
    else RpReplaceOne();
}
static void RpListTheme() {
    if (!g_rpList) return;
    ListView_SetBkColor(g_rpList, col::field); ListView_SetTextBkColor(g_rpList, col::field); ListView_SetTextColor(g_rpList, col::text);
    ApplyScrollTheme(g_rpList);
    ApplyCtlTheme((HWND)SendMessageW(g_rpList, LVM_GETHEADER, 0, 0), L"DarkMode_ItemsView");
}
static LRESULT CALLBACK RpProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_rpWnd = h;
        auto btn = [&](int id, const wchar_t* t) {
            HWND b = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)(INT_PTR)id, g_hInst, nullptr);
            SetWindowSubclass(b, BtnProc, 0, 0);
            return b;
        };
        auto lab = [&](int id, const wchar_t* t, HFONT f) {
            HWND s = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, 0, 0, 10, 10, h, (HMENU)(INT_PTR)id, g_hInst, nullptr);
            SendMessageW(s, WM_SETFONT, (WPARAM)f, TRUE);
            return s;
        };
        auto combo = [&](int id) {
            HWND c = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL,
                                     0, 0, 10, 10, h, (HMENU)(INT_PTR)id, g_hInst, nullptr);
            SendMessageW(c, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
            return c;
        };
        auto multi = [&](int id) {
            HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                                     0, 0, 10, 10, h, (HMENU)(INT_PTR)id, g_hInst, nullptr);
            SendMessageW(e, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
            return e;
        };
        lab(ID_RP_L1, L"찾을 말", g_uiFont);
        lab(ID_RP_L2, L"바꿀 말", g_uiFont);
        g_rpFind = combo(ID_RP_FIND);
        g_rpRepl = combo(ID_RP_REPL);
        btn(ID_RP_CASE, L"대소문자 구분");
        btn(ID_RP_WORD, L"온전한 단어만");
        btn(ID_RP_UP, L"위쪽으로 찾기");
        btn(ID_RP_REGEX, L"정규식");
        btn(ID_RP_JOSA, L"조사 맞춤  (서윤은 → 유나는, 서윤이 → 유나가)");
        g_rpInfo = lab(ID_RP_INFO, L"", g_smallFont);
        btn(ID_RP_NEXT, L"찾기");
        btn(ID_RP_REPLACE, L"바꾸기");
        btn(ID_RP_ALL, L"모두 바꾸기");
        btn(ID_RP_COUNT, g_rpListOn ? L"목록 닫기" : L"찾은 곳 목록");
        btn(ID_RP_EXPAND, L"확장");
        lab(ID_RP_L3, L"찾을 말 (여러 줄)", g_uiFont);
        g_rpFindX = multi(ID_RP_FINDX);
        lab(ID_RP_L4, L"바꿀 말 (여러 줄)", g_uiFont);
        g_rpReplX = multi(ID_RP_REPLX);
        g_rpList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                                   WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                                   0, 0, 10, 10, h, (HMENU)(INT_PTR)ID_RP_HITS, g_hInst, nullptr);
        SendMessageW(g_rpList, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
        ListView_SetExtendedListViewStyle(g_rpList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        {
            const wchar_t* heads[] = {L"번호", L"위치", L"회차", L"앞뒤 글"};
            for (int c = 0; c < 4; ++c) {
                LVCOLUMNW lc = {}; lc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT; lc.fmt = c < 2 ? LVCFMT_RIGHT : LVCFMT_LEFT;
                lc.pszText = (LPWSTR)heads[c]; lc.cx = S(60);
                ListView_InsertColumn(g_rpList, c, &lc);
            }
        }
        RpListTheme();
        RpLoadState(h);
        for (HWND c : {g_rpFind, g_rpRepl}) ApplyCtlTheme(c, L"DarkMode_CFD");
        for (HWND c : {g_rpFindX, g_rpReplX}) ApplyScrollTheme(c);
        RpLayout(h);
        SetTimer(h, 8, 60, nullptr);  // 찾은 곳 표시: 보이는 범위·글·고른 곳이 바뀌었는지 확인
        if (g_rpListOn) { RpResize(h); RpListRefresh(true); }
        return 0;
    }
    case WM_SIZE: RpLayout(h); InvalidateRect(h, nullptr, TRUE); return 0;
    case WM_ERASEBKGND: {  // 바탕 + 창 테두리 + 옵션 묶음 테두리
        HDC dc = (HDC)wp;
        RECT rc; GetClientRect(h, &rc);
        FillRect2(dc, rc, col::panel);
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        FillRound(g, g_rpOptBox, S(6), col::panel, col::border);
        g.SetSmoothingMode(SmoothingModeNone);
        Pen edge(GC(col::boxBorder), 1.0f);
        g.DrawRectangle(&edge, 0, 0, rc.right - 1, rc.bottom - 1);
        return 1;
    }
    case WM_DRAWITEM: DrawButton((const DRAWITEMSTRUCT*)lp); return TRUE;
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lp;
        if (nh->hwndFrom != g_rpList) break;
        if (nh->code == LVN_GETDISPINFOW) {
            NMLVDISPINFOW* di = (NMLVDISPINFOW*)lp;
            if (di->item.mask & LVIF_TEXT) {
                static wstring cell;
                cell = RpListCell((size_t)di->item.iItem, di->item.iSubItem);
                lstrcpynW(di->item.pszText, cell.c_str(), di->item.cchTextMax);
            }
            return 0;
        }
        if (nh->code == LVN_ITEMCHANGED && !g_rpListSyncing) {
            NMLISTVIEW* lv = (NMLISTVIEW*)lp;
            if ((lv->uNewState & LVIS_SELECTED) && !(lv->uOldState & LVIS_SELECTED)) RpListPick(lv->iItem);
            return 0;
        }
        if (nh->code == NM_DBLCLK || nh->code == NM_RETURN) {  // 두 번 누르면 글 칸으로 (바로 읽거나 고칠 수 있게)
            int i = ListView_GetNextItem(g_rpList, -1, LVNI_SELECTED);
            if (i >= 0) { RpListPick(i); SetFocus(g_dst); }
            return 0;
        }
        break;
    }
    case WM_CTLCOLORSTATIC: {
        SetBkColor((HDC)wp, col::panel);
        SetTextColor((HDC)wp, GetDlgCtrlID((HWND)lp) == ID_RP_INFO ? col::okText : col::text);
        return (LRESULT)g_brPanel;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        SetBkColor((HDC)wp, col::field);
        SetTextColor((HDC)wp, col::text);
        return (LRESULT)g_brField;
    }
    case WM_ACTIVATE:
        ApplyDialogTitle(wp, lp);
        if (LOWORD(wp) != WA_INACTIVE) RpUpdateState();
        break;
    case WM_TIMER:
        if (wp == 7) { KillTimer(h, 7); if (!g_text.empty()) RpFindIncr(); return 0; }
        if (wp == 8) { RpMarkTick(); RpListRefresh(); return 0; }
        break;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDCANCEL) { DestroyWindow(h); return 0; }
        if ((id == ID_RP_FIND && (HIWORD(wp) == CBN_EDITCHANGE || HIWORD(wp) == CBN_SELCHANGE)) || (id == ID_RP_FINDX && HIWORD(wp) == EN_CHANGE)) {
            SetTimer(h, 7, 300, nullptr);  // 적는 동안 바로 찾기 (잠깐 멈추면)
            return 0;
        }
        if (id == IDOK) id = ID_RP_NEXT;  // Enter: 찾기
        else if (HIWORD(wp) != BN_CLICKED) break;
        if (g_text.empty() && id != ID_RP_LIST && id != ID_RP_EXPAND && id != ID_RP_CASE && id != ID_RP_WORD && id != ID_RP_UP && id != ID_RP_REGEX && id != ID_RP_JOSA && id != ID_RP_RULE &&
            !(id == ID_RP_COUNT && g_rpListOn)) {
            RpInfo(L"먼저 파일을 열거나 글을 붙여넣으세요.");
            return 0;
        }
        switch (id) {
        case ID_RP_CASE: case ID_RP_WORD: case ID_RP_UP: case ID_RP_REGEX: case ID_RP_JOSA: {
            HWND b = GetDlgItem(h, id); SetToggle(b, !Checked(b));
            if (id == ID_RP_JOSA && Checked(b))
                RpInfo(Checked(GetDlgItem(h, ID_RP_REGEX)) ? L"조사 맞춤은 정규식이 아닐 때 쓰입니다."
                                                            : L"바꿀 때 뒤에 붙은 조사를 바꿀 말의 받침에 맞춥니다. (서윤은 → 유나는)");
            return 0;
        }
        case ID_RP_NEXT: RpFindNext(); return 0;
        case ID_RP_REPLACE: RpRunReplaceAction(false); return 0;
        case ID_RP_ALL: RpRunReplaceAction(true); return 0;
        case ID_RP_COUNT: {  // 찾은 곳 목록 열기·닫기 (열 때 몇 곳인지도 알림)
            if (g_rpListOn) { RpSetList(h, false); return 0; }
            wstring err;
            if (!RpSearchCached(err)) { RpInfo(err); return 0; }
            if (!g_rpExpanded) RpRemember(g_rpFind);
            RpInfo(g_rpCacheHits.empty() ? L"찾는 말이 없습니다." : std::to_wstring(g_rpCacheHits.size()) + L"곳 있습니다. 목록에서 고르면 그곳으로 갑니다." + (g_preview && !g_reading ? L"  (화면에 보이는 앞부분 기준)" : L""));
            RpSetList(h, true);
            return 0;
        }
        case ID_RP_RULE: RpAddRule(); return 0;
        case ID_RP_LIST: {
            wstring pre = g_rpExpanded ? L"" : RpGet(g_rpFind, g_rpFindX);
            OpenRules(pre);
            return 0;
        }
        case ID_RP_EXPAND: RpSetExpanded(h, !g_rpExpanded); return 0;
        }
        break;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY:
        KillTimer(h, 8);
        RpMarkClear();  // 찾은 곳 표시를 모두 지움
        RpSaveState();
        g_rpCacheValid = false;
        wstring().swap(g_rpCacheHay);
        std::vector<RpHit>().swap(g_rpCacheHits);  // 큰 파일 검색 메모리는 창을 닫으면 반환
        g_rpList = nullptr; g_rpListGen = ~0ULL; g_rpChapSerial = ~0ULL;
        std::vector<size_t>().swap(g_rpChapAt); std::vector<wstring>().swap(g_rpChapName);
        g_rpWnd = nullptr; g_rpExpanded = false; SetFocus(g_dst); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void OpenReplace() {
    if (g_rpWnd) {
        ShowWindow(g_rpWnd, SW_SHOW);
        SetForegroundWindow(g_rpWnd);
    } else {
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {sizeof(wc)};
            wc.lpfnWndProc = RpProc;
            wc.hInstance = g_hInst;
            wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
            wc.lpszClassName = L"YamoonReplace";
            wc.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(1));
            RegisterClassExW(&wc);
            reg = true;
        }
        DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
        RECT cr = {0, 0, S(496), RpClientH(false)};
        AdjustWindowRectEx(&cr, style, FALSE, WS_EX_DLGMODALFRAME | WS_EX_TOOLWINDOW);
        int w = cr.right - cr.left, hh = cr.bottom - cr.top;
        HWND rw = CreateWindowExW(WS_EX_DLGMODALFRAME, L"YamoonReplace", L"찾기·바꾸기", style, 0, 0, w, hh, g_hwnd, nullptr, g_hInst, nullptr);
        if (!rw) return;
        RpPlaceCenter(rw);  // 프로그램 창(전체 화면이면 화면) 가운데
        SetClassLongPtrW(rw, GCLP_HBRBACKGROUND, (LONG_PTR)g_brPanel);
        ApplyTitleBar(rw, true);  // 글 칸과 구분되게 테두리를 강조색으로
        ShowWindow(rw, SW_SHOW);
    }
    // 결과 칸에서 고른 말이 있으면 찾을 말로
    CHARRANGE cr; SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMax > cr.cpMin && cr.cpMax - cr.cpMin < 200) {
        wstring hay = RpHay();
        if ((size_t)cr.cpMax <= hay.size()) {
            wstring s = hay.substr(cr.cpMin, cr.cpMax - cr.cpMin);
            if (s.find(L'\r') == wstring::npos) SetWindowTextW(g_rpFind, s.c_str());
        }
    }
    RpUpdateState();
    SetFocus(g_rpExpanded ? g_rpFindX : g_rpFind);
    SendMessageW(g_rpFind, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
}


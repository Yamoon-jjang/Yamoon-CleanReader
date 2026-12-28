#!/usr/bin/env python3
"""Build-time checks for the current release (v2.12.3).

Deliberately do not reimplement the document-cleanup logic here. We enforce
source-module and version contracts, and compile/run the actual hit-index
helper extracted from the Win32 search module on the host toolchain.
"""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
main = (root / "src/main.cpp").read_text(encoding="utf-8")
search = (root / "src/search_replace.inc").read_text(encoding="utf-8")
engine = (root / "src/engine.cpp").read_text(encoding="utf-8")
head = (root / "src/engine.h").read_text(encoding="utf-8")
rc = (root / "src/app.rc").read_text(encoding="utf-8")
manual = (root / "dist/README.txt").read_text(encoding="utf-8-sig")
assert '#include "search_replace.inc"' in main
assert "static size_t RpHitFrom(" in search
assert search.count("RpHitFrom(") >= 5  # helper + consumers
assert "static bool RpSearch(" not in main  # only one implementation
assert "static bool RpSearch(" in search
assert "void dialogueSep" not in head and "dialogueSep" not in head + main + search + engine
assert 'kVersion = L"2.12.3"' in main
assert "FILEVERSION 2,12,3,0" in rc and "PRODUCTVERSION 2,12,3,0" in rc and 'VALUE "ProductVersion", "2.12.3"' in rc
assert "야문 클린리더 v2.12.3" in manual
assert "33. v2.6.3" in manual and manual.index("32. v2.6.2") < manual.index("33. v2.6.3")
assert "32. v2.6.2" in manual and manual.index("31. v2.6.1") < manual.index("32. v2.6.2")
assert "31. v2.6.1" in manual and manual.index("30. v2.6.0") < manual.index("31. v2.6.1")
assert "30. v2.6.0" in manual and manual.index("29. v2.5.9") < manual.index("30. v2.6.0")
assert "29. v2.5.9" in manual and manual.index("28. v2.5.8") < manual.index("29. v2.5.9")
assert "28. v2.5.8" in manual and manual.index("27. v2.5.7") < manual.index("28. v2.5.8")
assert "27. v2.5.7" in manual and manual.index("26. v2.5.6") < manual.index("27. v2.5.7")
assert "26. v2.5.6" in manual and manual.index("25. v2.5.5") < manual.index("26. v2.5.6")
assert "25. v2.5.5" in manual and manual.index("24. v2.5.4") < manual.index("25. v2.5.5")
assert "24. v2.5.4" in manual and manual.index("23. v2.5.3") < manual.index("24. v2.5.4")
assert "22. v2.5.2" in manual and manual.index("21. v2.5.1") < manual.index("22. v2.5.2")
assert "20. v2.5.0" in manual and manual.index("19. v2.4.8") < manual.index("20. v2.5.0")
assert "21. v2.5.1" in manual and manual.index("20. v2.5.0") < manual.index("21. v2.5.1")
assert "17. v2.4.6" in manual and "18. v2.4.7" in manual and manual.index("17. v2.4.6") < manual.index("18. v2.4.7")
assert "19. v2.4.8" in manual and manual.index("18. v2.4.7") < manual.index("19. v2.4.8")
# v2.4.8: 본문 사이 목록·표 줄은 잇지 않고, 문장 끝 이모지는 앞 문장에 붙임 (정리 결과는 tests/run_cases.py가 확인)
assert "bool isListItemStart(const S& t)" in engine and "bool isTableRow(const S& t)" in engine and "bool isEmojiC(C c)" in engine
assert "if (isTableRow(a.t) || isTableRow(b.t)) return false;" in engine
assert "|| listLike || isTableRow(p.x.t)) { outP.push_back" in engine
assert (root / "tests/run_cases.py").exists() and (root / "tests/tidy_cli.cpp").exists()
# v2.4.7: 한국어 긴 대사 기준 120자 + 짧은 문장 묶기 (다른 언어는 200자 그대로)
assert "kLongSpeech = 200;" in engine and "kLongSpeechKo = 120;" in engine
assert "kShortPiece = 10;" in engine and "kPackMax = 30;" in engine and "kTinyPiece = 4;" in engine
assert "if (!ko) return merged;" in engine
assert "120자 이상이면서 3문장 이상" in manual
assert "v2.4.4" in manual and "16. v2.4.5" in manual and "17. v2.4.6" in manual
assert manual.index("16. v2.4.5") < manual.index("17. v2.4.6")

# v2.4.6 flow fixes
def body(name, src=main):
    start = src.index(name)
    brace = src.index("{", start)
    depth, end = 1, brace + 1
    while depth:
        depth += (src[end] == "{") - (src[end] == "}")
        end += 1
    return src[start:end]
# unsaved result edits: asked before every way of replacing or closing the text
leave = body("static bool ConfirmLeave(")
ask = body("static bool AskSaveFirst(")                          # 예(저장 후)/아니요/취소 — ConfirmLeave·ConfirmDiscardEdits가 같이 씀
assert "MB_YESNOCANCEL" in ask and "return DoSave();" in ask and "if (r == IDCANCEL) return false;" in ask
assert "HasUnsavedEdits()" in leave and "return AskSaveFirst(owner," in leave
assert "return AskSaveFirst(g_hwnd," in body("static bool ConfirmDiscardEdits()")
assert main.count("ConfirmLeave(L\"다른 파일을 엶\")") == 4      # 열기 · 최근 파일 · 끌어다 놓기 · 넘겨받기
for action in ("닫음", "비움", "붙여넣은 글로 바꿈", "합친 글을 엶"):
    assert f'ConfirmLeave(L"{action}")' in main, action
close = main[main.index("    case WM_CLOSE:\n        if (g_bwWnd"):]
close = close[:close.index("return 0;\n    case WM_QUERYENDSESSION")]
assert close.index('ConfirmLeave(L"닫음")') < close.index("SaveReadPos();")
unsaved = body("static bool HasUnsavedEdits() {")
assert "g_dstDirty" in unsaved and "g_savedHash" in unsaved and "g_busy" in unsaved
assert "g_savedHash = TextHash(w); g_savedValid = true;" in body("static int SaveTo(")
assert main.count("ForgetSaved();") >= 4                          # 새 글을 열 때마다 저장 기록을 잊음
assert "if (!HasUnsavedEdits()) return true;" in body("static bool ConfirmDiscardEdits()")
src_timer = main[main.index("if (wp == TIMER_SRC) {"):]
src_timer = src_timer[:src_timer.index("Reprocess();")]
assert "HasUnsavedEdits()" in src_timer and "g_srcHoldHash" in src_timer
# Windows shutdown: position and settings saved, unsaved edits block with a reason
q = main[main.index("    case WM_QUERYENDSESSION:"):main.index("    case WM_APP_ENDSAVE:")]
assert "SaveReadPos();" in q and "SaveSettings();" in q and "ShutdownBlockReasonCreate" in q and "return FALSE;" in q
assert "ShutdownBlockReasonDestroy(h);" in main
assert "if (g_fullscreen) wp = g_wpBeforeFull;" in body("static void SaveSettings()")
# safe writes and complete reads
wa = body("static bool WriteAll(")
assert "MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)" in wa
assert wa.index("FlushFileBuffers") < wa.index("MoveFileExW") and "DeleteFileW(tmp.c_str());" in wa
assert "if (got != out.size()) { out.clear(); return false; }" in body("static bool ReadAll(")
# save safeguards
sa = body("static bool DoSaveAs()")
assert "IsEpubPath(target)" in sa and "SamePath(target, g_path)" in sa and "MB_DEFBUTTON2" in sa
assert "BusySaveNote()" in body("static bool DoSave()") and "return DoSaveAs();" in body("static bool DoSave()")
# batch: distinct names inside one run, no '?' in results
assert "BwUniqueOuts(j);" in main and main.index("BwUniqueOuts(j);") < main.index("for (auto& o : j->outs) if (FileExists(o)) exist++;")
bt = body("static DWORD WINAPI BwThread(")
assert "if (lossy) ob = Encode(rw, E_UTF8BOM, nullptr);" in bt
# one window
ho = body("static bool HandOffToRunning()")
assert "CreateMutexW" in ho and "ERROR_ALREADY_EXISTS" in ho and "WM_COPYDATA" in ho and "GetFullPathNameW" in ho
assert body("int WINAPI wWinMain(").index("if (HandOffToRunning()) return 0;") < body("int WINAPI wWinMain(").index("RegisterClassExW")
op = main[main.index("    case WM_APP_OPENFILES: {"):main.index("    case WM_DESTROY:\n        TtsShutdown();\n        PostQuitMessage(0);")]
assert "g_bwWnd || g_rulesWnd || g_aboutWnd || g_busy" in op and 'ConfirmLeave(L"다른 파일을 엶")' in op
# records
assert "PruneMarks();" in body("static void SaveMarks(")
assert "MB_DEFBUTTON2" in main[main.index("if (cmd == ID_RECENT_CLEAR)"):main.index("if (cmd == ID_RECENT_CLEAR)") + 400]
# v2.4.5 reading-mode TOC: old rule kept as-is, new rule only adds headings
assert "static bool IsChapterLineBase(" in main and "static bool IsChapterLineMore(" in main
assert "    if (IsChapterLineBase(t, a, b)) return true;\n" in main and "return IsChapterLineMore(t, a, b) || g_series.match(L);" in main  # 예전 판별에 잡히던 줄은 그대로 (v2.6.1: 반복 회차 더함)
assert "TocHanNum(" in main
# v2.4.4 usability contracts
assert "[위치 확인]" not in main and "위치 확인]" not in manual.split(" 13. v2.4.3")[0]
assert "missing[k] ? MF_GRAYED" in main                      # 옮겨지거나 지워진 최근 파일은 회색
assert "if (c == L'&') o += L\"&&\";" in main               # 메뉴 제목의 & 를 그대로 표시
assert "ch = L'+'" not in main
assert main.count("SwallowMenuReclick((HWND)lp)") == 7       # 목차·책갈피·자동 넘김·스크롤 빠르기·읽는 빠르기·최근·테마 단추 다시 누르면 닫힘
assert "TrackPopupMenu(m, flags | TPM_RETURNCMD" in main
assert "RpPlaceCenter(rw)" in search and "if (g_rpWnd) RpPlaceCenter(g_rpWnd)" in main
assert "id == ID_RP_NEXT || id == ID_RL_OK" not in main      # [찾기] 단추는 색 채움 없음
assert "u16:" in main and "RecoverDamagedRecentPath" in main
assert "kMixQuoteSpan" in engine  # do not alter long-standing text rules
# v2.4.4 same-version redeploy: every match highlighted (visible range only), encodings
assert "static void RpMarkTick()" in search and "SetTimer(h, 8, 60, nullptr)" in search and "KillTimer(h, 8)" in search
assert "doc->Undo(tomSuspend, nullptr)" in search and "tomAutoColor" in search   # not in undo, back to automatic
assert search.count("RpMarkClear();") >= 4                                      # before every text change + on close
# [찾기]로 다음 찾은 곳: 선택 표시를 감춘 채로는 RichEdit가 화면을 옮기지 않으므로 되살리고 직접 옮김
assert "static void RpGoHit(const RpHit& hh)" in search and search.count("RpGoHit(hits[pick])") == 3
go = search[search.index("static void RpGoHit("):]
go = go[:go.index("\n}\n")]
assert go.index("RpShowSel(true)") < go.index("EM_SETSEL") and "RpReveal(" in go and "RpMarkTick()" in go
assert "SendMessageW(g_dst, EM_SETSEL, hh.a, hh.b);\n    SendMessageW(g_dst, EM_SCROLLCARET" not in search
assert "E_EUCJP" in main and "case E_GBK: return 54936;" in main and "readenc2" in main
assert "일본어 (EUC-JP)" in main and "EUC-JP" in manual and "GB18030" in manual and "모두 바탕색으로" in manual

# v2.5.0: 엔진은 홍보·광고 줄 판정(isPromoLine, "쪽 번호·광고·HTML 제거"를 켰을 때만)만 더함
assert "bool isPromoLine(const S& t, int sameLines)" in engine and "if (isUrlLine(vt) || isPromoLine(vt, (vt.size() >= 6 && vt.size() <= 60) ? freq[vt] : 0)) kill = true;" in engine
assert "if (endsLikeProse(t)) return false;" in engine and "t.size() <= 40 && sameLines >= 2" in engine   # 본문 문장·한 번만 나오는 부탁 줄은 남김
assert engine.count("isPromoLine(") == 2                     # 정의 + 광고 옵션 안에서만 쓰임
assert (root / "tests/cases/promo_lines_junk/options.txt").read_text().split() == ["--junk"]
# v2.5.1: 줄표·가운뎃점 말줄임으로 끝난 대사는 닫는 따옴표에서만 끝난 것으로 봄 (문장 중간 줄표는 그대로)
assert "if (!ended && encQuote && (last == 0x2015 || last == 0x2014 || last == 0x2013 || last == 0x2500 ||" in engine
assert "bool isWeakTerm(C c) {\n    return c == 0x2026 || c == 0x2025 || c == '~'" in engine   # 줄표는 문장 끝 글자가 아님
assert (root / "tests/cases/dash_end_dialogue/expected.txt").exists()
# v2.5.2: 닫는 따옴표가 다음 줄 첫머리로 밀린 글은 따옴표를 대사 끝으로 옮김 (줄바꿈 자리만 바뀜)
assert "static std::u32string fixShiftedQuotes(" in engine and "std::u32string w1 = fixShiftedQuotes(in, perm);" in engine
assert "if (open && hg && narrEnd(openAt, i) && !afterNarr) { openAt = i + 1; }" in engine   # 서술로 끝나는 대사 = 짝 어긋남 (뒤쪽이 더 서술다우면 밀린 것)
assert "strong >= 2 && strong >= badc * 3 && narr * 6 <= sp" in engine                 # 근처 증거가 있을 때만
assert (root / "tests/cases/shifted_close_quote/expected.txt").exists()
assert (root / "tests/cases/stray_quote_glued_dialogue/expected.txt").exists()        # 짝 없는 따옴표가 섞인 보통 글은 그대로
# v2.5.3: 한 파일 안에서 빈 줄 형식이 크게 바뀌면 그곳에서 나눠 따로 판단 (설정은 전체에 똑같이)
assert "static std::vector<size_t> styleCuts(" in engine and "if (opt.blankMode == 0 && !(context&&context->established())) cuts = styleCuts(in);" in engine
assert "static const int kStyleRun = 200;" in engine and "if (!ended(big[k - 1]) || !ended(big[k]) || !plain(big[k - 1]) || !plain(big[k])) continue;" in engine
assert "opt.paraSep == 1 ? 1 : 2" in engine                                            # 이음매도 [문단 사이] 설정대로
assert (root / "tests/cases/mixed_blank_styles/expected.txt").exists()
# v2.5.3: 줄 가운데 붙은 전각 두 칸 들여쓰기·대사 사이 넓은 공백은 먼저 문단 줄바꿈으로 (따옴표 짝을 원문대로)
assert "static std::u32string splitWideGapLines(" in engine and "std::u32string w = preserve ? S() : splitWideGapLines(in, perm);" in engine
assert "if ((j0 || j1 || j2) && cjkLine() && !fixedLine(lno)) { indent++; runs.push_back({i + 1, j}); continue; }" in engine
assert (root / "tests/cases/indent_joined_dialogue/expected.txt").exists()
assert "bool j0 = full >= 1 && j - (i + 1) >= 2;" in engine and "if (indent < 1) return in;" in engine           # 반각 두 칸·영문은 나누지 않음
assert "if (bl * 100 >= cnt * 15) st[i] = 1;" in engine                                                # 빈 줄로 문단을 나눈 글과 섞여도 나눔
assert (root / "tests/cases/plain_then_block_paragraphs/expected.txt").exists()
assert "bool j1 = content && firstQ && i > ls && !sp(in[i - 1]) && !isInvisible(in[i - 1]);" in engine    # …것이다!" "너는… / …주마!""…
assert "moves.push_back({pe - 1, f});" in engine                                                        # 줄 첫머리 " 그는… → 앞 줄 끝으로
assert "if (blockStyle && opt.blankMode == 0 && !establishedLayout) {" in engine and "longBlock[k] = 1;" in engine            # 8줄 넘는 문장 줄 덩어리 = 줄마다 문단
assert "static void glueLoneQuotes(" in engine
assert (root / "tests/cases/half_space_dialogue_junction/expected.txt").exists()
assert (root / "tests/cases/long_block_sentence_lines/expected.txt").exists()
# v2.5.3: 합치기 목록에서 앞서 만든 결과 파일 빼기 · 큰 글 정리 중 결과 칸 안내
assert "static bool IsOwnOutput(const wstring& f, const std::vector<wstring>& all)" in main
assert "(IsOwnOutput(f, all) ? own : files).push_back(f);" in main
assert "int sceneMin = base == 0 ? 2 : base + 1;" in engine and "q.noScene || q.soft || q.fromBlock" in engine   # 빈 줄 하나는 장면 전환 아님(빈 줄 없는 글)
assert (root / "tests/cases/single_blank_not_scene/expected.txt").exists()
assert "static std::u32string normalizeQuotes(" in engine and "std::u32string inq = normalizeQuotes(in0, conv);" in engine  # 작은따옴표·전각·기호 따옴표
assert "{0x250C, 0x2514, 0x2510, 0x2518, 0, 0x300C, 0x300D}" in engine and "case 0x27E6: return 0x27E7;" in engine
assert "if (!st.empty() && st.back() == c) st.pop_back(); else qc++;" in engine                       # 대사 속 짝 맞는 인용은 셈하지 않음
assert (root / "tests/cases/quote_variants/expected.txt").exists()
assert "case 0x27EA: return 0x27EB; case 0x3018: return 0x3019;" in engine and (root / "tests/cases/cn_system_brackets/expected.txt").exists()
assert "if (j == i + 1 && j < n && isHangulSyl(in[j]) && c != '\\'' && isCloseQuote(c) && content) {" in engine  # 따옴표 바로 뒤 서술
assert "bool mdHead = " in engine and "w <= 240) return true;" in engine                                     # 붙은 회차 머리말
assert (root / "tests/cases/glued_header_and_quote/expected.txt").exists()
assert "static void BusyShow(bool on)" in main and "BusyShow(true);" in body("static void StartJob()")
assert "BusyShow(false);" in body("static void OnProcDone(ProcJob* j)") and "g_progDone.fetch_add(1);" in main
# v2.5.0 화면 기능: 계산은 reader_tools.h (tests/check_reader_tools.py가 실제로 컴파일해 시험)
tools = (root / "src/reader_tools.h").read_text(encoding="utf-8")
assert '#include "reader_tools.h"' in main and "inline size_t FixJosa(" in tools and "inline TocCheck CheckTocNumbers(" in tools
assert "rt::FixJosa(vis, e, q.back(), rep.back(), part)" in search and "at = hh.e; }" in search          # 조사까지 바꿈
assert "!(josa && rt::ParticleAt(vis, e, q.back()))" in search                                           # 온전한 단어만 + 조사
assert "LVS_OWNERDATA" in search and "RpListRefresh();" in search                              # 찾은 곳 목록 (가상 목록)
assert "rt::CheckTocNumbers(nums, units)" in main                                              # 목차 번호 확인
cp = body("static void ChgPaintPane(")
assert "doc->Undo(tomSuspend, nullptr)" in cp and "tomAutoColor" in cp and "RoUnlock" in cp    # 바뀐 곳 표시: 되돌리기 기록에 남기지 않음
assert "if (k == 1 && (g_dstDirty || g_rpWnd)) return false;" in body("static bool ChgReady(")  # 찾기 창이 열리면 결과 칸은 양보
assert "ChgModeSwitch(on);" in body("static void SetReading(bool on) {") and "if (!on) AutoStop(nullptr);" in body("static void SetReading(bool on) {")
assert "AutoStop(nullptr);" in body("static void ShowSource() {")                                # 새 글을 열면 자동 넘김 멈춤
assert "if (g_scrMs > 0) { ScrTick(); return; }" in body("static void AutoTick() {")               # 자동 스크롤: 켜졌을 때만
assert "ScrEnd(why != nullptr);" in body("static void AutoStop(const wchar_t* why) {")           # 멈추는 길은 자동 넘김과 하나
assert "if (g_scrMs > 0) ScrPlace();" in main and "ScrFree();" in body("static void ScrGiveUp(")  # 창을 옮기면 따라감 · 안 되면 한 줄씩
assert "kColorCustom = 9;" in main and "vcolor3" in main and "v3 = v2 == 8 ? kColorCustom : v2;" in main  # 예전 사용자 지정 배색 이어 쓰기
assert "case WM_XBUTTONUP:\n            return TRUE;" in main
assert "ShellExecuteW(h, L\"open\", kReleasesUrl" in main                                      # 새 버전 확인: 브라우저로 열기만

# v2.5.4: 상태창·시스템 문구 줄(쌍점 끝 줄, "이름: 값" 항목 줄끼리, 줄표로 감싼 줄)은 잇지 않음,
#         여러 문단 대사에서 다음 문단을 다시 " 로 여는 한국어 글, 문장 끝 뒤 띄어 쓴 말줄임표, 대사 속 긴 인용 나누기
eng = (root / "src" / "engine.cpp").read_text(encoding="utf-8")
assert "bool isDashFramed(const S& t)" in eng and "bool isFieldLine(const S& t)" in eng
assert "if (isFieldLine(a.t) && isFieldLine(b.t)) return false;" in eng
assert "dq % 2 == 1) carry = 0;" in eng
assert "auto dotLike = [](C c)" in eng
assert "k - o - 1 >= kLongSpeech" in eng

# TEST4: reviewed core includes the source-coordinate boundary context.
# Guard the reviewed core byte-for-byte, undoing its entry-point rename.
import hashlib
raw = (root / "src" / "engine.cpp").read_bytes()
marker = b"\n\n// Repair detached wrappers before the ordinary engine"
assert raw.count(marker) == 1
before, extra = raw.split(marker, 1)
assert before.count(b"static std::u32string TidyProcessBase(") == 1
before = before.replace(b"static std::u32string TidyProcessBase(", b"std::u32string TidyProcess(", 1)
actual = hashlib.sha1(b"blob " + str(len(before)).encode() + b"\0" + before).hexdigest()
# Reviewed core also protects distinct vertical box-drawing rows.
# The local source-layout and symbol-row tests verify these changes.
assert actual == "f107eeae8b403526b68fd4bb2f3b65d984280a31", actual  # v2.11.0: 태그 줄 판별과 연결 막기 (v2.9.3: 따옴표 세는 방법만 바꿈(결과 같음) (v2.9.2: 낱말 단위로 넘긴 좁은 글 판별 (v2.9.1: 들여쓰기 문단 판단을 줄 둘레로 (v2.8.3: 빠른 글자 판별·글자 종류 경계 문장 나눔)))
assert b"std::vector<char> localSentenceLine(n,0)" in before
assert b"(blockStyle && !longBlock[i]) || localSentenceLine[i]" in before
assert b"fixDetachedWrappers(inRaw,perm)" in extra
assert b"if(opt.joinMode!=0||opt.spaceMode!=0" in extra
# TEST5: preserve mode does not bypass the narrowly scoped detached-wrapper pass.
wrapper = extra[extra.index(b"static S renderBoundaryPlan("):extra.index(b"// Collect physical evidence")]
assert b"opt.splitMode==2" not in wrapper
assert b"fixDetachedWrappers(inRaw,perm)" in wrapper
# Exact source evidence participates in the measured core boundary decision.
# Residual reconciliation uses one scan and still validates both anchors.
assert b"context->match(lines[i-1],lines[i])" in before
assert b"return newline?(opt.splitMode==2||g->exact):(!g->breakOnly&&!wantSpace&&space);" in extra
assert b"(*m)[end]!=int(g->b)||out[end]!=inRaw[g->b]" in extra
assert b"renderBoundaryPlan(raw,ref,nullptr,&map,{},&evidence)" in extra
assert b"text=renderBoundaryPlan" in extra
assert b"if(ready)return;" in extra
assert b"regularParagraphLayout(inRaw)" in extra
assert b"if(repeat&&finish" in extra
assert extra.count(b"renderBoundaryPlan(")==3  # definition, reference, public entry; never recursive
assert extra.count(b"physicalFinal.begin(),physicalFinal.end()") == 1
assert b"size_t primary=0,fallback=0,write=0;" in extra
assert b"input.apply(deletionEdges(chars));" in extra

name = "static size_t RpHitFrom("
start = search.index(name)
opening = search.index("{", start)
depth = 1
end = opening + 1
while depth and end < len(search):
    depth += (search[end] == "{") - (search[end] == "}")
    end += 1
assert depth == 0
func = search[start:end]
harness = r"""
#include <algorithm>
#include <vector>
#include <string>
#include <cstddef>
#include <cassert>
struct RpHit { size_t a, b; std::wstring rep; };
""" + func + r"""
int main() {
  std::vector<RpHit> hits;
  assert(RpHitFrom(hits, 0) == 0);
  for (size_t i = 0; i < 200000; ++i) hits.push_back({3*i+1, 3*i+2, {}});
  for (size_t i = 0; i <= 600000; ++i) {
    const size_t expect = i == 0 ? 0 : std::min((i + 1) / 3, (size_t)200000);
    assert(RpHitFrom(hits, i) == expect);
  }
  for (size_t i = 1; i < hits.size(); i += 137) {
    size_t idx = RpHitFrom(hits, hits[i].a);
    assert(idx == i && hits[idx].b == hits[i].b);
    size_t prior = RpHitFrom(hits, hits[i].a) - 1;
    assert(prior == i - 1);
  }
}
"""
with tempfile.TemporaryDirectory() as td:
    cc = Path(td) / "check.cpp"
    exe = Path(td) / "check"
    cc.write_text(harness, encoding="utf-8")
    subprocess.run(["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", str(cc), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
# v2.5.6: 읽기 모드 수정 모드 · 목차 복사·삽입 흐름
assert "static void SetReadEdit(bool on, bool quiet = false)" in main
assert "if (!on) SetReadEdit(false, true);" in main            # 정리 모드로 가면 수정 모드를 끝내고 고친 글을 옮김
assert "static wstring ResultText() { EditCommit();" in main   # 저장·확인 전에 큰 글의 고친 내용을 정리 결과로
assert "EditCommit();  // 큰 글을 읽기 모드에서 고친 중이면" in main  # 다시 넣기 전에 옮김 (보기 설정·목차 삽입)
assert "if (g_reading && g_readEdit) {" in main                # 수정 모드는 쪽 넘김 마우스·키를 쓰지 않음
assert "bool ro = (g_reading && ed == g_dst) ? !g_readEdit : g_preview;" in main
assert "g_editPending = true;" in body("static void RpCommit()", search)  # 바꾼 글은 필요할 때 EditCommit이 옮김 (v2.5.7)
assert "TocBlock blk = FindTocBlock(head);" in search            # 찾기 창 회차 칸도 글 앞 목차를 뺌
# v2.5.6: 다시 정리 전 확인 — 예(저장 후)/아니요/취소, 취소하면 옵션을 되돌림
assert "MB_YESNOCANCEL | MB_ICONQUESTION);\n    if (r == IDCANCEL) return false;\n    if (r == IDYES) return DoSave();" in main  # AskSaveFirst
assert "if (ok) CbRemember(cb); else CbRevert(cb);" in main
assert "if (!g_path.empty() && !ConfirmDiscardEdits()) { CbRevert(cb); return 0; }" in main
assert "ReloadDst(headCp);" in main and "SendMessageW(g_dst, EM_SETSEL, headCp, headCp);" in main  # 목차 삽입 뒤 글 앞 목차로
# 글 앞 목차 클릭: 읽기 모드(수정 모드 아님)에서만, 쪽 넘김보다 먼저, 밑줄은 그리기만(글·서식 그대로)
assert "if (!g_reading || g_readEdit || g_text.empty() || g_busy) return -1;" in main
assert "if (ti >= 0) { SetFocus(h); TocClickJump(ti); AutoArm(); return 0; }\n            if (InFlipZone(" in main
assert "TocHoverSet(-1);    // 목차 줄 밑줄은 읽기 때만" in main
assert "SetUnderline" not in main  # 밑줄은 서식이 아니라 그리기로
# [붙여넣기]·[지우기]: 글이 있으면 먼저 묻고(기본 아니요), 바로 뒤 Ctrl+Z로 한 번 되돌림. 오른쪽 단추 메뉴도 같은 확인
assert "MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2" in body("static bool AskReplaceDoc(")
pa = body("static void PasteAsSourceAsk()")
assert 'ConfirmLeave(L"붙여넣은 글로 바꿈")' in pa and "AskReplaceDoc(" in pa
assert main.count("PasteAsSourceAsk();") == 2 and main.count("    PasteAsSource();") == 1  # 단추·메뉴 모두 확인을 거침 (부르는 곳은 확인 함수 하나)
assert "AskReplaceDoc(" in body("static void ClearAll() {") and "DocUndoSnap();" in body("static void ClearAll() {")
assert "if (ctl && !sh && wp == 'Z' && DocUndoRestore()) return 0;" in main
# DmUpdate: 글 칸 글을 한 번만 꺼냄 (LF가 따로 있으면 예전 방법)
dm = body("static void DmUpdate(HWND h)")
assert dm.count("RawRichText(h") == 2 and "if (in.find(L'\\n') != wstring::npos)" in dm
print("v2.5.6 source contracts (flow fixes) and 600,001 actual hit-index cases: PASS")

# v2.5.5: 고정폭으로 끊긴 줄은 줄 단위로 미리 나누거나 따옴표를 옮기지 않음 (줄 길이가 바뀌면 끊긴 줄을 못 이음),
#         문단마다 따로 끊은 글 알아보기, 글자 수로 끊은 일본어·중국어 글, 짝 잃은 따옴표 하나만 따로 두기
assert "static std::vector<char> fixedWidthLines(const std::u32string& in)" in eng
assert eng.count("fixedWidthLines(in)") == 3                                                  # 줄 나누기·밀린 따옴표(곧은·모양 있는) 세 곳
assert "return cd.line < fw.size() && (fw[cd.line] & 2);" in eng
assert "if (fixedLine(L, 3)) continue;" in eng
assert "if (!glue && !fixedLine(lno))" in eng and "if ((full >= 2 || junction) && !fixedLine(lno))" in eng
assert "static bool straightResync(const S& p, int startQ, std::vector<char>& role, bool& inside, size_t& lastOpen, int nq) {" in eng
assert "straightResync(p, startQ, role, inside, lastOpen, nq);" in eng                        # 문장 나누기
assert "if (straightResync(t, startQ, rl, ins, lo, dq)) { dqRole.swap(rl); dqOK = true; }" in eng   # 띄어쓰기 다듬기
assert "if (seqBad < 2) return false;" in eng and "if (cost[m][endSt] + 2 > seqCost) return false;" in eng  # 바른 글은 예전 그대로
assert "if (cut && !CW && !westText) {" in eng and "if (bc && bs > ws2 && bs >= 8) { CW = bc; W = 0; }" in eng
assert "N >= 8 && untermN >= 3) {" in eng and "seen.size() >= 6 && cnt * 100 >= N * 4" in eng
assert "if (carry == 1 ? (d2 % 2 == 1 || firstClose) : (c2 > o2)) { found = true; break; }" in eng
for c in ("fixedwidth_dialogue_junction", "paragraph_wrapped_mobile", "shifted_quote_narration_end", "missing_quote_one_line"):
    assert (root / "tests/cases" / c / "expected.txt").exists()
assert (root / ".github/release-notes/v2.5.5.md").exists()

# v2.5.5 (같은 판 다시 배포): 밀린 닫는 따옴표 바로잡기를 모든 따옴표에 같은 규칙으로 (곧은 " ', 둥근·낫표 ” ’ 」 』)
assert "static std::u32string fixShiftedQuotes(const std::u32string& in, std::vector<int>& perm, C qc = '\"') {" in eng
assert "std::u32string inS = preserve && opt.joinMode == 1 ? S() : fixShiftedQuotes(inRaw, permQ, '\\'');" in eng
assert "static std::u32string fixShiftedDirectional(const std::u32string& in, std::vector<int>& perm) {" in eng
assert "std::u32string w2 = fixShiftedDirectional(s1, perm2);" in eng
assert (root / "tests/cases/shifted_quote_all_kinds/expected.txt").exists()
assert (root / "tests/cases/apostrophe_not_quote/expected.txt").exists()   # '90년대 · It's · 5'10" 는 따옴표가 아님

# v2.5.7: 결과 칸을 고친 뒤(읽기 모드 수정·목차 삽입·바꾸기·정리 모드에서 직접) 정리 결과와 원본↔결과 위치 표를 함께 맞춤
ec = body("static void EditCommit() {")
assert "CommitResult(nt);" in ec
assert "if (g_text.empty() || (g_preview && !g_reading)) return;" in ec      # 정리 모드의 큰 글(앞부분만 보임)은 옮기지 않음
cr = body("static void CommitResult(U32& nt) {")
assert "BuildMaps();" in cr and "++g_chgResGen;" in cr
# 읽기 모드에서 고친 글은 원본에도 (정리 모드 원본 칸에 보이고, 다시 정리해도 남음), 정리 모드에서 고친 글은 결과에만
assert "if (g_reading) {" in cr and "rt::ApplyEdit(g_text, g_out, g_outToSrc, nt, ns, nm, &pos);" in cr
assert "g_srcEdited = true;" in cr and "g_srcStale = true;" in cr and "g_prevSrcEnd = np(g_prevSrcEnd);" in cr and "b = np(b);" in cr
assert "if (g_busy) g_again = true;" in cr
assert "rt::PatchMap(g_out, g_outToSrc, nt, nm);" in cr and "g_resultOnly = true;" in cr
assert "if (!(g_dstDirty || g_srcEdited) || g_busy || g_text.empty()) return false;" in body("static bool HasUnsavedEdits() {")  # 저장하지 않고 닫으면 물음
assert "if (!ResultOnlyEdits()) return true;" in body("static bool ConfirmDiscardEdits() {")   # 원본에도 들어간 고친 글은 다시 정리해도 남으므로 묻지 않음
assert "g_srcEdited = false; g_resultOnly = false;" in body("static void ShowSource() {")
assert "g_docUndo.armed = false; g_editPending = true; }" in main           # 고친 글은 모드와 상관없이 옮길 글로 표시
sr = body("static bool SyncReady(bool fromDst = false) {")
assert "g_dstDirty" not in sr and "SrcHeld()" in sr and "g_outToSrc.size() == g_out.size()" in sr
assert "if (fromDst && GetKeyState(VK_LBUTTON) >= 0 && GetKeyState(VK_RBUTTON) >= 0) return false;" in sr  # 글을 치는 중에는 훑지 않음
assert "if (!SyncReady(true)) return;" in body("static void SyncFromDst(")
ti = body("static void TocInsert() {")
assert "CommitResult(nt);" in ti and ti.index("CpOf(cur, ob)") < ti.index("CommitResult(nt);")
assert "EditCommit();" in body("static void ShowMarkMenu(") and "EditCommit();" in body("static void AddMark() {")
fr = body("static void FinishReprocess(ProcJob& j) {")
assert "const bool dropEdits = g_resultOnly && g_dstDirty && !g_newDoc;" in fr and "g_lastSaved.clear();" in fr
assert "HasUnsavedEdits()" not in fr  # 다시 정리 중에는 고친 글을 원본으로 옮기지 않음 (새 결과와 어긋나지 않게)
# v2.5.7: 앞서 저장한 결과(…_정리.txt)를 다시 열어 저장해도 이름이 늘어나지 않음
op = body("static wstring OutPath(const wstring& p) {")
assert 'static const wstring tag = L"_정리";' in op and "return stem + L\".txt\";" in op  # 다시 정리로 고친 글이 바뀌면 다음 저장은 덮어쓸지 물음
assert "if (k == 1 && (g_dstDirty || g_rpWnd)) return false;" in main
# v2.5.7: 여러 파일 정리 — 다른 폴더에 원래 이름으로 저장 (원본 폴더는 고를 수 없음)
assert 'L"다른 폴더에 원래 이름으로 저장…"' in main
bo = body("static wstring BwOutPath(const wstring& f) {")
assert "if (dest == 2 && !g_bwDir.empty())" in bo and 'return g_bwDir + L"\\\\" + n + L".txt";' in bo
bs = body("static void BwStart() {")
assert "if (!SameDir(DirOf(b.path), g_bwDir)) continue;" in bs and "return;" in bs[bs.index("SameDir"):]
assert (root / ".github/release-notes/v2.5.7.md").exists()
assert (root / "tests/check_edit_source.py").exists()
# v2.5.8: 회차 제목 — 번호 줄 다음 줄의 부제 합치기, 제목과 본문 사이 늘 빈 줄, 번호 통일·위아래 줄·【 】 (정리 결과는 tests/run_cases.py가 확인)
assert "bool parseChap(const S& v, ChapMark& cm)" in eng and "lines[i + 1].subT = true;" in eng
assert "if ((chap[pi] && prevKind == 0) || (chap[pi - 1] && p.kind == 0)) blank = true;" in eng
assert "kUnitMarkChanged" in eng and "if (opt.chapNorm) {" in eng  # 단위 맞추기는 글 전체를 본 뒤 (TidyProcess)
assert "bool chapNorm" in head and "int  titleMark" in head and "int  titleFixes" in head and "int  mdFixes" in head
assert "TM stripBold(const TM& in, int& fixes)" in eng and "if (opt.removeJunk && p.kind != 2) p.x = stripBold(p.x, R.mdFixes);" in eng
ro = body("static TidyOptions ReadOptions() {")
assert "o.chapNorm = t == 1 || t == 3 || t == 5;" in ro and "o.titleMark = (t == 2 || t == 3) ? 1 : (t == 4 || t == 5) ? 2 : 0;" in ro
assert 'IniSet(L"title", CbSel(g_cbTitle));' in main and "sel(g_cbTitle, 0);" in main
assert "case ID_ELLIPSIS: case ID_TITLE:" in main
assert "sum.titleFixes += r.titleFixes; sum.mdFixes += r.mdFixes;" in main and "sum.titleFixes += r.titleFixes; sum.mdFixes += r.mdFixes;" in eng
# 읽기 모드 회차 제목 강조: 보이는 부분만, 수정 모드에서는 지움, 글자 크기는 그대로(줄 나눔·쪽 넘김 위치 그대로)
ce = body("static void ChapEmphTick() {")
assert "if (fresh && g_ce.lo >= 0 && first >= g_ce.lo && last <= g_ce.hi) return;" in ce and "!g_readEdit" in ce
assert "            ChapEmphTick();  // 회차 제목 강조 (v2.5.8: 보이는 부분만)" in main  # 읽기 모드 타이머(읽은 곳 %)와 함께
assert "SetSize" not in body("static void ChapEmphSet(")
# 칸 머리 글자 수 (뒤에서 정리할 때는 정리 스레드에서 셈)
assert "j->srcChars = CountChars(*j->text);" in main and "Thousands(j.outChars)" in main
assert (root / ".github/release-notes/v2.5.8.md").exists()
print("v2.5.7 source contracts (edit commit + position map, original-name batch save): PASS")
print("v2.5.8 source contracts (chapter titles, title options, reading-mode title emphasis): PASS")
# v2.5.9: 번호 통일은 글의 언어에 맞게, 제목 점선은 제목 길이에 맞게, 따옴표 낫표·꺾쇠
assert "int chapScript = 0;" in eng and 'static const char32_t* kUnitsCN = U"话章回篇幕卷部节";' in eng
assert 'L"낫표 「 」 『 』", L"꺾쇠 « » ‹ ›"' in main
assert (root / ".github/release-notes/v2.5.9.md").exists()
print("v2.5.9 source contracts (language-aware numbering, sized dotted rules, quote styles): PASS")
# v2.6.0: 제목 점선은 ┈ 고정 길이(기본 12, 모바일에서도 한 줄), [긴 문단만 나누기] 글자 수 칸은 없애고 기본 400자.
# 화면에 없는 설정은 별도 고급 설정 파일(YamoonCleanReader_고급설정.ini) — 동작은 tests/check_advanced_windows.py가 Windows에서 확인
assert "const size_t ruleN = (size_t)std::min(30, std::max(4, opt.ruleLen));" in eng
assert "auto titleRule = [&](const TM&) { return S(ruleN, (C)0x2508); };" in eng
assert "std::min(30, std::max(6," not in eng
assert "int  ruleLen     = 12;" in head and 'std::u32string sceneMark = U"* * *";' in head   # 기본값 = 고급 설정이 없던 때와 같음
assert "opt.sceneMark.empty() ? S(U\"* * *\") : opt.sceneMark" in eng
assert "int longLen = 400;" in main and "int ruleLen = 12;" in main and 'wstring sceneMark = L"* * *";' in main
assert "int recentMax = 20;" in main and "int posMax = 150;" in main and "int autoExtra = 0;" in main and "int fullHalf = 0;" in main
assert "o.longLen = g_adv.longLen;" in main and "o.fullToHalf = g_adv.fullHalf != 0;" in main and "o.ruleLen = g_adv.ruleLen;" in main
for gone in ("g_edLong", "g_longApplied", "g_rcLongBox", "LongLenValue", "TIMER_LONG)", 'IniSet(L"longlen"', 'L"자", 2',
             "g_chkHalf", 'IniSet(L"half"', "kMaxRecent"):
    assert gone not in main, gone
assert 'GetPrivateProfileIntW(L"opt", L"half", 0, g_ini.c_str())' in main            # 예전 전각→반각 설정은 이어받음
assert 'GetPrivateProfileIntW(L"opt", L"longlen"' not in main                       # 예전 글자 수 칸 값은 되살리지 않음
assert main.count("AdvWriteFile(") == 5  # 정의 + 처음 만들기 + 빠진 항목 채우기 + [설정]에서 다시 만들기 + 고급 설정까지 초기화
assert "WritePrivateProfileStringW(L\"advanced\"" not in main                     # 고급 설정 파일은 앱이 수시로 쓰지 않음
assert "tc.nDefaultButton = 1001;" in main                                           # 초기화 기본 단추: 옵션만
assert 'label(1, 0, L"나누기", lwB); ctrl(1, g_cbSplit, 0, gx[1] + lwB, cw, true);' in main
assert "int nat[5] = {lwA + cwA, lwB + cwB, lwC + cwC, chkW1," in main
assert 'ctrl(3, g_chkHanja, 2, gx[3], chkW1, false);' in main
assert "put(g_btnSet, right - miniFold - S(2) - miniReset - S(2) - miniSet, my, miniSet, S(22));" in main
assert "case ID_SETTINGS:\n            OpenAdvSettings();" in main
# 점검 보완: 잘못된 값·모르는 항목은 창이 뜬 뒤 확인 창으로 (상태줄은 곧 다른 안내로 바뀜), 예전 half는 이어받은 뒤 지움
assert "if (!g_advWarn.empty()) PostMessageW(h, WM_APP_ADVWARN, 0, 0);" in main and "case WM_APP_ADVWARN:" in main
assert "if (!g_advWarn.empty()) SetStatus(g_advWarn);" not in main
assert "auto total = [&](int T) { int t = 0; for (int i = 0; i < 5; ++i) t += std::max(nat[i], T); return t; };" in main  # 남는 폭: 다섯 묶음 같은 폭
assert "fileMore" not in main
assert 'if (AdvWriteFile(g_advPath, kv) && oldHalf) WritePrivateProfileStringW(L"opt", L"half", nullptr, g_ini.c_str());' in main
assert "고급 설정에 모르는 항목이 있어" in main
for gone in ("ID_LONGLEN", "ID_HALF", "TIMER_LONG"):
    assert gone not in main, gone
assert (root / ".github/release-notes/v2.6.0.md").exists()
print("v2.6.0 source contracts (fixed-length dotted rules, advanced settings file, tidy panel): PASS")

# v2.6.1: 되풀이되는 회차 줄(【古代修真】01 · 01｜제목)을 글 전체로 한 번 훑어 알아봄 — 엔진과 읽기 모드 목차가 같은 판별(chapter_series.h)을 씀.
#         약한 단위(卷·節·部·集·篇·幕) 뒤에 붙여 쓴 본문 문장(第二節下課…·第一卷今天…)과 권 끝 표시(…・完）)는 제목이 아님.
series = (root / "src/chapter_series.h").read_text(encoding="utf-8")
assert '#include "chapter_series.h"' in engine and '#include "chapter_series.h"' in main
assert "inline Series detect(const U& text)" in series and "inline bool endMarker(const U& v0)" in series
assert "chapseries::Series series = chapseries::detect(inRaw);" in engine          # 큰 글을 나누기 전에 글 전체로
assert before.count(b"chapseries::detect(") == 1                                     # 기존 엔진 그대로
legacy, new_plan = extra.split(b"namespace source_boundary {", 1)
assert legacy.count(b"chapseries::detect(") == 8  # 기존 6곳 + v2.8.3 빈 줄 사이 끊긴 조각 판별 + v2.9.1 위치와 상관없는 줄 끊김 판단
old_plan, flow_plan = new_plan.split(b"static std::vector<Decision> paragraphFlow(", 1)
assert old_plan.count(b"chapseries::detect(") == 1
flow_plan, witness_plan = flow_plan.split(b"namespace source_witness {", 1)
assert flow_plan.count(b"chapseries::detect(") == 1
assert witness_plan.count(b"chapseries::detect(") == 2  # final layout also protects chapter rows
assert b"source_witness::collect(inRaw,opt,ref)" in witness_plan
assert b"source_witness::reconcile(inRaw,witnessed" in witness_plan
assert b"if(opt.splitMode!=1&&opt.splitMode!=2)return {};" not in witness_plan
assert b"if(needReference)ref.ensure();" in witness_plan
assert b"ref.shortProgressiveRepair=false;" in legacy
assert b"source_boundary::collect(inRaw)" in new_plan
assert b"flow=source_boundary::paragraphFlow(inRaw,opt,ref);" in new_plan  # v2.8.3: 독립 분석 동시 계산
assert b"if(opt.splitMode==1)flow.clear();" not in new_plan
assert b"Source recovery is independent of paragraph formatting" in new_plan
assert b"formatSentencePieces(" in before and b"formatSentencePieces(" in witness_plan
assert b"formatPreservedParagraphs(first.text,first.map,opt,first.report)" in witness_plan
assert b"preserveParagraphGaps(prev.text,next.text)" in witness_plan
assert b"source_witness::atomicContinuations(inRaw,opt,refAtoms)" in witness_plan  # v2.8.3: 자기 참고본으로 동시 계산
assert b"source_witness::reconcile(inRaw,atoms" in witness_plan
assert b"o.splitMode=1;o.blankMode=0;o.shortProgressiveRepair=false;" in witness_plan
assert b"source_boundary::reconcile(inRaw,sourcePlan" in new_plan
assert b"ref.ensure();" in flow_plan
assert b"ref.blankMode=0;ref.splitMode=0;ref.shortProgressiveRepair=false;" in legacy
progressive = extra[extra.index(b"static std::vector<mixed_break::Edit> shortProgressiveGaps("):extra.index(b"std::vector<TidyJoin> TidyClauseBreaks(")]
assert progressive.count(b"chapseries::detect(") == 1
assert progressive.index(b"if(!out.empty()){") < progressive.index(b"chapseries::detect(")
assert extra.index(b"if(found.empty())return out;") < extra.index(b"auto series=chapseries::detect(s);\n    for(auto g:found)")   # 후보가 있을 때만 회차 검사 (속도)
assert extra.index(b"if(peak<8||peak*100<totalOpen*60)return {};") < extra.index(b"series=chapseries::detect(s);")

assert 'bool edge = chapEdge(v, u + 1) || (di && cjkUnit && chapIn(v[u], U"章話话回"));' in engine
assert 'chapIn(v[p - 1], U"章話话回")' in engine
assert "if (chapUnit[i] && chapUnit[i + 1] && chapUnit[i] != chapUnit[i + 1]) continue;" in engine  # 제1부 끝 / 제1장은 묶지 않음
assert 'if (TocIn(u, U"卷巻幕")) return edge;' in main
assert "return IsChapterLineMore(t, a, b) || g_series.match(L);" in main
assert main.count("chapseries::detect(") == 1 and main.count("SeriesFor(") >= 4      # 글이 바뀔 때만 훑음
assert "reset * 10 <= cnt || cnt >= 15 * (reset + 1)" in series                       # 회차마다 다시 세는 소제목 번호 제외
assert (root / ".github/release-notes/v2.6.1.md").exists()
print("v2.6.1 source contracts (repeated chapter lines, weak-unit body sentences, volume-end markers): PASS")

# v2.6.2: original layout mode keeps its saved value and respects original blank lines.
assert 'L"원문 문단 유지"' in main and 'static const int m[3] = {1, 0, 2}' in main
assert "const bool preserve = opt.splitMode == 2;" in engine and "strongAttach" in engine
assert (root / ".github/release-notes/v2.6.2.md").exists()
print("v2.6.2 source contracts: PASS")

# v2.6.3: the tested lexical table, separate language gate and redistribution notices.
assert (root / ".github/release-notes/v2.6.3.md").exists()
assert '#include "repair_lexicon.h"' in engine
assert "const bool foreignDoc = std::none_of" in engine and "if(!foreignDoc" in engine
assert subprocess.check_output(["git", "hash-object", "src/repair_lexicon.h"], cwd=root, text=True).strip() == "b0caaf23c4532ff680cdb621553a3e4a59e5a4da"
assert (root / "third_party/repair_lexicon/LICENSE.txt").exists()
assert (root / "third_party/repair_lexicon/NOTICE").exists()
notices = (root / "dist/THIRD_PARTY_NOTICES.txt").read_text(encoding="utf-8-sig")
assert "kiwipiepy-model 0.26.0" in notices and "Apache License" in notices
print("v2.6.3 source contracts (lexical data, language isolation and notices): PASS")

# v2.7.0 release isolation, layout and manual
assert "34. v2.7.0" in manual and manual.index("33. v2.6.3") < manual.index("34. v2.7.0")
assert "3-1. 파괴된 문단 복구" in manual
assert (root / ".github/release-notes/v2.7.0.md").exists()
assert (root / "tests/restore_layout_test.cpp").exists()
assert "formatRecoveredSentences" in (root / "src/restore_adapter.h").read_text(encoding="utf-8")
assert 'L"YamoonCleanReader.ini"' in main
print("v2.7.0 production release and recovery layout contracts: PASS")

# v2.7.5: retain the explicit option and recovery reference isolation.
assert "opt.shortProgressiveRepair?evidenceValue(ev.progressive,[&]{return shortProgressiveGaps(inRaw);})" in engine
assert "const bool weakAllowed=opt.blankMode==0&&opt.splitMode!=2;" in engine
assert "return !e.breakOnly||!weakAllowed;" in engine
assert "if(!progressive.empty()&&!baseReport->listLike)" in engine
assert engine.count("ref.shortProgressiveRepair=false;") == 1
assert "refOpt.shortProgressiveRepair=false;" in (root / "src/restore_adapter.h").read_text(encoding="utf-8")
assert (root / ".github/release-notes/v2.7.5.md").exists()
print("v2.7.5 progressive auxiliary correction isolation contracts: PASS")

# v2.7.5 supplementary build: foreign-only evidence and independent recovery application.
assert "opt.shortProgressiveRepair&&(opt.blankMode==0||opt.splitMode==2)" in engine
assert "if(!foreign.empty()&&!baseReport->listLike)" in engine
foreign = extra[extra.index(b"static std::vector<mixed_break::Edit> foreignLineGaps("):extra.index(b"// Recognize a complete auxiliary word")]
assert b"if(isHangul(c)" in foreign
assert foreign.count(b"chapseries::detect(") == 1
recovery = (root / "src/paragraph_restore.h").read_text(encoding="utf-8")
assert recovery.index("inline Result processEstablished(") < recovery.index("inline Result applyAdditionalEdges(") < recovery.index("auto fixed=remapRecoveryStage(apply(accepted.text,edits,true)")
assert "applyAdditionalEdges(raw,processEstablished(raw,mode,true),candidates)" in recovery
adapter = (root / "src/restore_adapter.h").read_text(encoding="utf-8")
assert adapter.index("const int altLeft=restore_fixed::measure(alt).open;") < adapter.rindex("r=applyAdditionalEdges(part,std::move(r),candidates);")
assert adapter.count("TidyCollectBoundaryEvidence(part)")==1
assert adapter.count("formatRecoveredSentences(std::move(r)")==1
assert "additionalClauseFinder=&RestoreAdditionalClauseEdits" in (root / "src/restore_adapter.h").read_text(encoding="utf-8")
print("v2.7.5 supplementary multilingual/recovery isolation: PASS")

# v2.7.6: mixed-script evidence remains local; fallback validates only the new whitespace edit.
assert "documentForeignLineGaps(inRaw)" in engine
assert "clausePredicateWord" in engine and "shortClauseHead" in engine
assert "remapRecoveryStage(apply(accepted.text,edits,true),accepted,accepted.text,true)" in recovery
assert (root / ".github/release-notes/v2.7.6.md").exists()
print("v2.7.6 local grammatical and mixed-language evidence contracts: PASS")

assert (root / ".github/release-notes/v2.8.0.md").exists()
assert (root / ".github/release-notes/v2.8.1.md").exists()


# v2.8.2 production mode: one checkbox, no selectable Smart path. The old
# key in an existing INI is ignored; normal options and engine are untouched.
assert (root / ".github/release-notes/v2.8.2.md").exists()
assert 'VALUE "FileVersion", "2.12.3"' in rc
assert '[2.8.2 — 파괴된 문단 복구' in manual
routing=main[main.index("static paragraph_restore::Mode ReadRestoreMode()"):main.index("static void UpdateRestoreControls()")]
assert "Mode::Off" in routing and "return paragraph_restore::Mode::Full;" in routing
assert 'ID_RESTORE_MODE' not in main and 'g_cbRestoreMode' not in main and 'Mode::Smart' not in main
assert 'L"restoreMode"' not in main
assert 'MkCheck(ID_RESTORE, L"파괴된 문단 복구", false)' in main
assert "put(g_chkRestore,cx," in main
assert adapter.count("finalizeParagraphAuthority(part,")==2
assert "preserveIndependentParagraphWitnesses(part,r," in adapter
for path,expected in (("src/engine.cpp","7266d16dae3f8140f48a093c4b1479ee1ed91fbc"),
                      ("src/engine.h","9bfb11f891fd4870736713440d4d78c1fa47ad73")):
    assert subprocess.check_output(["git","hash-object",path],cwd=root,text=True).strip()==expected, path
print("v2.8.2 unified recovery routing, ordinary-engine identity and final paragraph authority: PASS")

# v2.9.0: 빈 줄·공백 줄 사이 끊긴 조각, 글자 종류 경계 문장 나눔, [합치지 않음] 줄 유지, 복구 결과를 기본 설정 모양에 맞춤
assert (root / ".github/release-notes/v2.9.0.md").exists()
assert "namespace fragment_bridge {" in engine and "fragment_bridge::find(inRaw)" in engine
assert "static int scriptFamily(C c)" in engine
assert "if(keepLinesOnly(opt))return tidyKeepLines(inRaw,opt,rep,outMap);" in engine
assert adapter.count("RestoreAlignToGeneral(part,")==2
assert "[2.9.0 — 끊긴 줄 정리와 복구 모드 결과 크게 개선]" in manual and "3-2. 어떤 설정을 고를까 (사용 팁)" in manual
print("v2.9.0 bridged fragments, script-change split, keep-lines option and general-form recovery: PASS")
# v2.9.1: 위치와 상관없는 줄 끊김 판단 (붙여넣기·파일 속 결과 일치), 들여쓰기 문단 판단을 줄 둘레로
assert (root / ".github/release-notes/v2.9.1.md").exists()
assert "static std::vector<mixed_break::Edit> localBreakEdges(const S& s,bool acrossBlank)" in engine
assert "auto localEdges=localBreakEdges(inRaw,opt.blankMode==0&&opt.splitMode!=2);" in engine
assert "std::vector<char> indentAt(n, 0);" in engine
assert "[2.9.1 — 끊긴 줄 판단을 위치와 상관없이 같게]" in manual
print("v2.9.1 position-independent line-break decisions: PASS")
# v2.9.2: 낱말 단위로 넘긴 좁은 글의 띄어쓰기, 조사 맞춤 보완, 찾기·바꾸기 창 폭
assert (root / ".github/release-notes/v2.9.2.md").exists()
assert "struct WrapVote {" in engine and engine.count(".word())") == 2
assert "RoTailOk(t, pos + cur.size())" in (root / "src/reader_tools.h").read_text(encoding="utf-8")
assert "RECT cr = {0, 0, S(496), RpClientH(false)};" in search
assert "[2.9.2 — 좁은 폭 글의 띄어쓰기와 조사 맞춤 보완]" in manual
print("v2.9.2 narrow word-wrap spacing, particle matching and find window width: PASS")
# v2.9.3: 새 화면(화면 색 세 벌·옵션 상자), 한 줄로 이어진 큰 글 속도, 여러 파일 변환의 줄바꿈 통일
assert (root / ".github/release-notes/v2.9.3.md").exists()
assert "static const Skin kSkins[3]" in main and "static int SkinOf(int mode)" in main and "static std::vector<Card> g_cards;" in main
assert "mode == 2 ? SKIN_DARK : mode == 3 ? SKIN_IVORY : SKIN_BLUE" in main  # 예전 설정값(1 밝게, 2 어둡게)을 그대로 이어 씀
# v2.9.3: 번역기와 같은 창 색 - 제목 줄은 한 곳에서만 칠하고, 윈도우 알림 창에도 적용
assert main.count("static void ApplyDialogTitle(") == 1 and main.count("if (msg == WM_ACTIVATE) ApplyDialogTitle(wp, lp);") == 4
assert "COLORREF cap = col::bar" in main and "cardHead[5], bar;" in main
batch = main[main.index("static DWORD WINAPI BwThread("):main.index("static void BwStart()")]
assert "t = NormalizeNL(t);" in batch and "t = NormalizeNL(Decode(bytes, enc));" in batch
split = engine[engine.index("static std::u32string splitWideGapLines("):]
split = split[:split.index("회차 머리말이 본문 줄에 붙은 곳")]
assert "const int before = seenDq;" in split and "for (size_t k = ls; k < i; ++k)" not in split
assert "[2.9.3 — 새 화면과 세 가지 화면 색]" in manual
print("v2.9.3 colour sets, option cards, linear long lines and batch newline handling: PASS")

# v2.10.0: 자동 스크롤 (읽기 모드)
assert (root / ".github/release-notes/v2.10.0.md").exists() and "[2.10.0 — 자동 스크롤]" in manual
print("v2.10.0 auto scroll: PASS")

# v2.11.0: 태그 줄, 소리 내어 읽기
assert (root / ".github/release-notes/v2.11.0.md").exists() and "[2.11.0 — 소리 내어 읽기와 태그 줄 정리]" in manual
assert "bool isTagLine(const S& t)" in engine and "tagWall=!tagMore&&(lines[i].tag||lines[i-1].tag)" in engine
assert "if(opt.joinMode!=1)TidyTagGaps(out,outMap,opt.splitMode!=2);" in engine and "TidyTagGaps(r.text" in adapter
tts = (root / "src/tts.inc").read_text(encoding="utf-8")
assert main.index('#include "search_replace.inc"') < main.index('#include "tts.inc"') and "tts" not in engine.lower()  # 정리 엔진은 음성을 모름
assert main.index("return TtsWorkerMain();") < main.index("if (HandOffToRunning()) return 0;")
assert all(len(h) == 64 for h in re.findall(r'"([0-9a-f]{64})"', tts)) and len(re.findall(r'"([0-9a-f]{64})"', tts)) == 4  # 받는 파일 2개·DLL 2개 확인값
assert "L\"http://" not in tts and tts.count("L\"https://") == 2 and "WINHTTP_FLAG_SECURE" in tts
print("v2.11.0 tag lines and reading aloud: PASS")

# v2.12.0: 음성 파일(mp3)로 저장
save = (root / "src/tts_save.inc").read_text(encoding="utf-8")
assert (root / ".github/release-notes/v2.12.0.md").exists() and "[2.12.0 — 음성 파일(mp3)로 저장]" in manual
assert tts.count("TtsFinish(") == 2 and save.count("TtsFinish(") == 1  # 듣기와 저장의 쉬는 길이가 같음
assert save.count("LOAD_LIBRARY_SEARCH_SYSTEM32") == 3 and "여성 목소리" not in tts  # 미디어 기능은 쓸 때만 불러옴
print("v2.12.0 save as mp3: PASS")

# v2.12.1: 선택한 부분을 오른쪽 단추로 저장
assert (root / ".github/release-notes/v2.12.1.md").exists() and "[2.12.1 — 선택한 부분을 오른쪽 단추로 저장]" in manual
assert main.count("ID_M_SAVESEL") == 3
print("v2.12.1 save the selection from the right-click menu: PASS")

# v2.12.2: 여러 문장을 동시에 만들어 저장
assert (root / ".github/release-notes/v2.12.2.md").exists() and "[2.12.2 — 더 빠른 mp3 저장]" in manual
assert "TtsSpawn(p, threads)" in save and "if (!TtsSpawn(p)) return false;" in tts  # 듣기의 스레드 수는 그대로
print("v2.12.2 parallel saving: PASS")

# v2.12.3: 감정 낭독과 대사 목소리 (처음 상태는 지금까지와 같음)
assert (root / ".github/release-notes/v2.12.3.md").exists() and "[2.12.3 — 감정 낭독과 대사 목소리]" in manual
assert 'IniGet(L"ttsfeel", 0) == 1' in tts and 'IniGet(L"ttstalk", 0)' in tts
print("v2.12.3 expressive reading and dialogue voice: PASS")

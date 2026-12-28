// TextTidy - 문단 정리기 (Win32 GUI)
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <atomic>
#include <commctrl.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <richedit.h>
#include <richole.h>
#include <tom.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <chrono>
#include <memory>
#include <regex>
#include <algorithm>
#include <ctime>
#include <cstring>
#include <cmath>
#include <shlwapi.h>
#include <shlobj.h>
#include "engine.h"
#include "restore_adapter.h"
#include "epub.h"
#include "reader_tools.h"
#include "chapter_series.h"

using std::wstring;
typedef std::u32string U32;
// 반복 회차 모양 (v2.6.1): "【古代修真】01"·"01｜제목"처럼 글 전체에서 차례로 되풀이되는 회차 줄 (chapter_series.h).
// 글이 바뀔 때 한 번만 훑어 두고(정리 결과가 정해질 때, 찾을 글을 고를 때), 목차·회차 강조·찾기 창은 줄마다 이 결과로 확인함
static chapseries::Series g_series;
static size_t g_seriesLen = (size_t)-1;
static unsigned long long g_seriesSig = 0;
static void SeriesFor(const U32& t) {
    unsigned long long h = 1469598103934665603ull ^ t.size();
    size_t step = t.size() / 97 + 1;
    for (size_t i = 0; i < t.size(); i += step) { h ^= t[i]; h *= 1099511628211ull; }
    if (!t.empty()) { h ^= t.back(); h *= 1099511628211ull; }
    if (t.size() == g_seriesLen && h == g_seriesSig) return;   // 같은 글
    g_series = chapseries::detect(t);
    g_seriesLen = t.size(); g_seriesSig = h;
}

// ---------------------------------------------------------------------------
enum { E_UTF8, E_UTF8BOM, E_CP949, E_UTF16LE, E_UTF16BE, E_SJIS, E_GBK, E_BIG5, E_W1252, E_JOHAB,
       E_W1251, E_KOI8R, E_W1250, E_W1253, E_W1254, E_W1255, E_W1256, E_W1257, E_W1258, E_W874, E_EUCJP };
static const wchar_t* kEncName[] = {L"UTF-8", L"UTF-8 (BOM)", L"ANSI (CP949)", L"UTF-16 LE", L"UTF-16 BE",
                                    L"일본어 (Shift-JIS)", L"중국어 간체 (GBK·GB18030)", L"중국어 번체 (Big5)", L"서유럽 (Windows-1252)", L"한글 조합형 (Johab)",
                                    L"키릴 (Windows-1251)", L"러시아어 (KOI8-R)", L"중·동유럽 (Windows-1250)", L"그리스어 (Windows-1253)",
                                    L"터키어 (Windows-1254)", L"히브리어 (Windows-1255)", L"아랍어 (Windows-1256)", L"발트어 (Windows-1257)",
                                    L"베트남어 (Windows-1258)", L"태국어 (Windows-874)", L"일본어 (EUC-JP)"};
// 코드 페이지로 읽고 쓰는 인코딩 (유니코드가 아닌 것)
static UINT EncCp(int enc) {
    switch (enc) {
    case E_CP949: return 949; case E_SJIS: return 932; case E_GBK: return 54936;  // GB18030: GBK의 상위 규격 (GBK 글자는 같은 바이트)
    case E_BIG5: return 950; case E_W1252: return 1252; case E_JOHAB: return 1361; case E_EUCJP: return 20932;
    case E_W1251: return 1251; case E_KOI8R: return 20866; case E_W1250: return 1250; case E_W1253: return 1253;
    case E_W1254: return 1254; case E_W1255: return 1255; case E_W1256: return 1256; case E_W1257: return 1257;
    case E_W1258: return 1258; case E_W874: return 874;
    default: return 0;
    }
}

enum {
    ID_OPEN = 100, ID_SAVE, ID_SAVEAS, ID_BATCH, ID_HINT,
    ID_BLANK, ID_JOIN, ID_SPACE, ID_SPLIT, ID_SYNC, ID_PARASEP, ID_INDENT, ID_COLLAPSE, ID_JUNK, ID_ENC,
    ID_QUOTE, ID_ELLIPSIS, ID_HANJA, ID_READENC, ID_FOLD, ID_ABOUT, ID_ABOUT_OK, ID_SCENE, ID_RESET,
    ID_SRC, ID_DST, ID_PASTE, ID_CLEAR, ID_COPYALL,
    ID_M_CUT, ID_M_COPY, ID_M_PASTE, ID_M_SELALL, ID_M_SAVESEL,
    ID_READ, ID_MODE_TIDY, ID_VRESET, ID_RTOC, ID_RFIND, ID_RMARK, ID_RFULL,
    ID_MARK_ADD, ID_MARK_CLEAR, ID_THEME, ID_RECENT, ID_RECENT_CLEAR, ID_THEME_SYS, ID_THEME_LIGHT, ID_THEME_DARK, ID_SIZE_UP, ID_SIZE_DOWN, ID_VFONT, ID_VSIZE, ID_VCOLOR, ID_VFG, ID_VBG, ID_VLINE, ID_VMARGIN, ID_VBOLD,
    ID_CHG, ID_RAUTO, ID_VINDENT, ID_RESUME, ID_ABOUT_UPDATE, ID_AUTO_OFF, ID_RSCROLL, ID_RSCRSET,
    ID_TTS, ID_TTSSET,  // 소리 내어 읽기 · 그 옆의 빠르기·목소리(▾) (v2.11.0)
    ID_REDIT, ID_TOC_COPY, ID_TOC_INSERT, ID_TOC_SHOW,  // 읽기 모드 수정 · 목차 복사·삽입·글 앞 목차 보기
    ID_TITLE,  // 회차 제목 (v2.5.8)
    ID_SETTINGS,  // 고급 설정 파일 열기 (v2.6.0)
    ID_RESTORE, // 문단 복구
    TIMER_SRC = 2, TIMER_SAVED = 3, TIMER_READ = 4, TIMER_CHG = 5, TIMER_AUTO = 6, TIMER_BUSY = 8, TIMER_TTS = 9, TIMER_TTSDL = 10, TIMER_TTSIDLE = 11, TIMER_TTSSAVE = 12,
    ID_AUTO_BASE = 29500,  // 자동 넘김 간격 메뉴 항목
    ID_SCR_BASE = 29600,   // 자동 스크롤 빠르기 메뉴 항목
    ID_TOC_BASE = 20000, ID_MARK_BASE = 24000, ID_RECENT_BASE = 28000  // 목차·책갈피 메뉴 항목
};
enum { ID_RP_FIND = 500, ID_RP_REPL, ID_RP_FINDX, ID_RP_REPLX, ID_RP_CASE, ID_RP_WORD, ID_RP_UP, ID_RP_REGEX, ID_RP_NEXT, ID_RP_REPLACE,
       ID_RP_ALL, ID_RP_COUNT, ID_RP_RULE, ID_RP_LIST, ID_RP_EXPAND, ID_RP_INFO, ID_RP_L1, ID_RP_L2, ID_RP_L3, ID_RP_L4,
       ID_RP_JOSA, ID_RP_HITS };
enum { ID_RL_LIST = 540, ID_RL_FIND, ID_RL_REPL, ID_RL_REGEX, ID_RL_LINE, ID_RL_ADD, ID_RL_EDIT, ID_RL_UP, ID_RL_DOWN, ID_RL_DEL,
       ID_RL_PRESET, ID_RL_OK, ID_RL_CANCEL, ID_RL_INFO, ID_RL_L1, ID_RL_L2, ID_RL_HELP };
enum { ID_REPLACE = 600 };
enum {
    ID_BW_LIST = 300, ID_BW_ADD, ID_BW_UP, ID_BW_DOWN, ID_BW_REMOVE, ID_BW_CLEAR, ID_BW_SORT, ID_BW_MODE, ID_BW_DEST,
    ID_BW_START, ID_BW_CLOSE, ID_BW_OPENDIR, ID_BW_PROG
};


static HINSTANCE g_hInst;
static HWND g_hwnd, g_src, g_dst;
// Wheel delta remainders are kept separately for each editor.
static int g_wheelRemainder[2] = {0,0};
static HWND g_btnOpen, g_btnSave, g_btnSaveAs, g_btnBatch, g_btnTheme, g_btnRecent;
static int g_themeMode = 0;  // 0 Windows 설정 따르기, 1 밝게, 2 어둡게
namespace col { extern COLORREF editText, editBg; }
static HWND g_cbBlank, g_cbJoin, g_cbSpace, g_cbSplit, g_chkSync, g_cbParaSep, g_cbIndent, g_chkCollapse, g_chkJunk, g_cbEnc;
static HWND g_btnPaste, g_btnClear, g_btnCopyAll, g_btnReplace;  // 글 칸 머리의 작은 단추
static int g_srcMetaLeft = 0, g_dstMetaLeft = 0;     // 칸 머리 오른쪽 글이 시작할 수 있는 곳
static HWND g_cbScene, g_cbQuote, g_cbEll, g_chkHanja, g_cbReadEnc, g_btnFold, g_btnAbout, g_btnReset, g_btnSet;
static HWND g_chkRestore;
static HWND g_cbTitle;  // 회차 제목: 번호 통일·위아래 점선·【 】 (v2.5.8)
static const wchar_t* kAppName = L"야문 클린리더";
static const wchar_t* kVersion = L"2.12.3";
static const wchar_t* kDate = L"2026년 12월 28일";
static const wchar_t* kReleasesUrl = L"https://github.com/Yamoon-jjang/Yamoon-CleanReader/releases/latest";  // 정보 창 [새 버전 확인]
// 빌드 정보: GitHub Actions가 컴파일할 때 -DBUILD_UTC=<UTC 초> -DBUILD_SHA="<커밋>"으로 넣음.
// 직접 빌드하면 값이 없어 정보 창에 "개발본"으로 표시됨.
#ifndef BUILD_UTC
#define BUILD_UTC 0LL
#endif
#ifndef BUILD_SHA
#define BUILD_SHA ""
#endif
static wstring BuildDisplay() {
    const long long t = (long long)(BUILD_UTC);
    if (t <= 0) return L"개발본 (빌드 정보 없음)";
    ULARGE_INTEGER u; u.QuadPart = (ULONGLONG)t * 10000000ULL + 116444736000000000ULL;
    FILETIME ft; ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart;
    SYSTEMTIME utc, loc;
    if (!FileTimeToSystemTime(&ft, &utc)) return L"개발본 (빌드 정보 없음)";
    if (!SystemTimeToTzSpecificLocalTime(nullptr, &utc, &loc)) loc = utc;
    wchar_t b[64];
    swprintf(b, 64, L"%04u-%02u-%02u %02u:%02u (현지 시간)", loc.wYear, loc.wMonth, loc.wDay, loc.wHour, loc.wMinute);
    wstring r = b;
    const char* sha = BUILD_SHA;
    if (strlen(sha) >= 8) { r += L" · "; for (int i = 0; i < 8; ++i) r += (wchar_t)sha[i]; }
    return r;
}
// 사용자 규칙 (TextTidy_rules.txt)
static std::vector<std::pair<U32, U32>> g_ruleReplace;
static std::vector<U32> g_ruleDelete;
static std::vector<std::pair<wstring, wstring>> g_ruleRegex;  // 정규식 바꾸기
static std::vector<wstring> g_ruleRegexDel;                   // 정규식 줄 지우기
static wstring g_ruleErrors;                                  // 잘못 쓴 정규식 (목록 저장 때 알려 줌)
static wstring g_rulesPath;
static HFONT g_readFont;  // 읽기 모드 글꼴
static HFONT g_uiFont, g_edFont, g_titleFont, g_cardFont, g_sectFont, g_smallFont, g_dropFont, g_btnFont, g_btnBold, g_aboutTitle;
static wstring g_statusMsg, g_metaSrc, g_metaDst, g_sizeText;  // g_sizeText: 연 파일의 크기 (정리·읽기 칸 머리에 표시)
static wstring SizeText(long long b);  // 파일 크기 글 (예: 68 KB, 3.2 MB)
static std::vector<wstring> g_chips;
static int g_dpi = 96;
static U32 g_text;
static wstring g_path;
static int g_enc = E_UTF8;
static bool g_loading = false, g_dstDirty = false, g_syncing = false, g_srcPending = false;
// 읽기 모드의 수정 모드 (v2.5.6): 켜져 있는 동안만 결과 칸 잠금을 풂.
// g_editPending: 결과 칸 글을 고친 뒤(읽기 모드 수정·정리 모드에서 직접 고침·바꾸기) 아직 정리 결과(g_out)와
// 원본↔결과 위치 표에 옮기지 않음. EditCommit이 옮김 (v2.5.7: 글 크기와 상관없이, 위치 표도 함께)
static bool g_readEdit = false, g_editPending = false;
// g_srcEdited: 원본(g_text)이 연 파일과 달라짐 — 읽기 모드에서 고친 내용을 원본에도 넣었거나(v2.5.7) 원본 칸을 직접 고침.
//              파일에는 [저장]할 때만 쓰고, 저장하지 않고 닫으면 묻는다 (원본 파일은 언제나 그대로)
// g_resultOnly: 정리 모드 결과 칸에서 직접 고친 것처럼 결과에만 있고 원본에는 없는 고친 내용 (다시 정리하면 없어짐)
static bool g_srcEdited = false, g_resultOnly = false;
// [붙여넣기]·[지우기] 바로 뒤 Ctrl+Z로 되돌릴 앞 글 (DocUndoRestore)
struct DocUndo { bool armed = false; wstring path; std::vector<wstring> files; U32 text; int enc = 0; };
static DocUndo g_docUndo;
// 찾기·바꾸기 검색 캐시는 결과 글이 실제로 달라졌을 때만 새로 만든다.
static unsigned long long g_rpTextSerial = 0;
static U32 g_out;                    // 현재 결과(엔진 출력)
static std::vector<int> g_outToSrc;  // 결과 글자 -> 원본 글자 위치
static std::vector<int> g_srcToOut;  // 원본 글자 -> 결과 글자 위치
static wstring g_ini;

static int S(int v) { return MulDiv(v, g_dpi, 96); }

// ---------------------------------------------------------------------------
// 측정판 (빌드할 때 -DMEASURE를 줄 때만 들어감. 배포판에는 아무것도 들어가지 않음)
// 파일 열기·모드 전환 때 단계마다 걸린 시간을 재서 창으로 보여 주고, 실행 파일 옆 기록 파일에 덧붙임
#define WM_APP_MEAS (WM_APP + 40)
#ifdef MEASURE
namespace meas {
static bool on = false;          // 재는 중
static LARGE_INTEGER qf, t0, tl;
static wstring title;
static std::vector<std::pair<wstring, double>> steps;
static std::vector<wstring> notes;
static wstring logPath;
static double Ms(const LARGE_INTEGER& a, const LARGE_INTEGER& b) { return (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)qf.QuadPart; }
static void Begin(const wstring& t) {
    on = true;
    title = t;
    steps.clear();
    notes.clear();
    QueryPerformanceFrequency(&qf);
    QueryPerformanceCounter(&t0);
    tl = t0;
}
static void Mark(const wstring& name) {  // 앞 표시부터 지금까지를 이 단계의 시간으로
    if (!on) return;
    LARGE_INTEGER n; QueryPerformanceCounter(&n);
    steps.push_back({name, Ms(tl, n)});
    tl = n;
}
static void Note(const wstring& s) { if (on) notes.push_back(s); }
static wstring Num(long long v) {  // 1,234,567
    wstring s = std::to_wstring(v < 0 ? -v : v), r;
    for (size_t i = 0; i < s.size(); ++i) { if (i && (s.size() - i) % 3 == 0) r += L','; r += s[i]; }
    return v < 0 ? L"-" + r : r;
}
static void Finish();
static void Tick();
static void LogLine(const wstring& s);
static bool mon = false;                  // 첫 화면 뒤 지켜보는 중
static LARGE_INTEGER monStart, monLast, monChange;
static double maxGap = 0;
static int lastMax = -1;
static long long firstFlipMs = -1;        // 열고 나서 첫 쪽 넘김
static bool flipPending = false;
}  // namespace meas
#define MEAS_BEGIN(t) meas::Begin(t)
#define MEAS_MARK(n) meas::Mark(n)
#define MEAS_NOTE(s) meas::Note(s)
#define MEAS_ON() meas::on
#else
#define MEAS_BEGIN(t) ((void)0)
#define MEAS_MARK(n) ((void)0)
#define MEAS_NOTE(s) ((void)0)
#define MEAS_ON() false
#endif

// ---------------------------------------------------------------------------
// 읽기 모드 · 보기 설정 (글꼴, 크기, 색, 줄 간격, 여백)
static bool g_reading = false;                 // 읽기 모드: 결과 창만 크게
static HWND g_btnToc, g_btnFind, g_btnMark, g_btnFull;          // 읽기 칸 머리: 목차·찾기·책갈피·전체 화면
static HWND g_btnEdit = nullptr;                                  // 읽기 모드: 수정 모드 켜기·끄기
static HWND g_btnTts, g_btnTtsSet;                              // 소리 내어 읽기 · 그 옆의 빠르기·목소리(▾) (도구줄, 전체 화면은 칸 머리)
static int g_ttsOn = 0;                                         // 소리 내어 읽기: 0 꺼짐, 1 읽는 중, 2 잠시 멈춤, 3 준비 중
static int g_ttsDl = -1;                                        // 음성 파일 내려받는 중 % (-1: 아님)
static int g_ttsSv = -1;                                        // 음성 파일로 저장하는 중 % (-1: 아님) (v2.12.0)
static HWND g_btnScroll, g_btnScrSet;                           // 자동 스크롤 · 그 옆의 빠르기 고르기(▾)
static HWND g_btnAuto, g_btnVIndent, g_chkChg;                  // 자동 넘김 · 들여쓰기(보기) · 바뀐 곳 표시(정리 모드 원본 칸 머리)
static int g_autoSec = 0;                                       // 자동 넘김 간격(초), 0 = 꺼짐
static int g_scrMs = 0;                                         // 자동 스크롤: 한 줄 올라가는 시간(1/1000초), 0 = 꺼짐 (자동 넘김과 함께 켜지지 않음)
static bool g_fullscreen = false;
static HWND g_btnRead, g_btnTidy, g_btnVReset, g_cbVFont, g_cbVSize, g_cbVColor, g_btnVFg, g_btnVBg, g_cbVLine, g_cbVMargin, g_btnVBold;
static wstring g_vFont = L"맑은 고딕";
static int g_vSize = 11, g_vColor = 0, g_vLine = 1, g_vMargin = 1;  // g_vLine: 0 좁게 1 보통 2 조금 넓게 3 넓게 4 아주 넓게
static bool g_vBold = false;                   // 읽기 모드 글자 굵게
static bool g_vIndent = false;                 // 읽기 모드 문단 첫머리 들여쓰기 (화면에만, 글은 그대로)
static COLORREF g_vfg = RGB(30, 30, 30), g_vbg = RGB(255, 255, 255);  // 사용자 지정 색
static COLORREF g_custCols[16];
static std::vector<wstring> g_fontNames;
static const int kSizes[] = {9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 22, 24, 28};
static const int kLineSp[] = {0, 30, 60, 100};  // 줄 간격 보통~아주 넓게: 줄 뒤에 더하는 여백 (글자 크기의 %)
static const int kNarrowPct = 90;              // 줄 간격 좁게: 한 줄 높이의 90%
static bool g_newDoc = true;                   // 새 글이면 결과 창을 처음부터 (아니면 보던 곳 유지)
static long g_wantIdx = -1, g_wantLen = 0;     // 다시 연 파일의 지난번 읽던 곳
static long g_pendingTop = -1;                 // 큰 글: 정리 모드(앞부분만)에서 못 간 읽던 곳 → 읽기 모드에서 감
static wstring g_posPath;                      // 결과 창에 보이는 글의 파일
static wstring g_restoreNote;                  // "지난번 읽던 곳으로 이동" 알림
static int g_readPct = -1;

static void SaveReadPos();
static unsigned long long g_lookGen = 0;       // 글 칸의 글·모양을 새로 넣을 때마다 (바뀐 곳 표시를 다시 칠할 때 씀)
static unsigned long long g_chgResGen = 0;     // 정리 결과(원본↔결과 위치 표)가 새로 나올 때마다
static void LoadWantPos(const wstring& path);
static int ReadPercent();
// 색 조합: 0 기본 1 아이보리 2 세피아 3 보호 녹색 4 종이 회색 5 연하늘 6 저녁(앰버) 7 어두운 화면 8 전자잉크 9 사용자 지정
// (v2.5.0에서 전자잉크가 사용자 지정 앞에 들어옴: ini의 vcolor3이 새 번호, vcolor2는 예전 판이 읽는 번호)
static const int kColorCustom = 9;
static void ViewColorsOf(int idx, COLORREF& fg, COLORREF& bg) {
    switch (idx) {
    case 1: fg = RGB(51, 51, 51);    bg = RGB(250, 246, 236); break;  // 아이보리
    case 2: fg = RGB(91, 70, 54);    bg = RGB(244, 236, 216); break;  // 세피아
    case 3: fg = RGB(34, 51, 34);    bg = RGB(199, 237, 204); break;  // 보호 녹색
    case 4: fg = RGB(51, 51, 51);    bg = RGB(236, 236, 236); break;  // 종이 회색
    case 5: fg = RGB(34, 48, 68);    bg = RGB(232, 240, 248); break;  // 연하늘
    case 6: fg = RGB(232, 196, 138); bg = RGB(36, 30, 22);    break;  // 저녁 (앰버)
    case 7: fg = RGB(204, 204, 204); bg = RGB(40, 42, 46);    break;  // 어두운 화면
    case 8: fg = RGB(38, 38, 36);    bg = RGB(228, 226, 219); break;  // 전자잉크 (전자책 단말기 같은 옅은 잿빛 종이 + 먹색 글자)
    case 9: fg = g_vfg; bg = g_vbg; break;                           // 사용자 지정
    default: fg = col::editText; bg = col::editBg; break;  // 기본: 화면 테마 색
    }
}
static void ViewColors(COLORREF& fg, COLORREF& bg) { ViewColorsOf(g_vColor, fg, bg); }
static HFONT MakeReadFont() {
    return CreateFontW(-MulDiv(g_vSize * 10, g_dpi, 720), 0, 0, 0, g_vBold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                       g_vFont.c_str());
}
static std::wstring RawRichText(HWND h, bool crlf);
static HFONT EditFontOf(HWND h);
// 글꼴에 들어 있는 글자 표 (BMP 65536자, 1비트씩). 알 수 없으면 모두 있다고 봄 (예전과 같이 동작)
static void BuildCoverage(HFONT f, std::vector<unsigned char>& cov) {
    cov.assign(8192, 0);
    bool ok = false;
    HDC dc = GetDC(nullptr);
    HGDIOBJ o = SelectObject(dc, f);
    DWORD sz = GetFontUnicodeRanges(dc, nullptr);
    if (sz) {
        std::vector<BYTE> buf(sz);
        GLYPHSET* gs = (GLYPHSET*)buf.data();
        gs->cbThis = sz;
        if (GetFontUnicodeRanges(dc, gs)) {
            ok = true;
            for (DWORD i = 0; i < gs->cRanges; ++i)
                for (unsigned c = gs->ranges[i].wcLow, e = c + gs->ranges[i].cGlyphs; c < e && c < 65536; ++c) cov[c >> 3] |= (unsigned char)(1 << (c & 7));
        }
    }
    SelectObject(dc, o);
    ReleaseDC(nullptr, dc);
    if (!ok) std::fill(cov.begin(), cov.end(), 0xFF);
}
// 두 글꼴(정리 칸·읽기 칸)까지 기억: 번갈아 물어도 다시 만들지 않음.
// 글꼴 핸들은 지운 뒤 다른 글꼴에 다시 쓰일 수 있으므로 글꼴 이름·굵기로 구별함
static const std::vector<unsigned char>& CoverageOf(HFONT f) {
    static wstring key[2];
    static std::vector<unsigned char> cov[2];
    static int next = 0;
    LOGFONTW lf = {};
    wstring k0;
    if (f && GetObjectW(f, sizeof(lf), &lf)) k0 = wstring(lf.lfFaceName) + L"|" + std::to_wstring(lf.lfWeight) + L"|" + std::to_wstring(lf.lfCharSet);
    if (!k0.empty())
        for (int i = 0; i < 2; ++i) if (key[i] == k0 && !cov[i].empty()) return cov[i];
    int k = next; next ^= 1;
    BuildCoverage(f, cov[k]);
    key[k] = k0;  // 알 수 없는 글꼴(빈 이름)은 다음에 다시 만듦
    return cov[k];
}
static bool HasGlyph(const std::vector<unsigned char>& cov, unsigned c) { return c < 65536 && (cov[c >> 3] & (1 << (c & 7))) != 0; }
// 따로 그릴 필요가 없는 글자: 제어 문자·공백·보이지 않는 서식 문자 (제로폭 등은 원래 글꼴에 그대로 둠)
static bool SkipForGlyph(unsigned c) {
    return c < 0x20 || c == 0x7F || c == 0x20 || c == 0xA0 || c == 0x3000 || c == 0x00AD || c == 0x034F || c == 0x061C || c == 0x180E ||
           (c >= 0x200B && c <= 0x200F) || (c >= 0x2028 && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || (c >= 0xFE00 && c <= 0xFE0F) ||
           c == 0xFEFF || (c >= 0xFFF9 && c <= 0xFFFB);
}
// 글에 이 글꼴에 없는 글자(예: 맑은 고딕에 없는 중국 간체자 别·让·妈)가 있는지
static bool FontLacksGlyphs(HFONT f, const std::wstring& s) {
    if (!f) return false;
    const auto& cov = CoverageOf(f);
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned c = s[i];
        if (SkipForGlyph(c)) continue;
        if (c >= 0xD800 && c <= 0xDBFF) return true;  // BMP 밖 글자(확장 한자·그림 문자 등)
        if (c >= 0xDC00 && c <= 0xDFFF) continue;
        if (!HasGlyph(cov, c)) return true;
    }
    return false;
}
// 없는 글자를 대신 그릴 글꼴 후보 (Windows 기본 글꼴). 설치되어 있고 그 글자가 있는 첫 글꼴을 씀
struct FbFont { const wchar_t* face; BYTE charset; };
static const FbFont kFallbackFonts[] = {
    {L"Microsoft YaHei", GB2312_CHARSET}, {L"SimSun", GB2312_CHARSET}, {L"Microsoft JhengHei", CHINESEBIG5_CHARSET}, {L"MingLiU", CHINESEBIG5_CHARSET},
    {L"Yu Gothic", SHIFTJIS_CHARSET}, {L"Meiryo", SHIFTJIS_CHARSET}, {L"MS Gothic", SHIFTJIS_CHARSET}, {L"Segoe UI Symbol", DEFAULT_CHARSET},
    {L"Segoe UI", DEFAULT_CHARSET}, {L"Nirmala UI", DEFAULT_CHARSET}, {L"Leelawadee UI", DEFAULT_CHARSET}, {L"Ebrima", DEFAULT_CHARSET},
    {L"Gadugi", DEFAULT_CHARSET}, {L"Segoe UI Historic", DEFAULT_CHARSET}, {L"Arial Unicode MS", DEFAULT_CHARSET},
};
static const int kFbCount = (int)(sizeof(kFallbackFonts) / sizeof(kFallbackFonts[0]));
static const std::vector<unsigned char>* FallbackCoverage(int i) {  // 설치 안 됐으면 nullptr
    static std::vector<std::vector<unsigned char>> covs(kFbCount);
    static std::vector<int> state(kFbCount, 0);  // 0 모름, 1 있음, 2 없음
    if (state[i] == 0) {
        HFONT f = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, kFallbackFonts[i].face);
        state[i] = 2;
        if (f) {
            HDC dc = GetDC(nullptr);
            HGDIOBJ o = SelectObject(dc, f);
            wchar_t got[LF_FACESIZE] = {};
            GetTextFaceW(dc, LF_FACESIZE, got);
            SelectObject(dc, o);
            ReleaseDC(nullptr, dc);
            if (lstrcmpiW(got, kFallbackFonts[i].face) == 0) { BuildCoverage(f, covs[i]); state[i] = 1; }
            DeleteObject(f);
        }
    }
    return state[i] == 1 ? &covs[i] : nullptr;
}
static int InstalledFace(const wchar_t* face) {  // BMP 밖 글자용: 설치 여부만
    for (int i = 0; i < kFbCount; ++i) if (lstrcmpiW(kFallbackFonts[i].face, face) == 0) return FallbackCoverage(i) ? i : -1;
    return -1;
}
// 글 칸의 문서 개체(TOM)로 선택(커서)을 옮기지 않고 글꼴을 바꾸거나 글자를 넣음.
// 선택을 옮기면 글 칸이 그 자리까지 줄 나눔을 다 해서, 큰 글의 뒤쪽은 한 번에 수십 초가 걸릴 수 있음
static bool FaceAtNoSel(HWND h, long pos, std::wstring& face);
static ITextDocument* TomDocOf(HWND h) {  // 부르는 쪽이 Release
    IUnknown* ole = nullptr;
    if (!SendMessageW(h, EM_GETOLEINTERFACE, 0, (LPARAM)&ole) || !ole) return nullptr;
    static const GUID kIidTextDocument = {0x8CC497C0, 0xA1DF, 0x11CE, {0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D}};  // ITextDocument
    ITextDocument* doc = nullptr;
    HRESULT hr = ole->QueryInterface(kIidTextDocument, (void**)&doc);
    ole->Release();
    return SUCCEEDED(hr) ? doc : nullptr;
}
static BSTR TomStr(const wchar_t* s, size_t n) {
    typedef BSTR(WINAPI * SysAllocLenFn)(const OLECHAR*, UINT);
    static SysAllocLenFn fn = (SysAllocLenFn)(void*)GetProcAddress(LoadLibraryW(L"oleaut32.dll"), "SysAllocStringLen");  // Windows 기본 DLL (실행 때 불러옴)
    return fn ? fn(s, (UINT)n) : nullptr;
}
static void TomFree(BSTR b) {
    typedef void(WINAPI * SysFreeFn)(BSTR);
    static SysFreeFn fn = (SysFreeFn)(void*)GetProcAddress(LoadLibraryW(L"oleaut32.dll"), "SysFreeString");
    if (fn && b) fn(b);
}
// 읽기 전용 칸도 잠깐 풀어서 고침 (끝나면 원래대로)
struct RoUnlock {
    HWND h; bool ro;
    explicit RoUnlock(HWND w) : h(w), ro((GetWindowLongW(w, GWL_STYLE) & ES_READONLY) != 0) { if (ro) SendMessageW(h, EM_SETREADONLY, FALSE, 0); }
    ~RoUnlock() { if (ro) SendMessageW(h, EM_SETREADONLY, TRUE, 0); }
};
static bool TomSetFace(ITextDocument* doc, long a, long b, const wchar_t* face) {
    if (!doc) return false;
    ITextRange* r = nullptr;
    if (FAILED(doc->Range(a, b, &r)) || !r) return false;
    bool ok = false;
    ITextFont* f = nullptr;
    if (SUCCEEDED(r->GetFont(&f)) && f) {
        BSTR nm = TomStr(face, wcslen(face));
        if (nm) { ok = SUCCEEDED(f->SetName(nm)); TomFree(nm); }
        f->Release();
    }
    r->Release();
    return ok;
}
static bool TomInsert(ITextDocument* doc, long pos, const std::wstring& s) {
    if (!doc) return false;
    ITextRange* r = nullptr;
    if (FAILED(doc->Range(pos, pos, &r)) || !r) return false;
    BSTR t = TomStr(s.c_str(), s.size());
    bool ok = t && SUCCEEDED(r->SetText(t));
    TomFree(t);
    r->Release();
    return ok;
}
// 이보다 긴 글은 글꼴 지정을 되돌리거나 자동 글꼴로 다시 넣지 않음: 글 전체를 다시 다루는 일이 수십 초씩 걸려 창이 멈출 수 있음.
// (그럴 때는 이미 들어간 일반 글을 그대로 둠. 드물게 몇 글자가 네모로 보일 수 있지만 멈추지 않음)
static const long kHugeRich = 600000;
// 글꼴에 없는 글자에만 그 글자가 있는 글꼴을 직접 지정 (글자는 그대로, 화면 표시만).
// 제로폭 같은 보이지 않는 문자와 한글은 원래 글꼴에 그대로 남겨, Windows 자동 글꼴 바꿈이 앞뒤 글자를 보고 잘못 고르는 일을 막음.
// 글 칸이 부분 글꼴 지정을 받지 않으면(다른 글자 글꼴까지 바뀌면) 되돌리고 false
static bool ApplyGlyphFallback(HWND h) {
    HFONT bf = EditFontOf(h);
    if (!bf) return false;
    LOGFONTW lf = {};
    GetObjectW(bf, sizeof(lf), &lf);
    const auto& base = CoverageOf(bf);
    std::wstring t = RawRichText(h, false);  // 글 칸 안의 위치와 1:1 (줄바꿈은 CR 한 글자)
    struct Run { LONG a, b; int font; };
    std::vector<Run> runs;
    long probe = -1;  // 원래 글꼴로 남아야 하는 글자 하나 (확인용)
    for (size_t i = 0; i < t.size(); ++i) {
        unsigned c = t[i];
        int font = -1;
        size_t len = 1;
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < t.size()) {  // BMP 밖: 확장 한자 / 그림 문자
            len = 2;
            if (c >= 0xD840 && c <= 0xD87F) font = InstalledFace(L"SimSun");
            if (c >= 0xD83C && c <= 0xD83E) font = InstalledFace(L"Segoe UI Symbol");
        } else if (SkipForGlyph(c) || HasGlyph(base, c)) {
            if (probe < 0 && !SkipForGlyph(c)) probe = (long)i;
            continue;
        } else {
            for (int k = 0; k < kFbCount; ++k) {
                const auto* cv = FallbackCoverage(k);
                if (cv && HasGlyph(*cv, c)) { font = k; break; }
            }
        }
        if (font >= 0) {
            if (!runs.empty() && runs.back().b == (LONG)i && runs.back().font == font) runs.back().b = (LONG)(i + len);
            else runs.push_back({(LONG)i, (LONG)(i + len), font});
        }
        i += len - 1;
    }
    if (runs.empty()) return true;
    const bool huge = (long)t.size() > kHugeRich;
    // 열리는 파일의 크기·PC 속도를 미리 알 수 없으므로 개수가 아니라 실제 걸리는 시간으로 정함:
    // 처음 64개를 지정한 속도로 전체 시간을 어림해 1.5초를 넘을 것 같으면, 또는 실제로 2초를 넘으면 되돌리고 자동 글꼴 바꿈에 맡김
    // (첫 묶음은 대신 그릴 글꼴을 처음 불러오는 시간이 섞이므로 그다음부터 잼)
    LARGE_INTEGER qf, q0;
    QueryPerformanceFrequency(&qf);
    QueryPerformanceCounter(&q0);
    auto elapsedMs = [&]() { LARGE_INTEGER q; QueryPerformanceCounter(&q); return (double)(q.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart; };
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE | CFM_CHARSET;
    auto revertAll = [&]() {  // 실패: 글 전체를 원래 글꼴로 (큰 글은 하지 않음 — 부르는 쪽이 그대로 두거나 새 칸으로 바꿈)
        if (huge) return;
        lstrcpynW(cf.szFaceName, lf.lfFaceName, LF_FACESIZE);
        cf.bCharSet = lf.lfCharSet;
        SendMessageW(h, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    };
    ITextDocument* doc = TomDocOf(h);  // 선택 없이 지정 (글 뒤쪽 묶음도 바로)
    struct DocRel { ITextDocument* d; ~DocRel() { if (d) d->Release(); } } docRel{doc};
    RoUnlock unlock(h);
    MEAS_NOTE(doc ? L"   └ 하나씩 지정: 선택 없이(문서 개체)" : L"   └ 하나씩 지정: 문서 개체 없음 → 선택해서");
    for (size_t r = 0; r < runs.size(); ++r) {
        lstrcpynW(cf.szFaceName, kFallbackFonts[runs[r].font].face, LF_FACESIZE);
        cf.bCharSet = kFallbackFonts[runs[r].font].charset;
        if (!TomSetFace(doc, runs[r].a, runs[r].b, kFallbackFonts[runs[r].font].face)) {
            // 선택해서 지정: 글 뒤쪽을 선택하면 그 자리까지 줄 나눔을 다 하느라 멈출 수 있으므로, 앞쪽(20만 자 안)만
            if (runs[r].a > 200000) { revertAll(); return false; }
            CHARRANGE cr = {runs[r].a, runs[r].b};
            SendMessageW(h, EM_EXSETSEL, 0, (LPARAM)&cr);
            SendMessageW(h, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
        }
        // (큰 글은 뒤쪽 묶음 하나가 몇 초씩 걸릴 수 있어 2초 넘음은 묶음마다 확인)
        if ((r == 64 && elapsedMs() / 64.0 * (double)(runs.size() - 1) > 1500.0) || (r > 0 && elapsedMs() > 2000.0)) {
            revertAll();  // 너무 오래 걸림: 되돌림
            return false;
        }
        if (r == 0) {  // 첫 지정 뒤 확인: 대상 글자는 바뀌고, 다른 글자는 그대로여야 함 (아니면 이 글 칸은 부분 지정을 못 함)
            auto faceAt = [&](LONG pos) {
                std::wstring nf;
                if (FaceAtNoSel(h, pos, nf)) return nf;  // 선택 없이 (글 뒤쪽이어도 바로)
                CHARRANGE pr = {pos, pos + 1};
                SendMessageW(h, EM_EXSETSEL, 0, (LPARAM)&pr);
                CHARFORMAT2W chk = {};
                chk.cbSize = sizeof(chk);
                SendMessageW(h, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&chk);
                return std::wstring(chk.szFaceName);
            };
            bool runOk = lstrcmpiW(faceAt(runs[0].a).c_str(), kFallbackFonts[runs[0].font].face) == 0;
            bool restOk = probe < 0 || lstrcmpiW(faceAt(probe).c_str(), kFallbackFonts[runs[0].font].face) != 0;
            if (!runOk || !restOk) { revertAll(); return false; }  // 되돌림
            QueryPerformanceCounter(&q0);  // 시간은 여기서부터 잼
        }
    }
    return true;
}
static bool IsRichMode(HWND h) { return (SendMessageW(h, EM_GETTEXTMODE, 0, 0) & TM_RICHTEXT) != 0; }
// 서식 텍스트 방식의 글 칸에서 글을 치거나 붙여 넣을 때: 커서 앞이 대신 그린 글자여도 원래 글꼴로 들어가게
static void UseBaseFontAtCaret(HWND h) {
    HFONT bf = EditFontOf(h);
    if (!bf || !IsRichMode(h) || (GetWindowLongW(h, GWL_STYLE) & ES_READONLY)) return;  // 고칠 수 없는 칸(읽기 모드)은 손대지 않음
    LOGFONTW lf = {};
    GetObjectW(bf, sizeof(lf), &lf);
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE | CFM_CHARSET;
    lstrcpynW(cf.szFaceName, lf.lfFaceName, LF_FACESIZE);
    cf.bCharSet = lf.lfCharSet;
    SendMessageW(h, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}
static void SetAutoFont(HWND h, bool on) {
    LRESULT lo = SendMessageW(h, EM_GETLANGOPTIONS, 0, 0);
    LRESULT want = (lo & ~(IMF_AUTOFONT | IMF_AUTOFONTSIZEADJUST | IMF_DUALFONT)) | (on ? IMF_AUTOFONT : 0);
    if (want != lo) SendMessageW(h, EM_SETLANGOPTIONS, 0, want);
}
static long RichLen(HWND h) {
    GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200};
    return (long)SendMessageW(h, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
}
static long TopChar(HWND h) {
    long line = (long)SendMessageW(h, EM_GETFIRSTVISIBLELINE, 0, 0);
    long c = (long)SendMessageW(h, EM_LINEINDEX, line, 0);
    return c < 0 ? 0 : c;
}
// 글자 c가 있는 줄이 맨 위에 오도록
// RichEdit의 스크롤 위치 값은 16비트(65535px)까지라, 글이 그보다 길면 줄 단위로 옮김
static void ScrollToChar(HWND h, long c) {
    long len = RichLen(h);
    if (c > len) c = len;
    if (c < 0) c = 0;
    long line = (long)SendMessageW(h, EM_EXLINEFROMCHAR, 0, c);
    long ls = (long)SendMessageW(h, EM_LINEINDEX, line, 0);
    if (ls < 0) ls = 0;
    SCROLLINFO si = {sizeof(si), SIF_RANGE};
    if (GetScrollInfo(h, SB_VERT, &si) && si.nMax < 60000) {  // 짧은 글: 픽셀 단위로 정확히
        RECT fr; SendMessageW(h, EM_GETRECT, 0, (LPARAM)&fr);
        POINTL pt = {}; SendMessageW(h, EM_POSFROMCHAR, (WPARAM)&pt, ls);
        POINT cur = {}; SendMessageW(h, EM_GETSCROLLPOS, 0, (LPARAM)&cur);
        POINT np = {0, cur.y + (pt.y - fr.top)};
        if (np.y < 0) np.y = 0;
        if (np.y != cur.y) SendMessageW(h, EM_SETSCROLLPOS, 0, (LPARAM)&np);
        return;
    }
    for (int it = 0; it < 40; ++it) {  // 긴 글: 줄 단위
        long first = (long)SendMessageW(h, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (first == line) break;
        SendMessageW(h, EM_LINESCROLL, 0, line - first);
        if ((long)SendMessageW(h, EM_GETFIRSTVISIBLELINE, 0, 0) == first) break;  // 더 갈 수 없음
    }
}
// 정리 모드의 줄 높이(twips): 글꼴 본래 높이로 고정해 원본 칸과 결과 칸이 똑같은 줄 간격이 되게 함
// (줄 안에 기본 글꼴에 없는 글자·보이지 않는 서식 문자가 있으면 Windows가 다른 글꼴을 빌려 그 줄만 높아지는 것을 막음)
static LONG EditLineTwips(HWND h, HFONT f) {
    if (!f) return 0;
    HDC dc = GetDC(h);
    HGDIOBJ old = SelectObject(dc, f);
    TEXTMETRICW tm = {};
    BOOL ok = GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(h, dc);
    if (!ok || tm.tmHeight <= 0) return 0;
    return MulDiv(tm.tmHeight, 1440, g_dpi);
}
// 글자색·바탕색·줄 간격 (보던 위치와 선택은 그대로)
// 정리 모드는 늘 기본 모양(흰 바탕), 보기 설정은 읽기 모드의 결과 창에만
static void ApplyEditLook(HWND h) {
    if (!h) return;
    COLORREF fg, bg;
    bool view = g_reading && h == g_dst;
    if (view) ViewColors(fg, bg);
    else { fg = col::editText; bg = col::editBg; }
    bool ol = g_loading, os = g_syncing;
    g_loading = true; g_syncing = true;  // 바뀜·선택 알림 무시
    long top = TopChar(h);
    CHARRANGE cr; SendMessageW(h, EM_EXGETSEL, 0, (LPARAM)&cr);
    SendMessageW(h, WM_SETREDRAW, FALSE, 0);
    SendMessageW(h, EM_SETBKGNDCOLOR, 0, bg);
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = fg;
    SendMessageW(h, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    SendMessageW(h, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
    PARAFORMAT2 pf = {};
    pf.cbSize = sizeof(pf);
    pf.dwMask = PFM_SPACEAFTER | PFM_LINESPACING | PFM_STARTINDENT | PFM_OFFSET;  // 줄(문단) 뒤 여백: 글자 크기에 비례
    int vl = (g_vLine >= 0 && g_vLine <= 4) ? g_vLine : 1;
    int lsp = (view && vl >= 1) ? kLineSp[vl - 1] : 0;  // 줄 간격은 읽기 모드에서만
    bool narrow = view && vl == 0;                     // 좁게: 줄 높이를 글꼴 높이의 90%로 고정
    pf.dySpaceAfter = g_vSize * 20 * lsp / 100;  // twips
    // 줄 높이를 글꼴 높이로 고정 (원본·결과 칸이 같은 간격). 읽기 모드도 같은 높이가 기준:
    // 보통 = 정리 모드와 같음, 좁게 = 그 90%, 조금 넓게부터 = 보통 + 줄 뒤 여백
    // (고정하지 않으면 Windows 기본 한 줄 간격이 정리 모드보다 넓고, 다른 글꼴 글자가 낀 줄만 더 높아짐)
    LONG baseLine = EditLineTwips(h, EditFontOf(h));
    LONG fixedLine = (view && narrow) ? baseLine * kNarrowPct / 100 : baseLine;
    pf.bLineSpacingRule = fixedLine > 0 ? 4 : 0;  // 4: 정확히 dyLineSpacing
    pf.dyLineSpacing = fixedLine;
    // 문단 첫머리 들여쓰기 (읽기 모드 보기 설정): 첫 줄만 한 글자 폭만큼, 이어지는 줄은 제자리. 글에는 공백을 넣지 않음
    LONG ind = (view && g_vIndent) ? (LONG)g_vSize * 20 : 0;  // 글자 크기(pt) × 20 = 한 글자 폭(twips)
    pf.dxStartIndent = ind;
    pf.dxOffset = -ind;
    static LONG lastSp[2] = {0, 0}, lastLs[2] = {-1, -1}, lastInd[2] = {0, 0};  // 창마다 마지막으로 준 값 (바뀔 때만 전체에 적용: 큰 글에서 빠르게)
    LONG& last = lastSp[h == g_dst ? 1 : 0];
    LONG& lastL = lastLs[h == g_dst ? 1 : 0];
    LONG& lastI = lastInd[h == g_dst ? 1 : 0];
    if (pf.dySpaceAfter != last || fixedLine != lastL || ind != lastI || RichLen(h) == 0) {  // 바뀌었을 때만 (빈 글에서는 늘 정해 둠)
        SendMessageW(h, EM_SETSEL, 0, -1);
        SendMessageW(h, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
        SendMessageW(h, EM_EXSETSEL, 0, (LPARAM)&cr);
        last = pf.dySpaceAfter;
        lastL = fixedLine;
        lastI = ind;
    }
    ++g_lookGen;  // 바뀐 곳 표시: 글 칸 모양을 새로 정하면 다시 칠함
    ScrollToChar(h, top);
    SendMessageW(h, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(h, nullptr, TRUE);
    g_loading = ol; g_syncing = os;
}

static const wchar_t kFilter[] =  // 저장
    L"텍스트 파일 (*.txt;*.cap;*.text;*.log;*.asc;*.nfo;*.md;*.ini)\0*.txt;*.cap;*.text;*.log;*.asc;*.nfo;*.md;*.ini\0"
    L"모든 파일 (*.*)\0*.*\0";
static const wchar_t kOpenFilter[] =  // 열기
    L"텍스트·EPUB 파일 (*.txt;*.cap;*.text;*.log;*.asc;*.nfo;*.md;*.ini;*.epub)\0*.txt;*.cap;*.text;*.log;*.asc;*.nfo;*.md;*.ini;*.epub\0"
    L"텍스트 파일 (*.txt;*.cap;*.text;*.log;*.asc;*.nfo;*.md;*.ini)\0*.txt;*.cap;*.text;*.log;*.asc;*.nfo;*.md;*.ini\0"
    L"EPUB 전자책 (*.epub)\0*.epub\0"
    L"모든 파일 (*.*)\0*.*\0";

// ---------------------------------------------------------------------------
// 문자 변환
static U32 Utf8ToU32(const unsigned char* p, size_t n) {
    U32 r; r.reserve(n);
    size_t i = 0;
    while (i < n) {
        unsigned c = p[i];
        int len; char32_t cp;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; len = 2; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; len = 3; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; len = 4; }
        else { r += 0xFFFD; ++i; continue; }
        if (i + len > n) { r += 0xFFFD; break; }
        bool bad = false;
        for (int k = 1; k < len; ++k) { if ((p[i + k] & 0xC0) != 0x80) { bad = true; break; } cp = (cp << 6) | (p[i + k] & 0x3F); }
        if (bad) { r += 0xFFFD; ++i; continue; }
        r += cp; i += len;
    }
    return r;
}
// UTF-8로 올바른 멀티바이트 글자 수와 잘못된 바이트 수
static void Utf8Stats(const unsigned char* p, size_t n, size_t& goodMulti, size_t& bad) {
    goodMulti = bad = 0;
    size_t i = 0;
    while (i < n) {
        unsigned c = p[i];
        int len;
        if (c < 0x80) { ++i; continue; }
        else if (c >= 0xC2 && c <= 0xDF) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if (c >= 0xF0 && c <= 0xF4) len = 4;
        else { bad++; ++i; continue; }
        if (i + len > n) { if (n - i >= 4 || i == 0) bad++; break; }  // 파일 끝에서 잘린 글자는 봐줌
        bool ok = true;
        for (int k = 1; k < len; ++k) if ((p[i + k] & 0xC0) != 0x80) { ok = false; break; }
        if (ok && len == 3) {
            unsigned c1 = p[i + 1];
            if ((c == 0xE0 && c1 < 0xA0) || (c == 0xED && c1 >= 0xA0)) ok = false;
        }
        if (!ok) { bad++; ++i; continue; }
        goodMulti++;
        i += len;
    }
}
// BOM 없는 UTF-16 판별: 0 아님, 1 LE, 2 BE
// (1) 영문·숫자가 섞인 글: 한쪽 바이트에만 0이 많이 나옴
// (2) 한글만 있는 글: 윗바이트가 한글 영역(AC~D7)이고 아랫바이트는 0x80 미만도 고르게 나옴
//     (CP949 한글은 두 바이트 모두 0x81 이상이라 섞일 일이 없음)
static int SniffUtf16(const unsigned char* u, size_t n) {
    if (n < 4) return 0;
    size_t pairs = n / 2 < 8192 ? n / 2 : 8192, zo = 0, ze = 0;
    for (size_t i = 0; i < pairs; ++i) { if (u[2 * i + 1] == 0) zo++; if (u[2 * i] == 0) ze++; }
    if (zo > pairs * 3 / 10 && ze < pairs / 20) return 1;
    if (ze > pairs * 3 / 10 && zo < pairs / 20) return 2;
    if (n % 2 != 0 || pairs < 4) return 0;
    for (int be = 0; be < 2; ++be) {
        size_t hang = 0, lowSmall = 0, other = 0;
        for (size_t i = 0; i < pairs; ++i) {
            unsigned hi = be ? u[2 * i] : u[2 * i + 1], lo = be ? u[2 * i + 1] : u[2 * i];
            if (hi >= 0xAC && hi <= 0xD7) { hang++; if (lo < 0x80) lowSmall++; }
            else if (hi == 0x00 || hi == 0x20 || hi == 0x30 || hi == 0x31 || hi == 0xFF) {}
            else other++;
        }
        if (hang >= pairs / 2 && other <= pairs / 20 && lowSmall * 5 >= hang) return be ? 2 : 1;
    }
    // (3) 중국어·일본어만 있는 글: 윗바이트가 한자(4E~9F)·가나와 문장부호(30)·전각(FF)·“…”(20)·줄바꿈(00)뿐이고,
    //     한자 글자의 아랫바이트는 0x80 이상도 고르게 나옴 (영문 글은 아랫바이트가 모두 0x80 미만이라 걸러짐;
    //     GBK·Shift-JIS·UTF-8 글은 윗바이트 자리에 다른 값이 많이 나와 걸러짐)
    for (int be = 0; be < 2; ++be) {
        size_t cjk = 0, lowBig = 0, other = 0;
        for (size_t i = 0; i < pairs; ++i) {
            unsigned hi = be ? u[2 * i] : u[2 * i + 1], lo = be ? u[2 * i + 1] : u[2 * i];
            if ((hi >= 0x4E && hi <= 0x9F) || hi == 0x30) { cjk++; if (lo >= 0x80) lowBig++; }
            else if (hi == 0x00 || hi == 0x20 || hi == 0xFF) {}
            else other++;
        }
        if (pairs >= 32 && cjk >= pairs / 2 && other <= pairs / 20 && lowBig * 4 >= cjk) return be ? 2 : 1;
    }
    return 0;
}

static U32 Utf16ToU32(const unsigned char* p, size_t n, bool be) {
    U32 r; r.reserve(n / 2);
    size_t cnt = n / 2;
    auto at = [&](size_t i) -> unsigned { return be ? (p[2 * i] << 8) | p[2 * i + 1] : p[2 * i] | (p[2 * i + 1] << 8); };
    for (size_t i = 0; i < cnt; ++i) {
        unsigned u = at(i);
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < cnt) {
            unsigned v = at(i + 1);
            if (v >= 0xDC00 && v <= 0xDFFF) { r += (char32_t)(0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00)); ++i; continue; }
        }
        r += (char32_t)u;
    }
    return r;
}
static U32 WToU32(const wchar_t* p, size_t n) {
    U32 r; r.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        unsigned u = (unsigned short)p[i];
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < n) {
            unsigned v = (unsigned short)p[i + 1];
            if (v >= 0xDC00 && v <= 0xDFFF) { r += (char32_t)(0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00)); ++i; continue; }
        }
        r += (char32_t)u;
    }
    return r;
}
static wstring U32ToW(const U32& s, bool crlf) {
    wstring r; r.reserve(s.size() + s.size() / 16);
    for (char32_t c : s) {
        if (c == '\n' && crlf) { r += L"\r\n"; continue; }
        if (c >= 0x10000) { c -= 0x10000; r += (wchar_t)(0xD800 + (c >> 10)); r += (wchar_t)(0xDC00 + (c & 0x3FF)); }
        else r += (wchar_t)c;
    }
    return r;
}

// 줄바꿈을 \n 하나로 통일 (CRLF를 그대로 두면 표시할 때 \r\r\n이 되어 줄이 붙어 보임)
static U32 NormalizeNL(const U32& s) {
    U32 r; r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        char32_t c = s[i];
        if (c == '\r') { r += U'\n'; if (i + 1 < s.size() && s[i + 1] == '\n') ++i; }
        else r += c;
    }
    return r;
}

static U32 DecodeAuto(const std::string& b, int& enc);
// force: 0 자동, 1 UTF-8, 2 CP949, 3 UTF-16, 4 Shift-JIS, 5 GBK, 6 Big5, 7 Windows-1252, 8 Johab,
//        9 Windows-1251, 10 KOI8-R, 11 Windows-1250, 12 1253, 13 1254, 14 1255, 15 1256, 16 1257, 17 1258, 18 874, 19 EUC-JP
static U32 Decode(const std::string& b, int& enc, int force = -1);
static int g_forceEnc = 0;
static U32 Decode(const std::string& b, int& enc, int force) {
    if (force < 0) force = g_forceEnc;
    const unsigned char* u = (const unsigned char*)b.data();
    size_t n = b.size();
    if (force == 1) {
        bool bom = n >= 3 && u[0] == 0xEF && u[1] == 0xBB && u[2] == 0xBF;
        enc = bom ? E_UTF8BOM : E_UTF8;
        return bom ? Utf8ToU32(u + 3, n - 3) : Utf8ToU32(u, n);
    }
    if (force == 2 || (force >= 4 && force <= 19)) {
        static const int fe[] = {0, 0, E_CP949, 0, E_SJIS, E_GBK, E_BIG5, E_W1252, E_JOHAB,
                                 E_W1251, E_KOI8R, E_W1250, E_W1253, E_W1254, E_W1255, E_W1256, E_W1257, E_W1258, E_W874, E_EUCJP};
        enc = fe[force];
        UINT cp = EncCp(enc);
        int len = MultiByteToWideChar(cp, 0, b.data(), (int)n, nullptr, 0);
        wstring w(len > 0 ? len : 0, 0);
        if (len > 0) MultiByteToWideChar(cp, 0, b.data(), (int)n, &w[0], len);
        return WToU32(w.data(), w.size());
    }
    if (force == 3) {
        bool be = n >= 2 && u[0] == 0xFE && u[1] == 0xFF;
        bool bom = n >= 2 && ((u[0] == 0xFF && u[1] == 0xFE) || be);
        enc = be ? E_UTF16BE : E_UTF16LE;
        return bom ? Utf16ToU32(u + 2, n - 2, be) : Utf16ToU32(u, n, false);
    }
    return DecodeAuto(b, enc);
}
// 한 바이트 코드 페이지로 읽은 글에서, 그 언어에서 자주 쓰는 글자의 비율 (아스키 제외)
static double SbCover(const std::string& b, size_t sn, UINT cp, const wchar_t* set, unsigned lo, unsigned hi, double* inRange,
                      unsigned xlo = 1, unsigned xhi = 0) {  // xlo~xhi: 이 범위의 글자도 자주 쓰는 글자로 셈
    int len = MultiByteToWideChar(cp, 0, b.data(), (int)sn, nullptr, 0);
    if (len <= 0) { if (inRange) *inRange = 0; return 0; }
    wstring w(len, 0);
    MultiByteToWideChar(cp, 0, b.data(), (int)sn, &w[0], len);
    CharLowerBuffW(&w[0], (DWORD)w.size());  // 대문자도 같은 글자로 셈
    size_t na = 0, hit = 0, rg = 0;
    for (wchar_t c : w) {
        unsigned v = (unsigned short)c;
        if (v < 0x80) continue;
        na++;
        if (wcschr(set, c) || (v >= xlo && v <= xhi)) hit++;
        if (v >= lo && v <= hi) rg++;
    }
    if (inRange) *inRange = na ? (double)rg / na : 0;
    return na ? (double)hit / na : 0;
}
// 키릴·그리스·히브리·아랍·태국 문자의 옛 인코딩: 읽은 글자 대부분이 그 문자이고 자주 쓰는 글자가 많으면 그것으로 봄 (-1 아님)
static int SingleByteScript(const std::string& b, size_t sn) {
    struct Cand { int enc; UINT cp; const wchar_t* set; unsigned lo, hi; double need; };
    static const Cand cs[] = {
        {E_W1251, 1251, L"оеаинтсрвлкмдпуі", 0x400, 0x4FF, 0.35},
        {E_KOI8R, 20866, L"оеаинтсрвлкмдпуі", 0x400, 0x4FF, 0.35},
        {E_W1253, 1253, L"αοετιηνσρκπυλμςάέίόή", 0x384, 0x3CE, 0.35},
        {E_W1255, 1255, L"יוהלארמבנתשע", 0x591, 0x5F4, 0.35},
        {E_W1256, 1256, L"الينمرتوبهعدفقسك", 0x600, 0x6FF, 0.35},
        {E_W874, 874, L"านอรกเม่ิงยัีดลสวทต้", 0xE00, 0xE7F, 0.40},
    };
    // 이 문자들로 쓴 글은 글자 대부분이 아스키가 아님 (라틴 문자 글의 악센트 글자가 그리스·키릴 글자로 읽히는 것을 걸러 냄)
    size_t hi = 0, al = 0;
    for (size_t i = 0; i < sn; ++i) { unsigned char c = (unsigned char)b[i]; if (c >= 0x80) hi++; else if ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') al++; }
    if (hi < al) return -1;
    int best = -1; double bc = 0;
    for (const Cand& c : cs) {
        double rg = 0, cv = SbCover(b, sn, c.cp, c.set, c.lo, c.hi, &rg);
        if (rg >= 0.85 && cv >= c.need && cv > bc) { bc = cv; best = c.enc; }
    }
    return best;
}
// 라틴 문자 글: 서유럽(1252)이 기본이고, 다른 코드 페이지가 그 언어 글자를 뚜렷이 더 많이 보여 줄 때만 바꿈
static int LatinFamily(const std::string& b, size_t sn) {
    static const wchar_t kCommon[] = L"–—…„“”‘’«»°·€";  // 어느 쪽으로 읽어도 같은 문장부호
    struct Cand { int enc; UINT cp; const wchar_t* set; };
    static const Cand cs[] = {
        {E_W1252, 1252, L"éèàçêâîôùëïüöäßñáíóúãìò¿¡ÉÈÀÇÊÂÎÔÙÜÖÄÑÁÍÓÚ"},  // õ û 는 헝가리어 ő ű 와 겹쳐 뺌
        {E_W1250, 1250, L"łąęśćżźńóčřšžěůýáíéťďňőűäöüôŁĄĘŚĆŻŹŃÓČŘŠŽĚŮÝÁÍÉŤĎŇŐŰ"},
        {E_W1254, 1254, L"çğıöşüâîûéàèêëïôùÇĞİÖŞÜÂÎÛÉ"},
        {E_W1257, 1257, L"ąčęėįšųūžāēīķļņõöüäĄČĘĖĮŠŲŪŽĀĒĪĶĻŅÕÖÜÄ"},
        {E_W1258, 1258, L"ăâêôơưđàáãèéìíòóõùúýĂÂÊÔƠƯĐ\x0300\x0301\x0303\x0309\x0323"},
    };
    // 라틴 문자 글은 글자 대부분이 아스키 영문자 (그렇지 않은 글은 예전처럼 서유럽으로)
    size_t hi = 0, al = 0;
    for (size_t i = 0; i < sn; ++i) { unsigned char c = (unsigned char)b[i]; if (c >= 0x80) hi++; else if ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') al++; }
    if (hi > al) return E_W1252;
    double base = -1; int best = E_W1252; double bc = 0;
    for (const Cand& c : cs) {
        wstring set = wstring(c.set) + kCommon;
        // 베트남어(1258)는 Windows가 성조 부호를 합친 글자(ạ ở …)로 돌려줌
        double cv = c.enc == E_W1258 ? SbCover(b, sn, c.cp, set.c_str(), 0, 0, nullptr, 0x1EA0, 0x1EF9)
                                     : SbCover(b, sn, c.cp, set.c_str(), 0, 0, nullptr);
        if (base < 0) { base = cv; bc = cv; continue; }
        if (cv > bc && cv >= base + 0.10) { bc = cv; best = c.enc; }
    }
    return best;
}
static U32 DecodeAuto(const std::string& b, int& enc) {
    const unsigned char* u = (const unsigned char*)b.data();
    size_t n = b.size();
    if (n >= 3 && u[0] == 0xEF && u[1] == 0xBB && u[2] == 0xBF) { enc = E_UTF8BOM; return Utf8ToU32(u + 3, n - 3); }
    if (n >= 2 && u[0] == 0xFF && u[1] == 0xFE) { enc = E_UTF16LE; return Utf16ToU32(u + 2, n - 2, false); }
    if (n >= 2 && u[0] == 0xFE && u[1] == 0xFF) { enc = E_UTF16BE; return Utf16ToU32(u + 2, n - 2, true); }
    int u16 = SniffUtf16(u, n);  // BOM 없는 UTF-16
    if (u16 == 1) { enc = E_UTF16LE; return Utf16ToU32(u, n, false); }
    if (u16 == 2) { enc = E_UTF16BE; return Utf16ToU32(u, n, true); }
    {
        // UTF-8: 완전히 올바르거나, 일부 바이트만 손상된 UTF-8이면 UTF-8로 읽음
        // (손상된 한두 곳 때문에 글 전체가 깨져 보이지 않게, 그 자리만 표시)
        size_t good, bad;
        Utf8Stats(u, n, good, bad);
        // 일정 바이트마다 잘린 글처럼 손상이 흩어져 있어도 올바른 UTF-8 글자가 압도적이면 UTF-8
        // (CP949·GBK·Big5 글은 우연히 맞는 두 바이트보다 깨지는 바이트가 훨씬 많아 여기 오지 않음)
        if (bad == 0 || (good >= 20 && bad * 200 <= good) || (good >= 50 && bad * 4 <= good)) { enc = E_UTF8; return Utf8ToU32(u, n); }
    }
    // 유니코드가 아닌 글: 앞부분(최대 512KB, 줄 끝에서 자름)으로 어느 코드 페이지인지 판별
    enc = E_CP949;
    {
        // 0x30 미만 바이트(공백·줄바꿈·문장부호)는 어느 인코딩에서도 두 바이트 글자의 둘째 바이트가 아니므로 거기서 자름
        auto safeCut = [&](size_t from, size_t want) {
            size_t e = want;
            while (e > from && u[e - 1] >= 0x30) --e;
            return e > from ? e : want;
        };
        size_t sn = n > 512 * 1024 ? safeCut(0, 512 * 1024) : n;
        // 조각(줄 또는 4KB)마다 엄격히 읽어 보고, 98% 이상이 올바르면 그 인코딩일 수 있다고 봄
        // (손상된 바이트 한두 개 때문에 글 전체를 다른 인코딩으로 보지 않게) · 점수는 너그럽게 읽은 글로 셈
        auto strict = [&](UINT cp, wstring& w) -> bool {
            size_t chunks = 0, bad = 0, i = 0;
            while (i < sn) {
                size_t e = i;
                while (e < sn && u[e] != '\n' && e - i < 4096) ++e;
                if (e < sn && u[e] != '\n') e = safeCut(i, e);
                if (e < sn) ++e;  // 줄바꿈이나 자른 바이트 포함
                if (e <= i) e = std::min(sn, i + 4096);
                bool hi = false;
                for (size_t k = i; k < e; ++k) if (u[k] >= 0x80) { hi = true; break; }
                if (hi) {
                    chunks++;
                    bool okc = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, b.data() + i, (int)(e - i), nullptr, 0) > 0;
                    if (!okc && e < sn &&  // 두 바이트 글자 한가운데서 잘렸으면 한 바이트 늘려 다시
                        MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, b.data() + i, (int)(e + 1 - i), nullptr, 0) > 0) {
                        okc = true;
                        ++e;
                    }
                    if (!okc) bad++;
                }
                i = e;
            }
            if (chunks && bad * 50 > chunks) return false;
            int len = MultiByteToWideChar(cp, 0, b.data(), (int)sn, nullptr, 0);
            if (len <= 0) return false;
            w.assign(len, 0);
            return MultiByteToWideChar(cp, 0, b.data(), (int)sn, &w[0], len) > 0;
        };
        // 그 언어에서 가장 자주 쓰는 글자의 비율: 잘못 읽으면 엉뚱한 글자가 나와 비율이 크게 떨어짐
        auto cover = [](const wstring& w, const wchar_t* set) {
            size_t hit = 0, na = 0;
            for (wchar_t c : w) { if ((unsigned short)c < 0x80) continue; na++; if (wcschr(set, c)) hit++; }
            return na ? (double)hit / na : 0.0;
        };
        auto range = [](const wstring& w, unsigned lo, unsigned hi) {
            size_t hit = 0, na = 0;
            for (wchar_t c : w) { unsigned v = (unsigned short)c; if (v < 0x80) continue; na++; if (v >= lo && v <= hi) hit++; }
            return na ? (double)hit / na : 0.0;
        };
        static const wchar_t kKo[] = L"이다는의에고을를가한하지서로으기도사대수리자어아나게그니인일해있시내었것들정면만보라거요말았주우소오전";
        static const wchar_t kZhS[] = L"的一是不了在人有我他这个们中来上大为和国地到以说时要就出会可也你对生能而子那得于着下自之年过发后作里用道行所然家种事成方多经么去法学如都同现当没动面起看定天分还进好小部其些主样理心她本前开但因只从想实";
        static const wchar_t kZhT[] = L"的一是不了在人有我他這個們中來上大為和國地到以說時要就出會可也你對生能而子那得於著下自之年過發後作裡用道行所然家種事成方多經麼去法學如都同現當沒動面起看定天分還進好小部其些主樣理心她本前開但因只從想實";
        wstring w;
        bool ok949 = strict(949, w);
        if (!ok949) {  // 손상이 많아도 한국어 글이면 CP949로 (예전처럼)
            int len = MultiByteToWideChar(949, 0, b.data(), (int)sn, nullptr, 0);
            w.assign(len > 0 ? len : 0, 0);
            if (len > 0) MultiByteToWideChar(949, 0, b.data(), (int)sn, &w[0], len);
        }
        double ko949 = cover(w, kKo);
        double koJohab = strict(1361, w) ? cover(w, kKo) : 0;
        wstring w932;
        bool ok932 = strict(932, w932);
        double ja = ok932 ? range(w932, 0x3041, 0x309F) : 0;           // 히라가나 비율
        // 중국어: 몇 줄에 그 코드 페이지에 없는 글자(기호·이모지·홍콩자 등)가 있어도 글 전체를 버리지 않음 —
        // 엄격히 읽히지 않으면 너그럽게 읽어 자주 쓰는 한자 비율이 뚜렷이 높을 때만 인정 (손상된 자리만 깨져 보임)
        auto zhCover = [&](UINT cp, const wchar_t* set) {
            wstring z;
            if (strict(cp, z)) return cover(z, set);
            if (cp == 936 && strict(54936, z)) return cover(z, set);  // GB18030 (GBK에 없는 글자를 4바이트로 담은 글)
            int len = MultiByteToWideChar(cp, 0, b.data(), (int)sn, nullptr, 0);
            if (len <= 0) return 0.0;
            z.assign(len, 0);
            MultiByteToWideChar(cp, 0, b.data(), (int)sn, &z[0], len);
            double c = cover(z, set);
            return c >= 0.15 ? c : 0.0;
        };
        double zs = zhCover(936, kZhS);
        double zt = zhCover(950, kZhT);
        // 일본어 EUC-JP: 바이트 구조가 EUC이고 히라가나(A4 A1~F3) 비율이 일본어 글만큼 높을 때
        auto eucJpKana = [&]() {
            // 한국어 EUC-KR의 A4 줄은 자모(ㅋ ㅠ 등)라 같은 자리에 오므로, 일본어에서 흔하고 한국어에서는 쓰지 않는
            // 뒤쪽 가나(ま~ん: A4DE~F3, 옛 자모 자리)가 여러 가지 나와야 일본어로 봄
            size_t dbl = 0, kana = 0, bad = 0, late = 0;
            bool lateSeen[32] = {};
            for (size_t i = 0; i < sn;) {
                unsigned c = u[i];
                if (c < 0x80) { ++i; continue; }
                if (c == 0x8E && i + 1 < sn && u[i + 1] >= 0xA1 && u[i + 1] <= 0xDF) { i += 2; continue; }  // 반각 가타카나
                if (c == 0x8F && i + 2 < sn && u[i + 1] >= 0xA1 && u[i + 2] >= 0xA1) { dbl++; i += 3; continue; }  // 보조 한자
                if (c >= 0xA1 && c <= 0xFE && i + 1 < sn && u[i + 1] >= 0xA1 && u[i + 1] <= 0xFE) {
                    dbl++;
                    if (c == 0xA4 && u[i + 1] <= 0xF3) {
                        kana++;
                        if (u[i + 1] >= 0xDE) { late++; lateSeen[u[i + 1] - 0xDE] = true; }
                    }
                    i += 2; continue;
                }
                bad++; ++i;
            }
            if (!dbl || bad * 50 > dbl) return 0.0;
            int kinds = 0;
            for (bool x : lateSeen) kinds += x;
            if (kinds < 5 || late * 5 < kana) return 0.0;
            return (double)kana / dbl;
        };
        double eucja = ja < 0.12 ? eucJpKana() : 0;
        if (ko949 >= 0.12 && ko949 >= koJohab) enc = E_CP949;           // 한국어
        else if (koJohab >= 0.12) enc = E_JOHAB;                         // 옛 한글 조합형
        else if (ja >= 0.12) enc = E_SJIS;                               // 일본어
        else if (eucja >= 0.12) enc = E_EUCJP;                           // 일본어 (EUC-JP)
        else if (zs >= 0.08 || zt >= 0.08) enc = zs >= zt ? E_GBK : E_BIG5;  // 중국어
        else if (int se = ko949 < 0.05 ? SingleByteScript(b, sn) : -1; se >= 0) enc = se;  // 키릴·그리스·히브리·아랍·태국
        else if (ok949) enc = E_CP949;
        else if (ok932 && range(w932, 0x4E00, 0x9FFF) >= 0.5) enc = E_SJIS;  // 가나 없이 한자만 있는 일본어
        else if (strict(1252, w)) enc = LatinFamily(b, sn);              // 서유럽(기본)·중동유럽·터키·발트·베트남
        else enc = E_CP949;
    }
    UINT cp = EncCp(enc);
    int len = MultiByteToWideChar(cp, 0, b.data(), (int)n, nullptr, 0);
    if (len <= 0 && cp == 54936) { cp = 936; len = MultiByteToWideChar(cp, 0, b.data(), (int)n, nullptr, 0); }
    if (len <= 0) { cp = CP_ACP; len = MultiByteToWideChar(cp, 0, b.data(), (int)n, nullptr, 0); }
    wstring w(len, 0);
    if (len > 0) MultiByteToWideChar(cp, 0, b.data(), (int)n, &w[0], len);
    return WToU32(w.data(), w.size());
}

static std::string Encode(const wstring& w, int enc, int* lossyCount) {
    std::string out;
    if (lossyCount) *lossyCount = 0;
    if (enc == E_UTF16LE || enc == E_UTF16BE) {
        out.reserve(w.size() * 2 + 2);
        if (enc == E_UTF16LE) { out += '\xFF'; out += '\xFE'; } else { out += '\xFE'; out += '\xFF'; }
        for (wchar_t c : w) {
            unsigned u = (unsigned short)c;
            if (enc == E_UTF16LE) { out += (char)(u & 0xFF); out += (char)(u >> 8); }
            else { out += (char)(u >> 8); out += (char)(u & 0xFF); }
        }
        return out;
    }
    if (EncCp(enc) == 54936) {  // GB18030은 모든 글자를 쓸 수 있음 (이 코드 페이지는 다른 옵션을 받지 않음)
        int len = WideCharToMultiByte(54936, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        out.resize(len > 0 ? len : 0);
        if (len > 0) WideCharToMultiByte(54936, 0, w.data(), (int)w.size(), &out[0], len, nullptr, nullptr);
        return out;
    }
    if (UINT cp = EncCp(enc)) {
        // 비슷한 글자로 몰래 바꾸지 않음 (ā→a 등): 표현할 수 없으면 '?'로 바꾸고 알림
        int len = WideCharToMultiByte(cp, WC_NO_BEST_FIT_CHARS, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        out.resize(len);
        BOOL used = FALSE;
        if (len > 0) WideCharToMultiByte(cp, WC_NO_BEST_FIT_CHARS, w.data(), (int)w.size(), &out[0], len, "?", &used);
        if (used && lossyCount) {
            // 되돌려 읽어 원문과 다른 글자 수를 셈 (한 글자씩 바꿔 보는 것보다 훨씬 빠름)
            int cnt = 0;
            int bl = MultiByteToWideChar(cp, 0, out.data(), (int)out.size(), nullptr, 0);
            wstring back(bl > 0 ? bl : 0, 0);
            if (bl > 0) MultiByteToWideChar(cp, 0, out.data(), (int)out.size(), &back[0], bl);
            if (back.size() == w.size()) {
                for (size_t i = 0; i < w.size(); ++i) if (back[i] != w[i]) cnt++;
            } else {
                for (wchar_t c : w) {
                    if (c < 0x80) continue;
                    char tmp[8]; BOOL u2 = FALSE;
                    WideCharToMultiByte(cp, WC_NO_BEST_FIT_CHARS, &c, 1, tmp, 8, "?", &u2);
                    if (u2) cnt++;
                }
            }
            *lossyCount = cnt ? cnt : 1;
        }
        return out;
    }
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (enc == E_UTF8BOM) out = "\xEF\xBB\xBF";
    size_t off = out.size();
    out.resize(off + len);
    if (len > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &out[off], len, nullptr, nullptr);
    return out;
}

static bool ReadAll(const wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart > 512LL * 1024 * 1024) { CloseHandle(h); return false; }
    out.resize((size_t)sz.QuadPart);
    size_t got = 0;
    while (got < out.size()) {
        DWORD rd = 0;
        DWORD want = (DWORD)((out.size() - got) > (1u << 30) ? (1u << 30) : (out.size() - got));
        if (!ReadFile(h, &out[got], want, &rd, nullptr) || rd == 0) break;
        got += rd;
    }
    CloseHandle(h);
    // v2.4.6: 읽다가 끊기면(네트워크 드라이브 등) 앞부분만 연 채 정리·저장하지 않게 실패로 알림
    if (got != out.size()) { out.clear(); return false; }
    return true;
}
static bool WriteHandle(HANDLE h, const std::string& data) {
    size_t done = 0;
    while (done < data.size()) {
        DWORD wr = 0;
        DWORD want = (DWORD)((data.size() - done) > (1u << 30) ? (1u << 30) : (data.size() - done));
        if (!WriteFile(h, data.data() + done, want, &wr, nullptr) || wr == 0) return false;
        done += wr;
    }
    return true;
}
// 저장 (v2.4.6): 같은 폴더의 임시 파일에 다 쓴 뒤 한 번에 바꿔치기 — 쓰는 도중 디스크가 가득 차거나
// USB가 빠져도 이미 있던 파일은 그대로 남음. 임시 파일을 만들 수 없는 폴더에서만 예전처럼 바로 씀.
static bool WriteAll(const wstring& path, const std::string& data) {
    const wstring tmp = path + L".저장중~";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        bool ok = WriteHandle(h, data) && FlushFileBuffers(h);
        CloseHandle(h);
        if (ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DeleteFileW(tmp.c_str());  // 쓰기 실패 또는 바꾸지 못함 (읽기 전용 파일 등): 기존 파일은 그대로
        return false;
    }
    h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = WriteHandle(h, data);
    CloseHandle(h);
    return ok;
}
// ---------------------------------------------------------------------------
// 열 수 있는 파일인지 미리 검사 (파일 전체를 읽기 전에 앞부분만 보고 판단)
static const long long kMaxOpenBytes = 100LL * 1024 * 1024;   // 여는 파일 최대 크기 (큰 파일은 앞부분만 화면에 보임)
static const long long kMaxBatchBytes = 100LL * 1024 * 1024;  // 여러 파일 변환·합치기 최대 크기
static const long long kMaxEpubBytes = 300LL * 1024 * 1024;  // EPUB 파일 최대 크기 (그림이 많아도 본문 글은 작음)
static const size_t kPreviewChars = 600000;   // 이보다 긴 글은 화면에 앞부분만 표시 (정리·저장은 전체)
static const size_t kAsyncChars = 300000;     // 이보다 긴 글은 정리를 뒤에서 돌려 창이 멈추지 않게

static wstring ExtOf(const wstring& p) {
    size_t s = p.find_last_of(L"\\/"), d = p.find_last_of(L'.');
    if (d == wstring::npos || (s != wstring::npos && d < s)) return L"";
    wstring e = p.substr(d + 1);
    for (auto& c : e) c = (wchar_t)towlower(c);
    return e;
}

// 반환: 빈 문자열이면 열 수 있음, 아니면 열 수 없는 이유
static wstring CheckTextFile(const wstring& path, long long maxBytes) {
    // 1) 확장자로 바로 알 수 있는 형식
    static const wchar_t* archive[] = {L"zip", L"rar", L"7z", L"alz", L"egg", L"gz", L"tgz", L"bz2", L"xz", L"tar", L"cab", L"iso", L"lzh", nullptr};
    static const wchar_t* exe[] = {L"exe", L"dll", L"msi", L"sys", L"com", L"scr", L"bin", L"dat", nullptr};
    static const wchar_t* doc[] = {L"pdf", L"doc", L"docx", L"hwp", L"hwpx", L"xls", L"xlsx", L"ppt", L"pptx", L"odt", L"rtf", nullptr};
    static const wchar_t* img[] = {L"jpg", L"jpeg", L"png", L"gif", L"bmp", L"webp", L"tif", L"tiff", L"ico", L"psd", L"heic", nullptr};
    static const wchar_t* media[] = {L"mp3", L"wav", L"flac", L"ogg", L"m4a", L"mp4", L"avi", L"mkv", L"mov", L"wmv", L"webm", nullptr};
    wstring e = ExtOf(path);
    if (e == L"epub") {  // EPUB 전자책: ZIP 파일인지만 보고, 본문은 열 때 꺼냄
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return L"파일을 열 수 없음";
        LARGE_INTEGER sz;
        unsigned char sig[4] = {};
        DWORD rd = 0;
        bool ok = GetFileSizeEx(h, &sz) && ReadFile(h, sig, 4, &rd, nullptr) && rd == 4;
        CloseHandle(h);
        if (!ok || memcmp(sig, "PK\x03\x04", 4) != 0) return L"손상되었거나 EPUB이 아닌 파일";
        if (sz.QuadPart > kMaxEpubBytes) return L"EPUB 파일이 너무 큼 (최대 " + std::to_wstring(kMaxEpubBytes / (1024 * 1024)) + L"MB)";
        return L"";
    }
    auto in = [&](const wchar_t** l) { for (; *l; ++l) if (e == *l) return true; return false; };
    if (in(archive)) return L"압축 파일";
    if (in(exe)) return L"실행 파일 또는 데이터 파일";
    if (in(doc)) return L"문서 파일 (PDF·워드·한글 등)";
    if (in(img)) return L"그림 파일";
    if (in(media)) return L"음악·동영상 파일";

    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return L"파일을 열 수 없음";
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz)) { CloseHandle(h); return L"파일을 열 수 없음"; }
    if (sz.QuadPart > maxBytes) {
        CloseHandle(h);
        return L"파일이 너무 큼 (최대 " + std::to_wstring(maxBytes / (1024 * 1024)) + L"MB)";
    }
    unsigned char buf[65536];
    DWORD rd = 0;
    ReadFile(h, buf, sizeof(buf), &rd, nullptr);
    CloseHandle(h);
    if (rd == 0) return L"";  // 빈 파일
    auto starts = [&](const char* m, size_t n, size_t off = 0) { return rd >= off + n && memcmp(buf + off, m, n) == 0; };

    // 2) 파일 앞머리 표식으로 알 수 있는 형식 (확장자를 바꿔 놓은 경우)
    if (starts("PK\x03\x04", 4) || starts("PK\x05\x06", 4) || starts("Rar!", 4) || starts("7z\xBC\xAF", 4) ||
        starts("\x1F\x8B", 2) || starts("\xFD" "7zXZ", 5) || starts("MSCF", 4) || starts("ALZ\x01", 4))
        return L"압축 파일";
    if (starts("MZ", 2) || starts("\x7F" "ELF", 4)) return L"실행 파일";
    if (starts("%PDF", 4) || starts("\xD0\xCF\x11\xE0", 4)) return L"문서 파일 (PDF·워드·한글 등)";
    if (starts("\x89PNG", 4) || starts("\xFF\xD8\xFF", 3) || starts("GIF8", 4) || starts("II*\x00", 4) || starts("MM\x00*", 4))
        return L"그림 파일";
    if (starts("RIFF", 4) || starts("ID3", 3) || starts("OggS", 4) || starts("fLaC", 4) || starts("ftyp", 4, 4) ||
        starts("\x1A\x45\xDF\xA3", 4))
        return L"음악·동영상 파일";
    if (starts("SQLite format 3", 15)) return L"데이터베이스 파일";

    // 3) 내용으로 판단: UTF-16이 아닌데 0 바이트나 제어 문자가 섞여 있으면 텍스트가 아님
    bool utf16 = starts("\xFF\xFE", 2) || starts("\xFE\xFF", 2);
    if (!utf16) {
        size_t chk = rd;
        if (sz.QuadPart > (long long)rd && (chk & 1)) chk--;  // 앞부분만 읽었으면 짝수 길이로
        utf16 = SniffUtf16(buf, (sz.QuadPart == (long long)rd) ? rd : chk) != 0;
    }
    if (!utf16) {
        size_t nul = 0, ctl = 0;
        for (DWORD i = 0; i < rd; ++i) {
            unsigned char c = buf[i];
            if (c == 0) nul++;
            else if (c < 0x20 && c != '\t' && c != '\n' && c != '\r' && c != 0x0C && c != 0x1A && c != 0x1B) ctl++;
        }
        if (nul > 0 || ctl * 100 > rd) return L"텍스트 파일이 아님";
    }
    return L"";
}

static wstring FileName(const wstring& p);
static void ShowNotSupported(const wstring& path, const wstring& why) {
#ifdef MEASURE
    meas::on = false;  // 못 연 파일은 재지 않음
#endif
    wstring m;
    if (why.compare(0, 6, L"파일이 너무") == 0)
        m = L"파일이 너무 커서 열 수 없습니다.\n\n" + FileName(path) + L"\n\n" +
            std::to_wstring(kMaxOpenBytes / (1024 * 1024)) + L"MB까지 열 수 있습니다.";
    else
        m = L"지원하지 않는 파일입니다.\n\n" + FileName(path) + L"\n(" + why +
            L")\n\n텍스트 파일(txt 등)과 EPUB 전자책을 열 수 있습니다.";
    MessageBoxW(g_hwnd, m.c_str(), L"야문 클린리더", MB_ICONWARNING);
}

static bool FileExists(const wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
static wstring FileName(const wstring& p) {
    size_t s = p.find_last_of(L"\\/");
    return s == wstring::npos ? p : p.substr(s + 1);
}
// 결과는 원본 확장자(.cap 등)와 상관없이 항상 "이름_정리.txt".
// 이미 "_정리"로 끝나는 파일(앞서 저장한 결과)을 다시 열어 저장하면 같은 이름으로 (v2.5.7: 책_정리_정리.txt처럼 늘어나지 않게)
static wstring OutPath(const wstring& p) {
    size_t s = p.find_last_of(L"\\/");
    size_t d = p.find_last_of(L'.');
    wstring stem = (d == wstring::npos || (s != wstring::npos && d < s)) ? p : p.substr(0, d);
    static const wstring tag = L"_정리";
    if (stem.size() > tag.size() && stem.compare(stem.size() - tag.size(), tag.size(), tag) == 0) return stem + L".txt";
    return stem + L"_정리.txt";
}

// 텍스트가 아닌 파일(이미지, 실행파일 등)인지 대략 판단
static bool LooksBinary(const U32& t) {
    size_t bad = 0, n = t.size() < 200000 ? t.size() : 200000;
    for (size_t i = 0; i < n; ++i) {
        char32_t c = t[i];
        if (c == 0 || c == 0xFFFD || (c < 0x20 && c != '\t' && c != '\n' && c != '\r' && c != 0x0C && c != 0x1A && c != 0x1B)) bad++;
    }
    return n > 0 && bad > 8 && bad * 100 > n;
}

// EPUB 속 문서가 UTF-8·UTF-16이 아닐 때 (드묾): 텍스트 파일과 같은 자동 판별로 읽음
static U32 DecodeEpubDoc(const std::string& b) { int enc; return Decode(b, enc, 0); }
static bool IsEpubPath(const wstring& p) { return ExtOf(p) == L"epub"; }
// 파일 글 읽기: 텍스트 파일은 인코딩을 판별해 읽고, EPUB은 본문 글을 꺼냄. 실패하면 false, why에 이유
static bool ReadTextOf(const wstring& path, const std::string& bytes, U32& text, int& enc, wstring& why) {
    if (IsEpubPath(path)) {
        U32 t;
        if (!EpubExtract(bytes, t, why, DecodeEpubDoc)) return false;
        text = NormalizeNL(t);
        enc = E_UTF8BOM;  // 저장 인코딩 "원본과 같게": UTF-8 (BOM)
        return true;
    }
    text = NormalizeNL(Decode(bytes, enc));
    if (LooksBinary(text)) { why = L"텍스트 파일이 아님"; return false; }
    return true;
}

// ---------------------------------------------------------------------------
// 설정
static int IniGet(const wchar_t* k, int def) { return GetPrivateProfileIntW(L"opt", k, def, g_ini.c_str()); }
static void IniSet(const wchar_t* k, int v) { WritePrivateProfileStringW(L"opt", k, std::to_wstring(v).c_str(), g_ini.c_str()); }

// ---------------------------------------------------------------------------
// ==== 고급 설정 시작 (tests/check_advanced_windows.py가 이 구간을 그대로 컴파일해 시험함) ====
// 고급 설정 (v2.6.0): 화면에 두지 않은 설정을 프로그램 폴더의 "YamoonCleanReader_고급설정.ini"에 둠.
// - 이 파일은 사용자가 메모장으로 고치는 파일이라, 프로그램은 (1) 없을 때 기본값으로 만들고 (2) 빠진 항목이 있을 때만
//   설명과 함께 다시 쓰고 (3) [옵션 초기화]에서 "고급 설정까지"를 골랐을 때만 기본값으로 씀. 그 밖에는 읽기만 함.
//   (앱이 늘 기록하는 YamoonCleanReader.ini와 나눠 둔 까닭: 메모장이 열린 채 저장되면 읽던 곳·최근 파일이 덮어써지지 않게)
// - 프로그램을 켤 때 한 번 읽음. 값이 범위를 벗어나거나 잘못되면 그 항목만 기본값으로 쓰고, 창이 뜬 뒤 확인 창으로 알림
//   (모르는 항목 이름도 알림). 예전 [opt] half는 한 번 이어받은 뒤 지움.
// - 기본값일 때 동작은 이 설정이 없던 때와 똑같음.
struct AdvSettings {
    int longLen = 400;        // [긴 문단만 나누기] 기준 글자 수
    int ruleLen = 12;         // 제목 위아래 점선 칸 수
    wstring sceneMark = L"* * *";  // 장면 전환 표시
    int recentMax = 20;       // 최근 파일 수
    int autoExtra = 0;        // 자동 넘김 메뉴에 더할 간격(초), 0 = 없음
    int posMax = 150;         // 읽던 곳을 기억할 파일 수
    int fullHalf = 0;         // 전각→반각 (1 켬)
    wstring ttsDict;          // 소리 내어 읽기: "원래 글=읽을 말|…"
};
static AdvSettings g_adv;
static wstring g_advPath;
static wstring g_advWarn;     // 켤 때 잘못된 값·모르는 항목이 있었으면 창이 뜬 뒤 알릴 글 (없으면 빈 글)
static const wchar_t* const kAdvFileName = L"YamoonCleanReader_고급설정.ini";

// 읽는 말 목록: "원래 글=읽을 말"을 |로 나눔 (비어 있으면 없음)
static bool AdvDictOk(const wstring& v) {
    if (v.size() > 4000) return false;
    for (size_t a = 0; a < v.size();) {
        size_t b = v.find(L'|', a);
        if (b == wstring::npos) b = v.size();
        wstring it = v.substr(a, b - a);
        a = b + 1;
        size_t k = it.find_first_not_of(L" \t");
        if (k == wstring::npos) continue;
        size_t e = it.find(L'=');
        if (e == wstring::npos || e <= k) return false;
    }
    return true;
}
// 장면 전환 표시로 쓸 수 있는 글자인지: 글자·숫자가 없는 기호 줄이어야 다시 정리해도 구분선으로 남음.
// 따옴표·괄호(대사·괄호 판단), 마침표·말줄임표(문장 끝·말줄임표 옵션)는 뺌. 여러 칸 띄움은 한 칸으로.
static bool AdvSceneMarkOk(wstring& v) {
    wstring o;
    for (wchar_t c : v) {
        if (c == L'\t' || c == 0x3000) c = L' ';
        if (c == L' ' && (o.empty() || o.back() == L' ')) continue;
        o += c;
    }
    while (!o.empty() && o.back() == L' ') o.pop_back();
    if (o.empty() || o.size() > 20) return false;
    static const wchar_t* bad = L"\"'`“”‘’„‚«»‹›「」『』()[]{}<>（）［］｛｝〈〉《》【】〔〕〖〗⟪⟫.。．…‥·・,，、:;：；";
    for (wchar_t c : o) {
        if (iswalnum(c) || IsCharAlphaNumericW(c)) return false;
        if (c < 0x20 || (c >= 0x200B && c <= 0x200F) || c == 0x2060 || c == 0xFEFF) return false;
        if (wcschr(bad, c)) return false;
    }
    v = o;
    return true;
}
struct AdvItem { const wchar_t* key; const wchar_t* name; const wchar_t* range; const wchar_t* help; };
static const AdvItem kAdvItems[] = {
    {L"longlen", L"긴 문단 기준", L"30~100000",
     L"; ■ 긴 문단 기준 글자 수   (기본 400 · 30~100000)\r\n"
     L";   [문단 → 나누기]를 \"긴 문단만 나누기\"로 골랐을 때, 이 글자 수보다 긴 문단만 나눕니다.\r\n"
     L";   나눈 조각은 이 값의 60% 안팎 길이가 됩니다. (400이면 약 240자씩)\r\n"
     L";   값을 줄이면 더 많은 문단이 나뉘고, 늘리면 아주 긴 문단만 나뉩니다.\r\n"},
    {L"rulelen", L"제목 점선 길이", L"4~30",
     L"; ■ 제목 위아래 점선 칸 수   (기본 12 · 4~30)\r\n"
     L";   [파일 → 제목]에서 \"위아래 점선\"을 골랐을 때 제목 위아래에 넣는 점선(┈)의 칸 수입니다.\r\n"
     L";   휴대폰에서도 읽는다면 12 안팎이 알맞습니다. 너무 길면 좁은 화면에서 두 줄로 꺾여 보입니다.\r\n"},
    {L"scenemark", L"장면 전환 표시", L"기호만 20자까지",
     L"; ■ 장면 전환 표시   (기본 * * *)\r\n"
     L";   [문단 → 장면 전환]을 \"… 넣기\"로 골랐을 때 장면이 바뀌는 곳에 넣는 글자입니다.\r\n"
     L";   여기서 바꾸면 옵션 목록의 이름도 그 글자로 바뀝니다. (예: ~~~ 로 바꾸면 \"~~~ 넣기\")\r\n"
     L";   예) * * *   ***   ~~~   ~ ~ ~   ---   ===   ◇ ◇ ◇   ◆ ◆ ◆   ☆ ☆ ☆   ※ ※ ※\r\n"
     L";   기호만 20자까지 쓸 수 있습니다. 글자·숫자, 따옴표·괄호, 마침표·말줄임표(. …)는 쓸 수 없습니다.\r\n"
     L";   (다시 정리해도 구분선으로 알아보게 하기 위해서입니다. 두 칸 이상 띄운 곳은 한 칸으로 줄입니다)\r\n"},
    {L"fullhalf", L"전각→반각", L"0 또는 1",
     L"; ■ 전각→반각   (기본 0 · 0 끔, 1 켬)\r\n"
     L";   1이면 정리할 때 ＡＢＣ１２３！ 같은 전각 영문·숫자·기호를 ABC123! 처럼 반각으로 바꿉니다.\r\n"
     L";   한국어 글에 섞인 전각 글자를 맞출 때 쓰고, 중국어·일본어 원문에는 켜지 마세요.\r\n"
     L";   (원문의 ， （ ） 같은 부호까지 반각으로 바뀝니다)\r\n"},
    {L"recentmax", L"최근 파일 수", L"5~50",
     L"; ■ 최근 파일 목록에 남길 파일 수   (기본 20 · 5~50)\r\n"
     L";   줄이면 다음에 파일을 열 때 넘치는 오래된 항목부터 목록에서 빠집니다.\r\n"},
    {L"posmax", L"읽던 곳 기억 수", L"50~1000",
     L"; ■ 읽던 곳을 기억할 파일 수   (기본 150 · 50~1000)\r\n"
     L";   기억한 파일이 이 수보다 50개 넘게 쌓이면, 오래 열지 않은 파일의 읽던 곳부터 지웁니다.\r\n"
     L";   여러 파일을 오가며 읽는다면 늘려 두세요.\r\n"},
    {L"autoextra", L"자동 넘김 간격 추가", L"0 또는 3~300",
     L"; ■ 자동 넘김 메뉴에 더할 간격(초)   (기본 0 · 0 또는 3~300)\r\n"
     L";   읽기 모드 [자동 넘김] 메뉴(5·8·10·15·20·30·45·60초)에 없는 간격을 하나 더합니다.\r\n"
     L";   예) 12 로 적으면 메뉴에 \"12초마다\"가 생깁니다. 0이면 더하지 않습니다.\r\n"},
    {L"ttsdict", L"소리 내어 읽는 말", L"원래 글=읽을 말 (여럿이면 | 로 나눔)",
     L"; ■ 소리 내어 읽을 때 바꿔 읽는 말   (기본 비어 있음)\r\n"
     L";   [소리 내어 읽기]가 이름이나 낱말을 잘못 읽을 때, 원래 글=읽을 말 로 적습니다. 여럿이면 | 로 나눕니다.\r\n"
     L";   예) ttsdict=黑塔=흑탑|HP=체력|S급=에스급\r\n"
     L";   = 오른쪽을 비우면 그 말을 읽지 않습니다. 화면의 글과 저장하는 파일은 바뀌지 않습니다.\r\n"},
};
static wstring AdvValueOf(const AdvSettings& a, const wchar_t* key) {
    wstring k = key;
    if (k == L"longlen") return std::to_wstring(a.longLen);
    if (k == L"rulelen") return std::to_wstring(a.ruleLen);
    if (k == L"scenemark") return a.sceneMark;
    if (k == L"fullhalf") return std::to_wstring(a.fullHalf);
    if (k == L"recentmax") return std::to_wstring(a.recentMax);
    if (k == L"posmax") return std::to_wstring(a.posMax);
    if (k == L"autoextra") return std::to_wstring(a.autoExtra);
    if (k == L"ttsdict") return a.ttsDict;
    return L"";
}
static wstring AdvDefault(const wchar_t* key) { return AdvValueOf(AdvSettings(), key); }
// 파일 읽기: 메모장이 어떤 인코딩으로 저장해도 읽음 (UTF-16 LE/BE, UTF-8(BOM 있음·없음), ANSI)
static bool AdvReadFile(const wstring& path, std::vector<std::pair<wstring, wstring>>& kv) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz = {};
    std::string b;
    if (GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && sz.QuadPart < 1024 * 1024) {
        b.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        if (!ReadFile(h, &b[0], (DWORD)b.size(), &got, nullptr)) got = 0;
        b.resize(got);
    }
    CloseHandle(h);
    wstring w;
    auto mb = [&](UINT cp, const char* p, int n, DWORD fl) {
        int m = MultiByteToWideChar(cp, fl, p, n, nullptr, 0);
        if (m <= 0) return false;
        w.assign((size_t)m, L'\0');
        MultiByteToWideChar(cp, fl, p, n, &w[0], m);
        return true;
    };
    if (b.size() >= 2 && (unsigned char)b[0] == 0xFF && (unsigned char)b[1] == 0xFE) {
        w.assign((const wchar_t*)(b.data() + 2), (b.size() - 2) / 2);
    } else if (b.size() >= 2 && (unsigned char)b[0] == 0xFE && (unsigned char)b[1] == 0xFF) {
        for (size_t i = 2; i + 1 < b.size(); i += 2) w += (wchar_t)(((unsigned char)b[i] << 8) | (unsigned char)b[i + 1]);
    } else if (b.size() >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) {
        mb(CP_UTF8, b.data() + 3, (int)b.size() - 3, 0);
    } else if (!b.empty() && !mb(CP_UTF8, b.data(), (int)b.size(), MB_ERR_INVALID_CHARS)) {
        mb(CP_ACP, b.data(), (int)b.size(), 0);
    }
    size_t i = 0;
    while (i < w.size()) {
        size_t e = w.find(L'\n', i);
        if (e == wstring::npos) e = w.size();
        wstring line = w.substr(i, e - i);
        i = e + 1;
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ' || line.back() == L'\t')) line.pop_back();
        size_t a = 0;
        while (a < line.size() && (line[a] == L' ' || line[a] == L'\t' || line[a] == 0xFEFF)) ++a;
        line = line.substr(a);
        if (line.empty() || line[0] == L';' || line[0] == L'#' || line[0] == L'[') continue;
        size_t eq = line.find(L'=');
        if (eq == wstring::npos) continue;
        wstring k = line.substr(0, eq), v = line.substr(eq + 1);
        while (!k.empty() && (k.back() == L' ' || k.back() == L'\t')) k.pop_back();
        size_t vb = 0;
        while (vb < v.size() && (v[vb] == L' ' || v[vb] == L'\t')) ++vb;
        v = v.substr(vb);
        for (auto& c : k) c = (wchar_t)towlower(c);
        kv.push_back({k, v});
    }
    return true;
}
// 설명과 함께 파일 전체를 씀 (UTF-16 LE: 메모장에서 그대로 열고 저장해도 ◇ 같은 기호가 깨지지 않음)
static bool AdvWriteFile(const wstring& path, const std::vector<std::pair<wstring, wstring>>& vals) {
    wstring t = L"\xFEFF";
    t += L"; ==============================================================\r\n"
         L";  야문 클린리더 고급 설정\r\n"
         L"; ==============================================================\r\n"
         L";  화면의 옵션에는 없는, 자주 바꿀 일이 없는 설정입니다.\r\n"
         L";\r\n"
         L";  · 고치는 법: '=' 오른쪽 값만 고쳐 저장한 뒤, 프로그램을 껐다가 다시 켜면 적용됩니다.\r\n"
         L";  · 기본값으로: 값을 기본값으로 고치거나 그 줄을 지우세요. (다음에 켤 때 기본값으로 다시 채웁니다)\r\n"
         L";    또는 [옵션 초기화]에서 \"고급 설정까지 초기화\"를 고르면 모두 기본값으로 돌아갑니다.\r\n"
         L";  · 범위를 벗어나거나 잘못 적은 값, 철자가 틀린 항목 이름은 켤 때 확인 창으로 알려 줍니다.\r\n"
         L";    (잘못 적은 값은 그 항목만 기본값으로 씁니다)\r\n"
         L";  · ';'로 시작하는 줄은 설명입니다. 고쳐도 아무 일도 일어나지 않습니다.\r\n"
         L";  · 이 파일을 지우면 다음에 켤 때 기본값으로 새로 만듭니다.\r\n"
         L";  · 지운 줄을 다시 채울 때는 파일을 설명과 함께 새로 쓰므로, 직접 덧붙인 메모 줄은 남지 않습니다.\r\n"
         L"; ==============================================================\r\n"
         L"\r\n[advanced]\r\n";
    for (auto& it : kAdvItems) {
        wstring v = AdvDefault(it.key);
        for (auto& p : vals) if (p.first == it.key) v = p.second;  // 여러 번 있으면 마지막
        t += L"\r\n";
        t += it.help;
        t += it.key; t += L"="; t += v; t += L"\r\n";
    }
    wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0, want = (DWORD)(t.size() * sizeof(wchar_t));
    bool ok = WriteFile(h, t.data(), want, &n, nullptr) && n == want;
    CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
}
// 값 하나를 범위 안의 수로 (잘못되면 false)
static bool AdvInt(const wstring& v, int lo, int hi, int& out, bool zeroOk = false) {
    if (v.empty() || v.size() > 7) return false;
    for (wchar_t c : v) if (c < L'0' || c > L'9') return false;
    int x = _wtoi(v.c_str());
    if (zeroOk && x == 0) { out = 0; return true; }
    if (x < lo || x > hi) return false;
    out = x;
    return true;
}
// 켤 때: 파일이 없으면 만들고(전각→반각은 예전 옵션 값을 이어받음), 빠진 항목이 있으면 채운 뒤 읽음
static void AdvLoad() {
    g_adv = AdvSettings();
    g_advWarn.clear();
    std::vector<std::pair<wstring, wstring>> kv;
    bool exists = AdvReadFile(g_advPath, kv);
    if (!exists) {
        // 예전 판에서 [다듬기 → 전각→반각]을 켜 두었으면 그대로 이어짐 (화면 옵션이 고급 설정으로 옮겨짐)
        bool oldHalf = GetPrivateProfileIntW(L"opt", L"half", 0, g_ini.c_str()) != 0;
        if (oldHalf) kv.push_back({L"fullhalf", L"1"});
        // 한 번 이어받은 뒤에는 예전 값을 지움 (고급 설정 파일을 나중에 지웠을 때 예전 값이 되살아나지 않게)
        if (AdvWriteFile(g_advPath, kv) && oldHalf) WritePrivateProfileStringW(L"opt", L"half", nullptr, g_ini.c_str());
    } else {
        bool missing = false;
        for (auto& it : kAdvItems) {
            bool has = false;
            for (auto& p : kv) if (p.first == it.key) has = true;
            if (!has) missing = true;
        }
        if (missing) {  // 사용자가 지운 줄·새로 생긴 항목: 고친 값은 그대로 두고 빠진 것만 기본값으로 (설명도 다시)
            AdvWriteFile(g_advPath, kv);  // 같은 항목이 여러 줄이면 마지막 줄 값 (읽을 때와 같게), 모르는 줄은 버림
        }
    }
    std::vector<wstring> bad, unknown;
    for (auto& p : kv) {  // 철자가 틀린 항목 이름 (예: scenmark) — 무시되지만 알려 줌
        bool known = false;
        for (auto& it : kAdvItems) if (p.first == it.key) known = true;
        if (!known && std::find(unknown.begin(), unknown.end(), p.first) == unknown.end()) unknown.push_back(p.first);
    }
    for (auto& it : kAdvItems) {
        const wstring* v = nullptr;
        for (auto& p : kv) if (p.first == it.key) v = &p.second;  // 같은 항목이 여러 번 있으면 마지막 줄
        if (!v) continue;
        wstring k = it.key, s = *v;
        bool ok = true;
        if (k == L"longlen") ok = AdvInt(s, 30, 100000, g_adv.longLen);
        else if (k == L"rulelen") ok = AdvInt(s, 4, 30, g_adv.ruleLen);
        else if (k == L"scenemark") { ok = AdvSceneMarkOk(s); if (ok) g_adv.sceneMark = s; }
        else if (k == L"fullhalf") ok = AdvInt(s, 0, 1, g_adv.fullHalf);
        else if (k == L"recentmax") ok = AdvInt(s, 5, 50, g_adv.recentMax);
        else if (k == L"posmax") ok = AdvInt(s, 50, 1000, g_adv.posMax);
        else if (k == L"autoextra") ok = AdvInt(s, 3, 300, g_adv.autoExtra, true);
        else if (k == L"ttsdict") { ok = AdvDictOk(s); if (ok) g_adv.ttsDict = s; }
        if (!ok) bad.push_back(L"  · " + wstring(it.name) + L" (" + it.key + L"=" + *v + L")  →  기본값(" + AdvDefault(it.key) +
                               L")으로 씁니다.  쓸 수 있는 값: " + it.range);
    }
    if (!bad.empty()) {
        g_advWarn = L"고급 설정에 맞지 않는 값이 있습니다.\n";
        for (auto& b : bad) g_advWarn += L"\n" + b;
    }
    if (!unknown.empty()) {
        g_advWarn += wstring(g_advWarn.empty() ? L"" : L"\n\n") + L"고급 설정에 모르는 항목이 있어 쓰지 않았습니다. 이름의 철자를 확인해 주세요.\n";
        for (auto& u : unknown) g_advWarn += L"\n  · " + u;
    }
}
// 기본값과 다른 고급 설정 이름들 (정보 창·초기화 확인 창에 보임)
static std::vector<wstring> AdvChanged(bool withValues) {
    std::vector<wstring> r;
    AdvSettings d;
    for (auto& it : kAdvItems) {
        wstring now = AdvValueOf(g_adv, it.key), def = AdvValueOf(d, it.key);
        if (now == def) continue;
        if (it.key == wstring(L"fullhalf")) { now = g_adv.fullHalf ? L"켬" : L"끔"; def = L"끔"; }
        if (it.key == wstring(L"autoextra")) { now += L"초"; def = L"없음"; }
        if (it.key == wstring(L"ttsdict")) { now = L"적어 둠"; def = L"없음"; }
        r.push_back(withValues ? wstring(it.name) + L": " + now + L"  (기본 " + def + L")" : wstring(it.name));
    }
    return r;
}
// ==== 고급 설정 끝 ====

static int CbSel(HWND h) { int i = (int)SendMessageW(h, CB_GETCURSEL, 0, 0); return i < 0 ? 0 : i; }
// 선택 목록에서 지금 정리에 쓰인 항목 (다시 정리를 [취소]하면 그 항목으로 되돌려 화면 설정과 결과가 어긋나지 않게)
static void CbRemember(HWND h) { SetPropW(h, L"YmApplied", (HANDLE)(INT_PTR)(CbSel(h) + 1)); }
static int CbApplied(HWND h) { INT_PTR v = (INT_PTR)GetPropW(h, L"YmApplied"); return v > 0 ? (int)v - 1 : CbSel(h); }
static void CbRevert(HWND h) { SendMessageW(h, CB_SETCURSEL, CbApplied(h), 0); }
// 읽기 인코딩 목록: 칸의 순서(EUC-JP는 Shift-JIS 바로 아래)와 읽기 코드(Decode의 force)가 다름.
// 설정 파일에는 읽기 코드를 저장(readenc2) — 예전 설정(readenc)은 칸 순서가 곧 읽기 코드였음
static const int kReadEncForce[] = {0, 1, 2, 3, 4, 19, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18};
static int ReadEncForceOf(int idx) { return idx >= 0 && idx < (int)(sizeof(kReadEncForce) / sizeof(int)) ? kReadEncForce[idx] : 0; }
static int ReadEncIndexOf(int force) {
    for (int i = 0; i < (int)(sizeof(kReadEncForce) / sizeof(int)); ++i) if (kReadEncForce[i] == force) return i;
    return 0;
}
// 나누기 목록 순서(문장마다 / 긴 문단만 / 원문 문단 유지) <-> 엔진 값(0 긴 문단만, 1 문장마다, 2 원문 문단 유지). 서로 역함수
static int SplitMap(int v) { static const int m[3] = {1, 0, 2}; return (v >= 0 && v < 3) ? m[v] : 1; }
static int SplitMode() { return SplitMap(CbSel(g_cbSplit)); }
// 토글 스위치(오너 드로우 버튼): GWLP_USERDATA 비트1 = 켜짐, 비트0 = 마우스 올림
static bool Checked(HWND h) { return (GetWindowLongPtrW(h, GWLP_USERDATA) & 2) != 0; }
static void SetToggle(HWND h, bool on) {
    LONG_PTR v = GetWindowLongPtrW(h, GWLP_USERDATA);
    SetWindowLongPtrW(h, GWLP_USERDATA, on ? (v | 2) : (v & ~2));
    InvalidateRect(h, nullptr, FALSE);
}


static TidyOptions ReadOptions() {
    TidyOptions o;
    o.blankMode = CbSel(g_cbBlank);
    o.joinMode = CbSel(g_cbJoin);
    o.spaceMode = CbSel(g_cbSpace);
    o.splitMode = SplitMode();
    o.longLen = g_adv.longLen;  // [긴 문단만 나누기] 기준 글자 수: 화면 칸 없이 고급 설정(기본 400)
    o.paraSep = CbSel(g_cbParaSep);
    o.sceneMode = CbSel(g_cbScene);
    o.indent = CbSel(g_cbIndent);
    o.collapseSp = Checked(g_chkCollapse);
    o.removeJunk = Checked(g_chkJunk);
    o.quoteMode = CbSel(g_cbQuote);
    o.ellipsisMode = CbSel(g_cbEll);
    o.stripHanja = Checked(g_chkHanja);
    o.fullToHalf = g_adv.fullHalf != 0;  // 전각→반각: 고급 설정 (v2.6.0, 화면 옵션에서 옮김)
    o.ruleLen = g_adv.ruleLen;            // 제목 위아래 점선 칸 수 (고급 설정)
    o.sceneMark = WToU32(g_adv.sceneMark.data(), g_adv.sceneMark.size());  // 장면 전환 표시 (고급 설정)
    {   // 회차 제목: 0 그대로, 1 번호 통일, 2 위아래 점선, 3 번호 통일 + 위아래 점선, 4 【 】, 5 번호 통일 + 【 】
        int t = CbSel(g_cbTitle);
        o.chapNorm = t == 1 || t == 3 || t == 5;
        o.titleMark = (t == 2 || t == 3) ? 1 : (t == 4 || t == 5) ? 2 : 0;
    }
    o.replaces = g_ruleReplace;
    o.deleteLines = g_ruleDelete;
    o.regexReplaces = g_ruleRegex;
    o.regexDeleteLines = g_ruleRegexDel;
    return o;
}
static paragraph_restore::Mode ReadRestoreMode() {
    if (!g_chkRestore || !Checked(g_chkRestore)) return paragraph_restore::Mode::Off;
    // 통합 복구: 이전 전체 복구 기반의 단일 실행 경로. 구 INI의 복구 방식은 무시.
    return paragraph_restore::Mode::Full;
}
static void UpdateRestoreControls() {
    bool on = ReadRestoreMode()!=paragraph_restore::Mode::Off;
    for(HWND h : {g_cbBlank,g_cbJoin,g_cbSpace,g_cbSplit,g_cbParaSep,g_cbScene,g_cbIndent,g_cbQuote,g_cbEll,
                   g_chkCollapse,g_chkJunk,g_chkHanja,g_cbTitle,g_btnSet})
        if(h) {EnableWindow(h,!on);InvalidateRect(h,nullptr,TRUE);}
}
static int SaveEncoding(int srcEnc) {
    switch (CbSel(g_cbEnc)) {
        case 1: return E_UTF8BOM;
        case 2: return E_UTF8;
        case 3: return E_CP949;
        case 4: return E_UTF16LE;
        default: return srcEnc;
    }
}

// ---------------------------------------------------------------------------
// RichEdit
static wstring RawRichText(HWND h, bool crlf = true) {
    GETTEXTLENGTHEX gl = {(DWORD)((crlf ? GTL_USECRLF : 0) | GTL_PRECISE | GTL_NUMCHARS), 1200};
    LONG len = (LONG)SendMessageW(h, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    if (len <= 0) return wstring();
    wstring s(len + 1, 0);
    GETTEXTEX gt = {};
    gt.cb = (DWORD)((len + 1) * sizeof(wchar_t));
    gt.flags = crlf ? GT_USECRLF : GT_DEFAULT;
    gt.codepage = 1200;
    LONG got = (LONG)SendMessageW(h, EM_GETTEXTEX, (WPARAM)&gt, (LPARAM)&s[0]);
    if (got < 0) got = 0;
    s.resize(got);
    return s;
}
// 화면 표시용 글자 바꿈 (글자 수·위치는 그대로)
// 일부 서식 문자는 글꼴에 모양이 없으면 글 칸에서 빈칸처럼 폭을 차지함.
// 글 칸에는 같은 자리에 폭 없는 문자(U+200B)를 대신 보여 주고, 원래 글은 따로 들고 있다가
// 글을 꺼낼 때(저장·복사·찾기·다시 정리) 원래 글자로 되돌림 → 파일의 글자는 하나도 바뀌지 않음
struct DispMap { wstring orig, disp; bool on = false; std::vector<std::pair<wstring, wstring>> stash; };
static DispMap g_dm[2];  // 0 원본 칸, 1 결과 칸
static DispMap* DmOf(HWND h) { return h == g_src ? &g_dm[0] : h == g_dst ? &g_dm[1] : nullptr; }
static bool DispSubst(const wstring& s, size_t i) {
    unsigned u = (unsigned short)s[i];
    if (u == 0x200D) {  // 이모지 잇기에 쓰인 것은 그대로
        unsigned p = i ? (unsigned short)s[i - 1] : 0;
        return !((p >= 0xDC00 && p <= 0xDFFF) || (p >= 0x2600 && p <= 0x27BF));
    }
    return u == 0x200C || (u >= 0x2060 && u <= 0x2064) || u == 0xFEFF || u == 0x180E;
}
// 글 칸의 지금 글(cur)과 마지막으로 맞춘 표시 글을 비교해, 바뀐 곳만 원래 글에 반영
// caret: 고친 뒤 커서 위치(줄 끝 2글자 기준, 모르면 -1). 같은 표시 문자가 이어진 곳에서 고친 자리를 정확히 가림
static void DmSync(DispMap& m, const wstring& cur, long long caret = -1) {
    if (cur == m.disp) return;
    const wstring& d = m.disp;
    size_t p = 0, n1 = d.size(), n2 = cur.size();
    while (p < n1 && p < n2 && d[p] == cur[p]) ++p;
    size_t q = 0;
    while (q < n1 - p && q < n2 - p && d[n1 - 1 - q] == cur[n2 - 1 - q]) ++q;
    if (m.orig.size() != n1) { m.orig = cur; m.disp = cur; return; }  // 맞지 않으면 지금 글 그대로
    if (caret >= 0 && (size_t)caret <= n2) {  // 커서는 넣은 글의 끝 (지운 경우 지운 자리)
        size_t e = (size_t)caret, il = n2 - p - q;
        if (e >= il && e - il <= p && n2 - e >= q) {
            size_t p2 = e - il, q2 = n2 - e;
            bool ok = p2 + q2 <= n1 && p2 + q2 <= n2;
            for (size_t k = q; ok && k < q2; ++k) ok = d[n1 - 1 - k] == cur[n2 - 1 - k];  // 그 자리로 봐도 뒷부분이 맞아야 함
            if (ok) { p = p2; q = q2; }
        }
    }
    wstring ins = cur.substr(p, n2 - p - q);
    wstring remD = d.substr(p, n1 - p - q), remO = m.orig.substr(p, n1 - p - q);
    if (ins.find(L'\x200B') != wstring::npos)  // 되돌리기(Ctrl+Z) 등으로 지웠던 글이 다시 들어옴: 원래 글자로
        for (auto it = m.stash.rbegin(); it != m.stash.rend(); ++it)
            if (it->first == ins) { ins = it->second; m.stash.erase(std::next(it).base()); break; }
    if (remD != remO) {
        m.stash.push_back({remD, remO});
        if (m.stash.size() > 30) m.stash.erase(m.stash.begin());
    }
    m.orig = m.orig.substr(0, p) + ins + m.orig.substr(n1 - q);
    m.disp = cur;
}
static void DmUpdate(HWND h) {  // 글을 직접 고쳤을 때
    DispMap* m = DmOf(h);
    if (!m || !m->on) return;
    CHARRANGE cr; SendMessageW(h, EM_EXGETSEL, 0, (LPARAM)&cr);
    // 글 칸 글을 한 번만 꺼내, 줄 끝(CR)을 CR+LF로 바꾼 글(GT_USECRLF로 꺼낸 것과 같음)과 커서 위치를 함께 만듦
    // (예전에는 글 전체를 두 번 꺼냄: 큰 글을 고칠 때 한 글자마다 느려짐)
    wstring in = RawRichText(h, false);
    long long caret = -1;
    bool caretOk = cr.cpMin == cr.cpMax && cr.cpMax >= 0 && (size_t)cr.cpMax <= in.size();
    if (in.find(L'\n') != wstring::npos) {  // (보통은 없음) LF가 따로 들어 있으면 예전 방법 그대로: 글 칸이 CR+LF로 바꿔 준 글을 다시 꺼냄
        if (caretOk) { caret = cr.cpMax; for (LONG i = 0; i < cr.cpMax; ++i) if (in[i] == L'\r') ++caret; }
        DmSync(*m, RawRichText(h), caret);
        return;
    }
    wstring cur;
    cur.reserve(in.size() + in.size() / 16 + 16);
    for (size_t i = 0; i < in.size(); ++i) {
        if (caretOk && (LONG)i == cr.cpMax) caret = (long long)cur.size();
        cur += in[i];
        if (in[i] == L'\r') cur += L'\n';
    }
    if (caretOk && (size_t)cr.cpMax == in.size()) caret = (long long)cur.size();
    DmSync(*m, cur, caret);
}
static wstring GetRichText(HWND h) {
    wstring cur = RawRichText(h);
    DispMap* m = DmOf(h);
    if (!m || !m->on) return cur;
    DmSync(*m, cur);
    return m->orig;
}
// 글 칸의 선택 부분을 원래 글자로 복사 (Ctrl+C·Ctrl+X·메뉴)
// 클립보드에 글 넣기 (열지 못하면 false)
static bool PutClipboardText(HWND owner, const wstring& w) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    if (HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) {
        memcpy(GlobalLock(hg), w.c_str(), (w.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(hg);
        if (!SetClipboardData(CF_UNICODETEXT, hg)) GlobalFree(hg);
    }
    CloseClipboard();
    return true;
}
static bool DmCopySel(HWND h, bool cut) {
    DispMap* m = DmOf(h);
    if (!m || (!m->on && !IsRichMode(h))) return false;  // 서식 텍스트 방식의 칸도 글자만 복사 (글꼴 서식이 따라가지 않게)
    CHARRANGE cr; SendMessageW(h, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMax <= cr.cpMin) return true;
    if (cut && (GetWindowLongW(h, GWL_STYLE) & ES_READONLY)) return true;
    wstring full = GetRichText(h), in = RawRichText(h, false);  // 칸 안의 위치는 줄 끝이 한 글자(\r)
    auto conv = [&](LONG a) {
        size_t r = 0, lim = std::min((size_t)std::max(0L, a), in.size());
        for (size_t i = 0; i < lim; ++i) if (in[i] == L'\r') ++r;
        return std::min(full.size(), lim + r);
    };
    size_t a = conv(cr.cpMin), b = conv(cr.cpMax);
    PutClipboardText(GetParent(h), full.substr(a, b - a));
    if (cut) SendMessageW(h, EM_REPLACESEL, TRUE, (LPARAM)L"");
    return true;
}
static HWND MkRich(int id);
static LRESULT CALLBACK DstProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR);
// 글 칸을 같은 자리·같은 설정으로 새로 만듦
// (긴 글을 지우는 일이 아주 느린 환경이 있어, 많은 글을 바꿀 때는 지우는 대신 새 칸으로 바꿈)
static void RecreateRich(HWND& h) {
    int id = GetDlgCtrlID(h);
    RECT r; GetWindowRect(h, &r);
    MapWindowPoints(nullptr, g_hwnd, (POINT*)&r, 2);
    bool vis = IsWindowVisible(h) != 0;
    bool ro = (GetWindowLongW(h, GWL_STYLE) & ES_READONLY) != 0;
    bool focus = GetFocus() == h;
    HFONT f = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);
    RECT fr; SendMessageW(h, EM_GETRECT, 0, (LPARAM)&fr);
    HWND n = MkRich(id);
    if (id == ID_DST) SetWindowSubclass(n, DstProc, 0, 0);
    SetWindowPos(n, h, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | (vis ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    if (f) SendMessageW(n, WM_SETFONT, (WPARAM)f, FALSE);
    if (ro) SendMessageW(n, EM_SETREADONLY, TRUE, 0);
    SendMessageW(n, EM_SETRECT, 0, (LPARAM)&fr);
    HWND old = h;
    h = n;
    DestroyWindow(old);
    if (focus) SetFocus(n);
}
static HFONT EditFontOf(HWND h) { return (h == g_dst && g_reading) ? g_readFont : g_edFont; }  // 글 칸에 쓰는 글꼴 (글 칸에 묻지 않음)
// 글꼴에 없는 글자가 있는 글을 "글꼴 지정이 이미 들어간 글(RTF)"로 만들어 한 번에 넣음.
// 묶음마다 하나씩 지정하는 것보다 훨씬 빠름. 한글은 2바이트(CP949) 그대로, 그 밖의 글자(제로폭·간체자 등)는 \uN으로 넣어 글자는 그대로.
// 넣은 글이 원본과 한 글자라도 다르거나 글꼴이 의도대로 들어가지 않으면 false (하나씩 지정하는 방식으로 돌아감)
struct RtfSrc { const std::string* s; size_t pos; };
static DWORD CALLBACK RtfReadCb(DWORD_PTR ck, LPBYTE buf, LONG n, LONG* got) {
    RtfSrc* x = (RtfSrc*)ck;
    size_t m = std::min((size_t)n, x->s->size() - x->pos);
    memcpy(buf, x->s->data() + x->pos, m);
    x->pos += m;
    *got = (LONG)m;
    return 0;
}
static bool g_rtfAltered = false;  // 마지막 한 번에 넣기에서 글 칸이 일부 글자를 표시만 바꿈 (예: U+FFFD → 빈칸)
static bool g_rtfIn[2];  // 0 원본 칸, 1 결과 칸: 다른 글꼴이 섞인 글을 한 번에 넣기로 열었는지
// 글 칸의 글자 하나에 들어간 글꼴 이름을, 선택(커서)을 옮기지 않고 알아냄 (글 칸의 문서 개체 TOM 사용).
// 선택을 옮기면 글 칸이 커서 자리를 정하려고 글 처음부터 그 자리까지 줄 나눔을 그 자리에서 다 해서,
// 큰 글의 뒤쪽 글자는 몇 초가 걸림. 알아내지 못하면 false (부르는 쪽이 예전 방식으로)
static bool FaceAtNoSel(HWND h, long pos, std::wstring& face) {
    typedef void(WINAPI * SysFreeFn)(BSTR);
    static SysFreeFn sysFree = (SysFreeFn)(void*)GetProcAddress(LoadLibraryW(L"oleaut32.dll"), "SysFreeString");  // Windows 기본 DLL (실행 때 불러옴)
    if (!sysFree) return false;
    static const GUID kIidTextDocument = {0x8CC497C0, 0xA1DF, 0x11CE, {0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D}};  // ITextDocument
    IUnknown* ole = nullptr;
    if (!SendMessageW(h, EM_GETOLEINTERFACE, 0, (LPARAM)&ole) || !ole) return false;
    ITextDocument* doc = nullptr;
    HRESULT hr = ole->QueryInterface(kIidTextDocument, (void**)&doc);
    ole->Release();
    if (FAILED(hr) || !doc) return false;
    bool ok = false;
    ITextRange* r = nullptr;
    if (SUCCEEDED(doc->Range(pos, pos + 1, &r)) && r) {
        ITextFont* f = nullptr;
        if (SUCCEEDED(r->GetFont(&f)) && f) {
            BSTR b = nullptr;
            if (SUCCEEDED(f->GetName(&b)) && b) { face = b; sysFree(b); ok = true; }
            f->Release();
        }
        r->Release();
    }
    doc->Release();
    return ok;
}
// h: 실패해서 비울 때 긴 글이면 새 칸으로 바꾸므로, 부르는 쪽의 칸 핸들도 함께 바뀜
static bool InsertGlyphRtf(HWND& h, const wstring& ins) {
    g_rtfAltered = false;
    HFONT bf = EditFontOf(h);
    if (!bf) return false;
    LOGFONTW lf = {};
    GetObjectW(bf, sizeof(lf), &lf);
    const auto& base = CoverageOf(bf);
    auto cp949 = [](const wchar_t* w, int n, std::string& out) {  // 정확히 바꿀 수 있을 때만
        char mb[8];
        BOOL bad = FALSE;
        int k = WideCharToMultiByte(949, WC_NO_BEST_FIT_CHARS, w, n, mb, sizeof(mb), nullptr, &bad);
        if (k <= 0 || bad) return false;
        out.append(mb, k);
        return true;
    };
    // 한글 음절·자모의 CP949 바이트 표 (처음 한 번만 만듦). 글자마다 변환 함수를 부르지 않아 큰 글에서 빠름 (결과 바이트는 같음)
    static std::vector<std::string> hanTab;
    if (hanTab.empty()) {
        hanTab.resize(0xD7A3 - 0xAC00 + 1 + 0x318E - 0x3131 + 1);
        size_t k = 0;
        for (wchar_t c = 0xAC00; c <= 0xD7A3; ++c) cp949(&c, 1, hanTab[k++]);
        for (wchar_t c = 0x3131; c <= 0x318E; ++c) cp949(&c, 1, hanTab[k++]);
    }
    auto hanBytes = [](wchar_t w) -> const std::string* {  // 바꿀 수 없으면 빈 글
        if (w >= 0xAC00 && w <= 0xD7A3) return &hanTab[w - 0xAC00];
        if (w >= 0x3131 && w <= 0x318E) return &hanTab[0xD7A3 - 0xAC00 + 1 + (w - 0x3131)];
        return nullptr;
    };
    std::string face;
    for (const wchar_t* p = lf.lfFaceName; *p; ++p) {
        if (*p == L';' || *p == L'{' || *p == L'}' || *p == L'\\') return false;
        if (*p < 0x80) { face += (char)*p; continue; }
        std::string mb;  // 한글 글꼴 이름: 워드패드와 같은 표준 표기 (\'xx, 한글 문자 집합)
        if (!cp949(p, 1, mb)) return false;
        for (unsigned char ch : mb) { char hx[8]; snprintf(hx, sizeof(hx), "\\'%02x", ch); face += hx; }
    }
    CHARFORMAT2W def = {};  // 빈 칸에 정해 둔 모양 (글자 크기·색)
    def.cbSize = sizeof(def);
    SendMessageW(h, EM_GETCHARFORMAT, SCF_DEFAULT, (LPARAM)&def);
    PARAFORMAT2 pf = {};  // 줄 간격 (줄 뒤 여백)
    pf.cbSize = sizeof(pf);
    SendMessageW(h, EM_GETPARAFORMAT, 0, (LPARAM)&pf);

    std::string body;
    body.reserve(ins.size() * 2 + 1024);
    std::wstring expect;  // 글 칸에 들어가야 할 글 (줄 끝은 CR 한 글자)
    expect.reserve(ins.size());
    std::vector<char> used(kFbCount, 0);
    int cur = -1;
    long firstFb = -1, firstBase = -1;
    int firstFbFont = -1;
    for (size_t i = 0; i < ins.size(); ++i) {
        wchar_t c = ins[i];
        if (c == L'\r' || c == L'\n') {
            if (c == L'\r' && i + 1 < ins.size() && ins[i + 1] == L'\n') ++i;
            body += "\\par\n";
            expect += L'\r';
            continue;
        }
        if (c == L'\t') { body += "\\tab "; expect += L'\t'; continue; }
        if (c < 0x20) return false;  // 그 밖의 제어 문자는 그대로 넣는 방식으로
        int f = -1;
        size_t len = 1;
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < ins.size() && ins[i + 1] >= 0xDC00 && ins[i + 1] <= 0xDFFF) {  // BMP 밖: 확장 한자 / 그림 문자
            len = 2;
            if (c >= 0xD840 && c <= 0xD87F) f = InstalledFace(L"SimSun");
            if (c >= 0xD83C && c <= 0xD83E) f = InstalledFace(L"Segoe UI Symbol");
        } else if (!SkipForGlyph(c) && !HasGlyph(base, c)) {
            for (int k = 0; k < kFbCount; ++k) {
                const auto* cv = FallbackCoverage(k);
                if (cv && HasGlyph(*cv, c)) { f = k; break; }
            }
        }
        if (f != cur) {
            body += f < 0 ? std::string("\\f0 ") : "\\f" + std::to_string(f + 1) + " ";
            cur = f;
            if (f >= 0) used[f] = 1;
        }
        if (f >= 0 && firstFb < 0) { firstFb = (long)expect.size(); firstFbFont = f; }
        if (f < 0 && firstBase < 0 && !SkipForGlyph(c)) firstBase = (long)expect.size();
        for (size_t u = 0; u < len; ++u) {
            wchar_t w = ins[i + u];
            if (w < 0x80) {
                if (w == L'\\' || w == L'{' || w == L'}') body += '\\';
                body += (char)w;
            } else {
                const std::string* hb = hanBytes(w);
                if (hb && !hb->empty()) body += *hb;
                else body += "\\u" + std::to_string((short)w) + " ";
            }
            expect += w;
        }
        i += len - 1;
    }
    if (firstFb < 0) return false;
    if (!expect.empty() && expect.back() == L'\r') body += "\\par\n";  // RTF의 마지막 문단 기호는 글 칸이 먹으므로, 글이 줄바꿈으로 끝나면 하나 더
    // 글자 크기: RTF는 반 포인트 단위라, 화면에서 지금과 같은 픽셀 크기가 되는 값을 고름 (글 전체 크기를 다시 맞추지 않아도 되게)
    int halfPt = (def.yHeight + 5) / 10;
    for (int d : {0, -1, 1, -2, 2})
        if (MulDiv((halfPt + d) * 10, g_dpi, 1440) == MulDiv(def.yHeight, g_dpi, 1440)) { halfPt += d; break; }
    std::string rtf = "{\\rtf1\\ansi\\ansicpg949\\deff0\\uc0{\\fonttbl{\\f0\\fnil\\fcharset129 " + face + ";}";
    for (int k = 0; k < kFbCount; ++k)
        if (used[k]) rtf += "{\\f" + std::to_string(k + 1) + "\\fnil\\fcharset" + std::to_string((int)kFallbackFonts[k].charset) + " " + std::string(kFallbackFonts[k].face, kFallbackFonts[k].face + wcslen(kFallbackFonts[k].face)) + ";}";  // 후보 이름은 모두 영문
    rtf += "}{\\colortbl;\\red" + std::to_string(GetRValue(def.crTextColor)) + "\\green" + std::to_string(GetGValue(def.crTextColor)) + "\\blue" +
           std::to_string(GetBValue(def.crTextColor)) + ";}\\pard\\sa" + std::to_string(pf.dySpaceAfter) +
           (pf.bLineSpacingRule == 4 && pf.dyLineSpacing > 0 ? "\\sl-" + std::to_string(pf.dyLineSpacing) + "\\slmult0" : std::string()) +
           "\\plain" + (lf.lfWeight >= FW_SEMIBOLD ? "\\b" : "") + "\\f0\\fs" +
           std::to_string(halfPt) + "\\cf1 " + body + "}";
    MEAS_MARK(L"   └ RTF 글 만들기 (" + meas::Num((long long)rtf.size()) + L"바이트)");
    RtfSrc src = {&rtf, 0};
    EDITSTREAM es = {(DWORD_PTR)&src, 0, RtfReadCb};
    SendMessageW(h, EM_STREAMIN, SF_RTF, (LPARAM)&es);
    MEAS_MARK(L"   └ 글 칸이 RTF 읽어 넣기");
    auto undo = [&]() {  // 실패: 비우고 원래 모양으로 (부르는 쪽이 보통 방식으로 다시 넣음)
        if ((h == g_src || h == g_dst) && RichLen(h) > 20000) {  // 긴 글은 지우는 일이 아주 느릴 수 있어 새 칸으로 바꿈 (여는 때와 같이)
            HWND& g = (h == g_src) ? g_src : g_dst;
            RecreateRich(g);
            h = g;
            SendMessageW(h, WM_SETREDRAW, FALSE, 0);
            SendMessageW(h, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
        } else {
            SETTEXTEX st = {ST_DEFAULT, 1200};
            SendMessageW(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)L"");
        }
        SendMessageW(h, WM_SETFONT, (WPARAM)bf, FALSE);
        ApplyEditLook(h);
        SendMessageW(h, WM_SETREDRAW, FALSE, 0);  // ApplyEditLook이 다시 그리기를 켜므로 넣는 동안은 다시 끔
        return false;
    };
    if (es.dwError) return undo();
    {
        std::wstring got = RawRichText(h, false);
        // 글 칸이 RTF를 읽으며 몇몇 글자를 버리는 일이 있음 (예: 깨진 글자 U+FFFD).
        // 버려진 글자만 그 자리에 선택 없이 다시 넣어 원본과 같게 맞춤. 그 밖의 다름은 예전처럼 실패
        if (got != expect && got.size() < expect.size() && expect.size() - got.size() <= 4096) {
            std::vector<std::pair<long, std::wstring>> miss;  // 결과 글 기준 위치, 빠진 글자
            size_t i = 0, j = 0;
            while (i < expect.size()) {
                if (j < got.size() && got[j] == expect[i]) { ++i; ++j; continue; }
                if (!miss.empty() && (size_t)miss.back().first + miss.back().second.size() == i) miss.back().second += expect[i];
                else miss.push_back({(long)i, std::wstring(1, expect[i])});
                ++i;
            }
            if (j == got.size() && !miss.empty()) {
                ITextDocument* doc = TomDocOf(h);
                bool ok = doc != nullptr;
                {
                    RoUnlock unlock(h);
                    for (size_t k = 0; ok && k < miss.size(); ++k) ok = TomInsert(doc, miss[k].first, miss[k].second);  // 앞에서부터: 앞 자리를 채우면 뒤 위치가 결과 기준과 같아짐
                }
                if (doc) doc->Release();
                if (ok) got = RawRichText(h, false);
                MEAS_MARK(L"   └ RTF가 빠뜨린 글자 " + std::to_wstring(miss.size()) + L"곳 채우기" + (ok ? L"" : L" (못 함)"));
            }
        }
        if (got != expect) {
            // 글 칸이 받지 않는 글자(예: 깨진 글자 U+FFFD)는 어떤 방법으로 넣어도 빈칸 등으로 바뀜.
            // 길이가 같고 바뀐 곳이 적으면 받아들임: 화면만 다르고, 원래 글자는 부르는 쪽이 따로 들고 있다가 저장·복사·찾기에 씀
            size_t diff = 0;
            if (got.size() == expect.size())
                for (size_t k = 0; k < got.size() && diff <= 4096; ++k) if (got[k] != expect[k]) ++diff;
            if (got.size() != expect.size() || diff > 4096) return undo();
            g_rtfAltered = true;
            MEAS_MARK(L"   └ 글 칸이 표시만 바꾼 글자 " + std::to_wstring(diff) + L"곳: 원래 글자는 따로 보관");
        }
    }
    MEAS_MARK(L"   └ 넣은 글이 원본과 같은지 확인 (" + meas::Num((long long)expect.size()) + L"자)");
    auto fmtAt = [&](long pos) {
        CHARRANGE pr = {pos, pos + 1};
        SendMessageW(h, EM_EXSETSEL, 0, (LPARAM)&pr);
        CHARFORMAT2W c = {};
        c.cbSize = sizeof(c);
        SendMessageW(h, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&c);
        return c;
    };
    // 처음 다른 글꼴 글자: 글 뒤쪽에 있을 수 있으므로 선택을 옮기지 않고 글꼴만 물음 (못 하면 예전처럼 선택해서)
    std::wstring fbFace;
    bool viaTom = FaceAtNoSel(h, firstFb, fbFace);
    CHARFORMAT2W a = {};
    if (!viaTom) { a = fmtAt(firstFb); fbFace = a.szFaceName; }
    MEAS_MARK(L"   └ 처음 다른 글꼴 글자의 글꼴 확인 (글의 " + std::to_wstring(expect.empty() ? 0 : (int)((double)firstFb * 100 / expect.size())) + L"% 지점, " + (viaTom ? L"선택 없이)" : L"선택해서)"));
    if (lstrcmpiW(fbFace.c_str(), kFallbackFonts[firstFbFont].face) != 0) return undo();
    if (firstBase >= 0) {
        CHARFORMAT2W b = fmtAt(firstBase);
        MEAS_MARK(L"   └ 처음 보통 글자의 글꼴 확인 (글의 " + std::to_wstring(expect.empty() ? 0 : (int)((double)firstBase * 100 / expect.size())) + L"% 지점)");
        if (lstrcmpiW(b.szFaceName, lf.lfFaceName) != 0) return undo();
        // 글자 크기·색은 글 전체에 같게 넣었으므로(다른 글꼴 글자는 글꼴만 바뀜) 앞쪽 보통 글자로 확인
        if (viaTom) a = b;
    } else if (viaTom) {
        a = fmtAt(firstFb);  // 보통 글자가 없는 글: 다른 글꼴 글자가 맨 앞쪽
    }
    if (MulDiv(a.yHeight, g_dpi, 1440) != MulDiv(def.yHeight, g_dpi, 1440) || a.crTextColor != def.crTextColor ||
        (a.dwEffects & CFE_AUTOCOLOR) != (def.dwEffects & CFE_AUTOCOLOR)) {
        CHARFORMAT2W fix = {};  // (드묾) 화면 크기·색이 다르면 크기·색만 맞춤 (글꼴은 그대로)
        fix.cbSize = sizeof(fix);
        fix.dwMask = CFM_SIZE | CFM_COLOR;
        fix.yHeight = def.yHeight;
        fix.crTextColor = def.crTextColor;
        fix.dwEffects = def.dwEffects & CFE_AUTOCOLOR;
        SendMessageW(h, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&fix);
        MEAS_MARK(L"   └ 글 전체 크기·색 다시 맞추기 (드문 경우)");
    }
    return true;
}
static void SetRichText(HWND h, const wstring& s) {
    if (h == g_dst) ++g_rpTextSerial;  // 로딩 중 EN_CHANGE가 억제돼도 검색 캐시를 무효화
#ifdef MEASURE
    const wstring mp = h == g_src ? L"[원본 칸] " : h == g_dst ? L"[결과 칸] " : L"[다른 칸] ";
    MEAS_MARK(mp + L"글 넣기 전 준비");
#endif
    if (h == g_src || h == g_dst) {
        HWND& g = (h == g_src) ? g_src : g_dst;
        if (RichLen(g) > 20000) RecreateRich(g);
        h = g;
    }
    MEAS_MARK(mp + L"예전 글 칸 바꾸기(새 칸 만들기)");
    g_loading = true;
    SendMessageW(h, WM_SETREDRAW, FALSE, 0);
    SETTEXTEX st = {ST_DEFAULT, 1200};
    // 글꼴에 없는 글자(간체자 등)가 있는 글만 서식 텍스트 방식으로 열어 그 글자에만 다른 글꼴을 지정함 (보통 글은 예전과 똑같이)
    // "{\rtf"로 시작하는 글은 서식으로 읽히지 않게 늘 일반 텍스트 방식
    bool needFb = (h == g_src || h == g_dst) && FontLacksGlyphs(EditFontOf(h), s) && _wcsnicmp(s.c_str(), L"{\\rtf", 5) != 0;
    MEAS_MARK(mp + L"글꼴에 없는 글자 검사");
    if (!s.empty()) MEAS_NOTE(mp + L"글꼴에 없는 글자: " + (needFb ? L"있음" : L"없음 → 보통 방식"));
    if (h == g_src || h == g_dst) SetAutoFont(h, false);  // 예전과 같이 자동 글꼴 바꿈은 끔
    if (h == g_src || h == g_dst) {  // 빈 상태에서 모양(색·줄 간격)을 정한 뒤 글을 넣음: 긴 글을 다시 배치하지 않아 빠름
        SendMessageW(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)L"");
        if (needFb != IsRichMode(h)) {  // 방식은 빈 칸에서만 바꿀 수 있음
            SendMessageW(h, EM_EMPTYUNDOBUFFER, 0, 0);
            SendMessageW(h, EM_SETTEXTMODE, (needFb ? TM_RICHTEXT : TM_PLAINTEXT) | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
            SendMessageW(h, WM_SETFONT, (WPARAM)EditFontOf(h), FALSE);
        }
        ApplyEditLook(h);
        g_loading = true;
        SendMessageW(h, WM_SETREDRAW, FALSE, 0);
    }
    MEAS_MARK(mp + L"빈 칸에 모양(색·줄 간격) 정하기");
    DispMap* dm = DmOf(h);
    wstring disp;
    if (dm) {
        dm->on = false;
        for (size_t i = 0; h == g_dst && i < s.size(); ++i)  // 원본 칸은 원문 그대로 보여 줌 (결과 칸만 바꿔 보임)
            if (DispSubst(s, i)) { if (!dm->on) { disp = s; dm->on = true; } disp[i] = 0x200B; }
        dm->stash.clear();
        if (dm->on) { dm->orig = s; dm->disp = disp; }
        else { dm->orig.clear(); dm->disp.clear(); }
    }
    MEAS_MARK(mp + L"보이지 않는 서식 문자 표시용 바꿈");
    if (dm && dm->on) MEAS_NOTE(mp + L"보이지 않는 서식 문자(U+200C 등): 있음 → 표시용 사본 만들고 넣은 뒤 다시 확인");
    bool rtfDone = false;  // 글꼴 지정이 들어간 글로 한 번에 넣었는지
    {
        bool os = g_syncing; g_syncing = true;
        if (needFb) rtfDone = InsertGlyphRtf(h, dm && dm->on ? disp : s);
        g_syncing = os;
    }
    if (needFb) MEAS_MARK(mp + L"서식(RTF) 방식으로 글 넣기" + (rtfDone ? wstring() : wstring(L" (실패)")));
    if (rtfDone && g_rtfAltered && dm && !dm->on) {  // 화면 글자가 원래 글과 다름: 원래 글을 따로 들고 있음 (저장·복사·찾기는 원래 글자)
        wstring cur = RawRichText(h);
        if (cur.size() == s.size()) { dm->on = true; dm->orig = s; dm->disp = cur; dm->stash.clear(); }
    }
    if (!rtfDone) SendMessageW(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)(dm && dm->on ? disp.c_str() : s.c_str()));
    if (!rtfDone) MEAS_MARK(mp + L"글 넣기 (" + meas::Num((long long)s.size()) + L"자)");
    if (dm && dm->on) {  // 칸이 글을 바꿔 넣었으면: 길이가 같으면 표시 글만 맞추고, 다르면 바꿈 없이 원래 글을 넣음
        wstring cur = RawRichText(h);
        if (cur != dm->disp) {
            if (cur.size() == dm->disp.size()) dm->disp = cur;
            else {
                dm->on = false; dm->orig.clear(); dm->disp.clear();
                SendMessageW(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)s.c_str());
                rtfDone = false;
            }
        }
        MEAS_MARK(mp + L"넣은 글 다시 꺼내 확인");
    }
    if (needFb && !rtfDone) {
        // (한 번에 넣기를 못 했을 때) 없는 글자 묶음마다 글꼴을 지정. 이것도 못 하면 Windows 자동 글꼴 바꿈으로 다시 넣음
        bool os = g_syncing; g_syncing = true;
        if (!ApplyGlyphFallback(h) && RichLen(h) <= kHugeRich) {  // 큰 글은 이미 들어간 일반 글을 그대로 둠 (다시 넣으면 멈출 수 있음)
            std::wstring cur = RawRichText(h);
            MEAS_MARK(mp + L"없는 글자에 글꼴 하나씩 지정 (못 함)");
            // 묶음마다 지정도 못 했으면 Windows 자동 글꼴 바꿈으로 다시 넣음
            // 긴 글을 지우는 일은 아주 느릴 수 있으므로, 비울 때는 여는 때와 같이 새 칸으로 바꿈
            if (h == g_src || h == g_dst) {
                HWND& g = (h == g_src) ? g_src : g_dst;
                if (RichLen(g) > 20000) {
                    RecreateRich(g);
                    h = g;
                    SendMessageW(h, WM_SETREDRAW, FALSE, 0);
                    SendMessageW(h, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
                    SendMessageW(h, WM_SETFONT, (WPARAM)EditFontOf(h), FALSE);
                    SetAutoFont(h, false);
                    ApplyEditLook(h);
                    SendMessageW(h, WM_SETREDRAW, FALSE, 0);
                } else {
                    SendMessageW(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)L"");
                }
            }
            SetAutoFont(h, true);
            SendMessageW(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)cur.c_str());
        }
        g_syncing = os;
        MEAS_MARK(mp + L"없는 글자에 글꼴 하나씩 지정");
    }
    if (h == g_src || h == g_dst) g_rtfIn[h == g_dst ? 1 : 0] = rtfDone;
    SendMessageW(h, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(h, EM_SETSEL, 0, 0);
    SendMessageW(h, EM_SCROLLCARET, 0, 0);
    SendMessageW(h, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(h, nullptr, TRUE);
    g_loading = false;
    MEAS_MARK(mp + L"마무리(커서를 맨 앞으로)");
}
// 테마를 바꿀 때 글자색 바꾸기. 다른 글꼴이 섞인 글(한 번에 넣기로 연 글)은 글꼴 구간이 많아 글 전체에 색을 다시 칠하면 느리므로,
// 빈 칸에 새 모양을 정한 뒤 지금 글을 새 색으로 한 번에 다시 넣음 (글·보던 위치·선택은 그대로)
static void RecolorEdit(HWND h) {
    if (!h) return;
    if (!(h == g_src || h == g_dst) || !g_rtfIn[h == g_dst ? 1 : 0] || !IsRichMode(h) || RichLen(h) == 0) { ApplyEditLook(h); return; }
    bool ol = g_loading, os = g_syncing;
    g_loading = true; g_syncing = true;  // 바뀜·선택 알림 무시
    wstring cur = RawRichText(h, false);
    long top = TopChar(h);
    CHARRANGE cr; SendMessageW(h, EM_EXGETSEL, 0, (LPARAM)&cr);
    SETTEXTEX st = {ST_DEFAULT, 1200};
    if (RichLen(h) > 20000) {  // 긴 글은 여는 때와 같이 지우는 대신 새 칸으로 바꿈
        HWND& g = (h == g_src) ? g_src : g_dst;
        RecreateRich(g);
        h = g;
        SendMessageW(h, WM_SETREDRAW, FALSE, 0);
        SendMessageW(h, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
        SendMessageW(h, WM_SETFONT, (WPARAM)EditFontOf(h), FALSE);
    } else {
        SendMessageW(h, WM_SETREDRAW, FALSE, 0);
        SendMessageW(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)L"");
    }
    ApplyEditLook(h);
    g_loading = true; g_syncing = true;
    SendMessageW(h, WM_SETREDRAW, FALSE, 0);
    if (!InsertGlyphRtf(h, cur)) {  // (드묾) 못 넣으면 여는 때와 같은 차례로
        g_rtfIn[h == g_dst ? 1 : 0] = false;
        SendMessageW(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)cur.c_str());
        if (!ApplyGlyphFallback(h) && RichLen(h) <= kHugeRich) {
            SetAutoFont(h, true);
            SendMessageW(h, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)cur.c_str());
        }
    }
    SendMessageW(h, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(h, EM_EXSETSEL, 0, (LPARAM)&cr);
    ScrollToChar(h, top);
    SendMessageW(h, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(h, nullptr, TRUE);
    g_loading = ol; g_syncing = os;
}

// ---------------------------------------------------------------------------
// 위치 연동
struct CpConv {  // u32 인덱스 <-> RichEdit 글자 위치
    std::vector<int> pre;  // pre[i] = i 앞의 보조평면 글자 수 (없으면 비어 있음)
    void build(const U32& t) {
        pre.clear();
        bool any = false;
        for (char32_t c : t) if (c >= 0x10000) { any = true; break; }
        if (!any) return;
        pre.resize(t.size() + 1);
        int k = 0;
        for (size_t i = 0; i < t.size(); ++i) { pre[i] = k; if (t[i] >= 0x10000) k++; }
        pre[t.size()] = k;
    }
    int toCp(int i) const { return pre.empty() ? i : i + pre[i]; }
    int toIdx(int cp) const {
        if (pre.empty()) return cp;
        int lo = 0, hi = (int)pre.size() - 1;
        while (lo < hi) { int mid = (lo + hi + 1) / 2; if (mid + pre[mid] <= cp) lo = mid; else hi = mid - 1; }
        return lo;
    }
};
static CpConv g_cvSrc, g_cvOut;

static void BuildMaps() {
    g_srcToOut.assign(g_text.size() + 1, -1);
    for (size_t i = 0; i < g_outToSrc.size(); ++i) {
        int sidx = g_outToSrc[i];
        if (sidx >= 0 && sidx <= (int)g_text.size() && g_srcToOut[sidx] < 0) g_srcToOut[sidx] = (int)i;
    }
    int next = (int)g_out.size();
    for (int j = (int)g_srcToOut.size() - 1; j >= 0; --j) {
        if (g_srcToOut[j] < 0) g_srcToOut[j] = next; else next = g_srcToOut[j];
    }
    g_cvSrc.build(g_text);
    g_cvOut.build(g_out);
}

static int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// from 창에서 fromCp 줄이 보이던 높이에 맞춰 to 창의 toCp 줄이 오도록 스크롤
static void AlignScroll(HWND from, int fromCp, HWND to, int toCp) {
    int lf = (int)SendMessageW(from, EM_EXLINEFROMCHAR, 0, fromCp);
    int ff = (int)SendMessageW(from, EM_GETFIRSTVISIBLELINE, 0, 0);
    int lt = (int)SendMessageW(to, EM_EXLINEFROMCHAR, 0, toCp);
    int ft = (int)SendMessageW(to, EM_GETFIRSTVISIBLELINE, 0, 0);
    int offset = lf - ff;
    RECT rc; SendMessageW(to, EM_GETRECT, 0, (LPARAM)&rc);
    TEXTMETRICW tm = {};
    HDC dc = GetDC(to); HGDIOBJ old = SelectObject(dc, g_edFont); GetTextMetricsW(dc, &tm); SelectObject(dc, old); ReleaseDC(to, dc);
    int visible = tm.tmHeight > 0 ? (rc.bottom - rc.top) / tm.tmHeight : 20;
    if (offset < 0 || offset >= visible) offset = visible / 3;
    int want = lt - offset;
    if (want < 0) want = 0;
    SendMessageW(to, EM_LINESCROLL, 0, want - ft);
}

static void SelectIn(HWND h, int cpA, int cpB) {
    CHARRANGE cr = {cpA, cpB};
    SendMessageW(h, EM_EXSETSEL, 0, (LPARAM)&cr);
}

// 결과 칸을 고친 뒤에도 연동 (v2.5.7): 고친 글을 먼저 정리 결과·위치 표에 옮김.
// 결과 칸에서 글을 치는 중(키보드로 커서가 움직임)에는 옮기지 않음 — 글자마다 글 전체를 훑지 않게
static void EditCommit();
static bool SrcHeld();  // 원본 칸을 고쳤지만 다시 정리는 미뤄 둠 (위치 표가 지금 원본과 맞지 않음)
static bool SyncReady(bool fromDst = false) {
    if (g_reading || !Checked(g_chkSync) || g_syncing || g_loading || g_srcPending || SrcHeld()) return false;
    if (g_editPending) {
        if (fromDst && GetKeyState(VK_LBUTTON) >= 0 && GetKeyState(VK_RBUTTON) >= 0) return false;
        EditCommit();
    }
    return !g_out.empty() && g_srcToOut.size() == g_text.size() + 1 && g_outToSrc.size() == g_out.size();
}

// 원본에서 클릭/선택 -> 결과의 해당 부분 선택 + 같은 높이로 스크롤
static void SyncFromSrc(const CHARRANGE& r) {
    if (!SyncReady()) return;
    int n = (int)g_text.size();
    int sA = Clamp(g_cvSrc.toIdx(r.cpMin), 0, n);
    int sB = Clamp(g_cvSrc.toIdx(r.cpMax), 0, n);
    int oA, oB;
    if (sA == sB) {
        // 줄 끝을 클릭하면 커서가 줄바꿈 위치에 있으므로 그 줄의 마지막 글자로 봄
        if (sA > 0 && (sA >= n || g_text[sA] == '\n') && g_text[sA - 1] != '\n') --sA;
        // 클릭만 했으면 결과 쪽 문단 전체를 표시
        int o = Clamp(g_srcToOut[sA], 0, (int)g_out.size());
        if (o < (int)g_out.size() && g_out[o] == '\n') { while (o < (int)g_out.size() && g_out[o] == '\n') ++o; }
        oA = o; oB = o;
        while (oA > 0 && g_out[oA - 1] != '\n') --oA;
        while (oB < (int)g_out.size() && g_out[oB] != '\n') ++oB;
    } else {
        oA = Clamp(g_srcToOut[sA], 0, (int)g_out.size());
        oB = Clamp(g_srcToOut[sB > 0 ? sB - 1 : 0] + 1, oA, (int)g_out.size());
    }
    g_syncing = true;
    SelectIn(g_dst, g_cvOut.toCp(oA), g_cvOut.toCp(oB));
    AlignScroll(g_src, r.cpMin, g_dst, g_cvOut.toCp(oA));
    g_syncing = false;
}

// 결과에서 클릭/선택 -> 원본의 해당 부분 선택 + 같은 높이로 스크롤
static void SyncFromDst(const CHARRANGE& r) {
    if (!SyncReady(true)) return;
    int n = (int)g_out.size();
    if (n == 0) return;
    int oA = Clamp(g_cvOut.toIdx(r.cpMin), 0, n - 1);
    int oB = Clamp(g_cvOut.toIdx(r.cpMax), 0, n);
    if (oA == oB || oB <= oA) {
        while (oA < n && g_out[oA] == '\n' && (oA == 0 || g_out[oA - 1] == '\n')) ++oA;  // 빈 줄이면 다음 문단
        if (oA >= n) return;
        oB = oA;
        while (oA > 0 && g_out[oA - 1] != '\n') --oA;
        while (oB < n && g_out[oB] != '\n') ++oB;
        if (oA == oB) return;
    }
    int sA = Clamp(g_outToSrc[oA], 0, (int)g_text.size());
    int sB = Clamp(g_outToSrc[oB - 1] + 1, sA, (int)g_text.size());
    g_syncing = true;
    SelectIn(g_src, g_cvSrc.toCp(sA), g_cvSrc.toCp(sB));
    AlignScroll(g_dst, r.cpMin, g_src, g_cvSrc.toCp(sA));
    g_syncing = false;
}

// ---------------------------------------------------------------------------
static RECT g_rcStatus, g_rcHeader;
static void Layout();

static bool g_statusOk = false;      // 상태줄 글을 초록색(완료)으로
static bool g_savedFlash = false;    // [저장] 버튼을 잠깐 "저장됨"으로
static wstring g_lastSaved;          // 이번에 이 프로그램이 저장한 파일 (다시 저장할 때는 묻지 않음)
static void SetStatus(const wstring& msg) {
    g_statusMsg = msg;
    g_statusOk = false;
    InvalidateRect(g_hwnd, &g_rcStatus, FALSE);
}

static void UpdateTitle() {
    wstring t = wstring(L"야문 클린리더 ") + kVersion;
#ifdef MEASURE
    t += L" [측정판]";
#endif
    if (!g_path.empty()) t = g_path + L" - " + t;  // 제목 표시줄에는 전체 위치
    SetWindowTextW(g_hwnd, t.c_str());
    InvalidateRect(g_hwnd, &g_rcHeader, FALSE);
}

// ---------------------------------------------------------------------------
// 큰 글: 화면에는 앞부분만, 정리·저장은 전체
static bool g_preview = false;       // 화면에 앞부분만 보이는 중
static size_t g_prevSrcEnd = 0;      // 원본 칸에 보이는 글자 수
static size_t g_prevOutEnd = 0;      // 결과 칸(정리 모드)에 보이는 글자 수 (앞부분만 보일 때)
static std::vector<wstring> g_mergeFiles;  // 여러 파일을 합쳐 연 경우 그 파일들 (g_path는 가상의 이름)
static std::vector<size_t> g_mergeBounds;  // 합친 글에서 각 파일이 시작하는 위치 (파일마다 따로 판단해 정리)
static bool g_epub = false;                 // 지금 글이 EPUB 전자책에서 꺼낸 글
static const U32 kMergeSep = U"\n\n\n";   // 합칠 때 파일 사이

// 합친 글은 파일마다 형식(빈 줄, 고정폭 등)이 다를 수 있으므로 파일별로 정리해 이어 붙임
static std::atomic<int> g_progDone{0}, g_progTotal{0};  // 뒤에서 정리하는 중 진행 (합친 글: 끝낸 파일 수 / 전체)
static U32 TidyParts(const U32& text, const std::vector<size_t>& bounds, const TidyOptions& o, TidyReport* rep, std::vector<int>* map) {
    if (bounds.size() < 2) return TidyProcess(text, o, rep, map);
    U32 out;
    TidyReport sum;
    if (map) map->clear();
    for (size_t k = 0; k < bounds.size(); ++k) {
        size_t a = bounds[k], b = k + 1 < bounds.size() ? bounds[k + 1] - kMergeSep.size() : text.size();
        if (a > text.size()) break;
        if (o.splitMode == 2 && k + 1 < bounds.size()) {
            b = bounds[k + 1];
            if (b <= text.size() && b >= a + kMergeSep.size() && text.compare(b - kMergeSep.size(), kMergeSep.size(), kMergeSep) == 0)
                b -= kMergeSep.size();
        }
        if (b > text.size() || b < a) b = text.size();
        TidyReport r;
        std::vector<int> m;
        U32 part = TidyProcess(text.substr(a, b - a), o, &r, map ? &m : nullptr);
        g_progDone.fetch_add(1);
        if (o.splitMode != 2)
            while (!part.empty() && part.back() == '\n') { part.pop_back(); if (map && !m.empty()) m.pop_back(); }
        bool originalSep = k > 0 && a >= bounds[k - 1] + kMergeSep.size() &&
                           text.compare(a - kMergeSep.size(), kMergeSep.size(), kMergeSep) == 0;
        if (o.splitMode == 2 ? originalSep : !out.empty()) {
            for (size_t q = 0; q < kMergeSep.size(); ++q) { out += '\n'; if (map) map->push_back((int)a); }
        }
        out += part;
        if (map) for (int v : m) map->push_back(v + (int)a);
        sum.inLines += r.inLines; sum.textLines += r.textLines; sum.outParas += r.outParas;
        sum.doubleSpaced |= r.doubleSpaced; sum.listLike |= r.listLike; if (r.wrapWidth) { sum.wrapWidth = r.wrapWidth; sum.wrapCut = r.wrapCut; }
        sum.indentMarks |= r.indentMarks; sum.joined |= r.joined; sum.longestLine = std::max(sum.longestLine, r.longestLine);
        sum.spaceFixes += r.spaceFixes; sum.pageNumLines += r.pageNumLines; sum.htmlFixes += r.htmlFixes; sum.letterSpaced |= r.letterSpaced;
        sum.wideGapBreaks += r.wideGapBreaks; sum.junkLines += r.junkLines; sum.charFixes += r.charFixes; sum.replaceHits += r.replaceHits;
        sum.jamoFixes += r.jamoFixes; sum.chapterBreaks += r.chapterBreaks; sum.titleFixes += r.titleFixes; sum.mdFixes += r.mdFixes; sum.sceneBreaks += r.sceneBreaks; sum.unevenGaps |= r.unevenGaps;
    }
    if (o.splitMode != 2) {
        out += '\n';
        if (map) map->push_back((int)text.size());
    }
    if (rep) *rep = sum;
    return out;
}
static bool g_busy = false, g_again = false;  // 뒤에서 정리하는 중 / 끝나면 다시 정리
static int g_gen = 0;
#define WM_APP_PROCDONE (WM_APP + 20)
#define WM_APP_ENDSAVE (WM_APP + 21)    // Windows 종료를 멈춘 뒤 저장할지 묻기
#define WM_APP_OPENFILES (WM_APP + 22)  // 다시 실행해 넘어온 파일 열기
#define WM_APP_TTS (WM_APP + 24)        // 음성을 만드는 프로세스의 답 (v2.11.0)
#define WM_APP_ADVWARN (WM_APP + 23)    // 켤 때 고급 설정에 잘못된 값이 있었음: 창이 뜬 뒤 알림
static const ULONG_PTR kOpenFilesMagic = 0x59435231;  // "YCR1"
static const wchar_t* kWndClass = L"TextTidyWnd";
// 앞으로 가져오기 (최소화돼 있으면 되살림). 보조 창이 열려 있으면 그 창을.
static void BringToFront() {
    if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
    HWND pop = GetLastActivePopup(g_hwnd);
    SetForegroundWindow(pop ? pop : g_hwnd);
}

static size_t PreviewCut(const U32& t, size_t want) {
    if (t.size() <= want) return t.size();
    size_t cut = want, lim = std::min(t.size(), want + 20000);
    while (cut < lim && t[cut] != '\n') ++cut;  // 줄 끝에서 자름 (아주 긴 줄이면 그냥 자름)
    return cut < lim ? cut : want;
}
static wstring PreviewNote(size_t total) {
    return L"\r\n\r\n──────  여기까지 미리보기 · 전체 약 " + std::to_wstring((total + 5000) / 10000) +
           L"만 자는 저장할 때 모두 정리됩니다  ──────\r\n";
}
// 원본 칸 채우기
// 읽기 모드에서는 원본 칸이 보이지 않으므로 비워만 두고, 정리 모드로 바꿀 때 채움 (큰 글을 여는 시간 단축)
static bool g_srcStale = false;  // 원본 칸을 아직 채우지 않음 (읽기 모드에서 연 글)
static void FillSource() {
    wstring w = U32ToW(g_preview ? g_text.substr(0, g_prevSrcEnd) : g_text, true);
    if (g_preview) w += PreviewNote(g_text.size());
    SetRichText(g_src, w);
    g_srcStale = false;
}
static void AutoStop(const wchar_t* why);
static void ShowSource() {
    SaveReadPos();      // 앞 글의 읽던 곳
    AutoStop(nullptr);  // 새 글: 자동 넘김은 멈춤
    g_newDoc = true;
    g_readEdit = false; g_editPending = false;  // 새 글: 수정 모드는 끔 (앞 글의 고친 내용은 이미 묻고 넘어옴)
    g_srcEdited = false; g_resultOnly = false;
    g_docUndo.armed = false;                    // 새 글: [붙여넣기]·[지우기] 되돌리기는 없어짐 (붙여넣기는 이 뒤에 다시 켬)
    if (g_btnEdit) InvalidateRect(g_btnEdit, nullptr, FALSE);
    g_preview = g_text.size() > kPreviewChars + kPreviewChars / 4;
    g_prevSrcEnd = g_preview ? PreviewCut(g_text, kPreviewChars) : g_text.size();
    if (g_reading) {
        SetRichText(g_src, L"");
        g_srcStale = !g_text.empty();
    } else {
        FillSource();
    }
    SendMessageW(g_src, EM_SETREADONLY, g_preview ? TRUE : FALSE, 0);
    SendMessageW(g_dst, EM_SETREADONLY, (g_preview || g_reading) ? TRUE : FALSE, 0);
}

struct ProcJob {
    std::shared_ptr<U32> text;
    std::vector<size_t> bounds;
    TidyOptions o;
    paragraph_restore::Mode restore = paragraph_restore::Mode::Off;
    paragraph_restore::Stats restoreStats;
    int gen = 0;
    U32 out;
    std::vector<int> map;
    TidyReport r;
    long long ms = 0;
    long long srcChars = 0, outChars = 0;  // 칸 머리에 보일 글자 수 (공백·줄바꿈·보이지 않는 글자 빼고) (v2.5.8)
};
// 글자 수: 띄어쓰기·줄바꿈·보이지 않는 글자는 세지 않음 (정리는 이것들만 바꾸므로 원본과 결과의 글자 수가 보통 같음)
static bool IsInvisibleCh(char32_t u);
static long long CountChars(const U32& t) {
    long long n = 0;
    for (char32_t c : t) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x3000 || c == 0xA0 || c == 0x0B || c == 0x0C) continue;
        if (IsInvisibleCh(c)) continue;
        n++;
    }
    return n;
}
// 1234567 -> "1,234,567"
static wstring Thousands(long long v) {
    wstring d = std::to_wstring(v < 0 ? -v : v), r;
    for (size_t i = 0; i < d.size(); ++i) { if (i && (d.size() - i) % 3 == 0) r += L','; r += d[i]; }
    return v < 0 ? L"-" + r : r;
}
static void AfterTextChange();

// 결과 창의 맨 위 글자 위치
static long GlobalTop() { return TopChar(g_dst); }
static void GoToGlobal(long idx) { ScrollToChar(g_dst, idx < 0 ? 0 : idx); }
// 결과 창에 글 넣기: 보통은 전체, 큰 글은 정리 모드에서 앞부분만 (읽기 모드는 큰 글도 처음부터 끝까지 한 번에)
static void ShowResultText() {
    if (!g_preview || g_reading) {
        wstring w = U32ToW(g_out, true);
        MEAS_MARK(L"결과 글을 화면용 글자로 바꾸기");
        SetRichText(g_dst, w);
    } else {
        size_t oc = g_prevSrcEnd < g_srcToOut.size() ? (size_t)g_srcToOut[g_prevSrcEnd] : g_out.size();
        if (oc > g_out.size()) oc = g_out.size();
        size_t lim = std::min(g_out.size(), oc + 20000);
        while (oc < lim && g_out[oc] != '\n') ++oc;
        g_prevOutEnd = oc;
        SetRichText(g_dst, U32ToW(g_out.substr(0, oc), true) + PreviewNote(g_out.size()));
    }
}
// 결과 창에서 고친 내용을 저장했는지 (v2.4.6): 마지막으로 저장한 결과와 같으면 "저장함"
static bool g_savedValid = false;
static unsigned long long g_savedHash = 0;
static void ForgetSaved() { g_savedValid = false; g_savedHash = 0; }
static bool HasUnsavedEdits();
static bool SavedIsScreen();  // 마지막으로 저장한 글이 지금 결과 칸 글과 같은가 (고친 글을 옮기지 않고 봄)
// 저장해 둔 고친 내용이 다시 정리로 화면에서 없어졌을 때 상태줄에 덧붙일 안내 (v2.5.7)
static wstring g_dropNote;
static void FinishReprocess(ProcJob& j) {
    long keepTop = g_newDoc ? -1 : GlobalTop(), keepOutLen = (long)g_out.size();
    // 결과 칸에서 고친 글(읽기 모드 수정·목차 삽입·바꾸기)이 새 정리 결과로 바뀜 (저장하지 않은 것은 이미 묻고 넘어옴)
    // (읽기 모드에서 고친 내용은 원본에도 들어가 있어 새 결과에도 남음: 결과에만 있던 고친 내용만 없어짐)
    const bool dropEdits = g_resultOnly && g_dstDirty && !g_newDoc;
    const bool savedEdits = dropEdits && !g_lastSaved.empty() && g_savedValid && SavedIsScreen();  // 고친 글 그대로 저장해 둠
    g_resultOnly = false;
    g_out.swap(j.out);
    g_outToSrc.swap(j.map);
    SeriesFor(g_out);  // 반복 회차 모양 (v2.6.1)
    g_editPending = false;  // 새 정리 결과가 화면 글을 대신함
    ++g_chgResGen;  // 바뀐 곳 표시: 새 위치 표
    const TidyReport& r = j.r;
    const TidyOptions& o = j.o;
    BuildMaps();
    MEAS_MARK(L"원본↔결과 위치 표 만들기");
    long newLen = (long)g_out.size();
    auto scaled = [&](long idx, long oldLen) { return (oldLen > 0 && oldLen != newLen) ? (long)((double)idx * newLen / oldLen) : idx; };
    bool restoring = g_newDoc && g_wantIdx > 0;
    long target = restoring ? scaled(g_wantIdx, g_wantLen) : keepTop > 0 ? scaled(keepTop, keepOutLen) : 0;
    ShowResultText();
    g_dstDirty = false;
    MEAS_NOTE(L"글자 수: 원문 " + meas::Num((long long)g_text.size()) + L"자 → 결과 " + meas::Num((long long)g_out.size()) + L"자" +
              (g_preview && !g_reading ? L" (정리 모드: 앞부분만 화면에)" : L" (화면에 전체)"));

    g_metaSrc = g_epub ? wstring(L"EPUB") : wstring(kEncName[g_enc]);
    {   // 연 파일의 크기 (여러 파일을 합쳐 열었으면 합친 크기, 붙여넣은 글은 없음)
        long long bytes = 0;
        auto add = [&](const wstring& f) {
            WIN32_FILE_ATTRIBUTE_DATA fa;
            if (GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &fa)) bytes += ((long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        };
        if (!g_mergeFiles.empty()) for (auto& f : g_mergeFiles) add(f);
        else if (!g_path.empty()) add(g_path);
        g_sizeText = bytes > 0 ? SizeText(bytes) : wstring();
        if (bytes > 0) g_metaSrc += L"  ·  " + g_sizeText;
    }
    g_metaSrc += L"  ·  " + Thousands(j.srcChars) + L"자  ·  " + Thousands(r.inLines) + L"줄";
    g_metaDst = Thousands(j.outChars) + L"자  ·  " + Thousands(r.outParas) + L"문단  ·  " +
                (j.ms >= 1000 ? std::to_wstring(j.ms / 1000) + L"." + std::to_wstring(j.ms % 1000 / 100) + L"초" : std::to_wstring(j.ms) + L"ms");
    if (g_preview) { g_metaSrc += L"  ·  앞부분만 표시"; g_metaDst += L"  ·  저장은 전체"; }  // 크기가 함께 보이므로 "큰 파일이라"는 줄임
    g_chips.clear();
    if(j.restore!=paragraph_restore::Mode::Off){
        g_chips.push_back(L"문단 복구");
        g_chips.push_back(std::to_wstring(j.restoreStats.edits)+L"곳 변경");
        if(j.restoreStats.unsupported)g_chips.push_back(L"지원되지 않는 구간 원문 보존");
        if(j.restoreStats.rejected)g_chips.push_back(L"검증 실패 구간 원문 보존");
    }
    if (!g_mergeFiles.empty()) g_chips.push_back(std::to_wstring(g_mergeFiles.size()) + L"개 파일 합침");
    if (r.wrapWidth) g_chips.push_back(r.wrapCut ? L"고정폭 " + std::to_wstring(r.wrapWidth) + L"칸 줄바꿈 복원"
                                                 : L"단어 단위 줄바꿈 복원");
    if (r.doubleSpaced) g_chips.push_back(L"줄마다 빈 줄 제거");
    if (r.indentMarks) g_chips.push_back(L"들여쓰기 문단 인식");
    if (r.textLines <= 3 && r.longestLine > 500) g_chips.push_back(L"한 줄 긴 글 나눔");
    if (r.listLike) g_chips.push_back(L"목록형 글: 줄 그대로");
    if (r.joined && !r.wrapWidth) g_chips.push_back(L"끊긴 줄 합침");
    if (r.wideGapBreaks) g_chips.push_back(L"두 칸 공백 문단 " + std::to_wstring(r.wideGapBreaks) + L"곳");
    if (r.letterSpaced) g_chips.push_back(L"자간 띄운 글 복원");
    if (r.spaceFixes) g_chips.push_back(L"공백·문장부호 " + std::to_wstring(r.spaceFixes) + L"곳");
    if (r.pageNumLines) g_chips.push_back(L"쪽 번호 " + std::to_wstring(r.pageNumLines) + L"줄 제거");
    if (r.htmlFixes) g_chips.push_back(L"HTML 찌꺼기 " + std::to_wstring(r.htmlFixes) + L"곳");
    if (r.mdFixes) g_chips.push_back(L"마크다운 굵게 표시 " + std::to_wstring(r.mdFixes) + L"곳 제거");
    if (r.junkLines) g_chips.push_back(L"광고·주소·머리글 " + std::to_wstring(r.junkLines) + L"줄 제거");
    if (r.jamoFixes) g_chips.push_back(L"분리된 자모 " + std::to_wstring(r.jamoFixes) + L"자 결합");
    if (r.chapterBreaks) g_chips.push_back(L"회차 제목 " + std::to_wstring(r.chapterBreaks) + L"곳 분리");
    if (r.titleFixes) g_chips.push_back(L"회차 번호 " + std::to_wstring(r.titleFixes) + L"곳 통일");
    if (r.charFixes) g_chips.push_back(L"특수문자 " + std::to_wstring(r.charFixes) + L"곳");
    if (r.replaceHits) g_chips.push_back(L"내 규칙 " + std::to_wstring(r.replaceHits) + L"곳");
    if (r.sceneBreaks && o.sceneMode != 2) g_chips.push_back(L"장면 전환 " + std::to_wstring(r.sceneBreaks) + L"곳 유지");
    if (r.unevenGaps) g_chips.push_back(L"제각각인 문단 간격 통일");
    MEAS_MARK(L"정보 글 만들기");
    Layout();
    MEAS_MARK(L"창 배치(Layout · 여백 다시 지정)");
    {   // 보던 곳 유지 · 다시 연 파일은 지난번 읽던 곳으로
        if (g_newDoc) g_pendingTop = -1;
        if (target > 0) {
            if (g_preview && !g_reading && target >= RichLen(g_dst) - 1) {  // 정리 모드에서 앞부분 밖: 읽기 모드에서 감
                g_pendingTop = target;
                if (restoring) g_restoreNote = L"   ·   지난번 읽던 곳은 읽기 모드에서 이어 볼 수 있습니다";
            } else {
                GoToGlobal(target);
                if (restoring) g_restoreNote = L"   ·   지난번 읽던 곳(" + std::to_wstring(ReadPercent()) + L"%)으로 이동했습니다";
            }
        }
        g_wantIdx = -1;
        g_newDoc = false;
        g_posPath = g_mergeFiles.empty() ? g_path : wstring();
        g_readPct = -1;
    }
    MEAS_MARK(target > 0 ? L"지난번 읽던 곳으로 이동" : L"맨 처음으로 (이동 없음)");
    if (MEAS_ON() && target > 0) MEAS_NOTE(L"읽던 곳 복원: 글의 약 " + std::to_wstring(newLen > 0 ? (int)((double)target * 100 / newLen) : 0) + L"% 지점");
    if (dropEdits) {
        // 고친 글을 저장해 둔 파일을 다음 [저장]이 말없이 덮어쓰지 않게: 덮어쓸지 다시 물음
        if (savedEdits)
            g_dropNote = L"   ·   고친 내용은 저장한 파일(" + FileName(g_lastSaved) + L")에 남아 있습니다. 다시 저장하면 덮어쓸지 묻습니다";
        g_lastSaved.clear();
        ForgetSaved();
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
    // 읽기 모드: 글을 연 뒤 바로 클릭·스페이스로 쪽을 넘길 수 있게 결과 칸에 입력을 줌
    // (열기 단추에 입력이 남아 있으면 스페이스가 열기 창을 띄우고, 클릭이 먹히지 않음)
    if (g_reading && IsWindowEnabled(g_hwnd)) {
        HWND cap = GetCapture();
        if (cap && cap != g_dst) ReleaseCapture();
        if (GetFocus() != g_dst) SetFocus(g_dst);
    }
    if (MEAS_ON()) PostMessageW(g_hwnd, WM_APP_MEAS, 0, 0);
}

// 큰 글을 뒤에서 정리하는 동안 결과 칸 가운데에 띄우는 안내 (먹통처럼 보이지 않게, v2.5.3)
static HWND g_busyWnd = nullptr;
static DWORD g_busyT0 = 0;
static wstring g_busyMsg;
static bool g_busyShown = false;
static bool g_busyRestore = false;
static LRESULT CALLBACK BusyNoteProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HBRUSH bg = CreateSolidBrush(col::editBg);
        FillRect(dc, &rc, bg); DeleteObject(bg);
        HPEN pen = CreatePen(PS_SOLID, 1, col::editText);
        HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, rc.left, rc.top, rc.right, rc.bottom);
        SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pen);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, col::editText);
        HGDIOBJ of = SelectObject(dc, g_uiFont);
        RECT tr = rc; InflateRect(&tr, -12, -8);
        if (g_busyRestore) tr.bottom -= 16;
        RECT cr = tr;  // 여러 줄 글은 높이를 재서 세로 가운데에
        DrawTextW(dc, g_busyMsg.c_str(), -1, &cr, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
        int th = cr.bottom - cr.top, off = ((tr.bottom - tr.top) - th) / 2;
        if (off > 0) tr.top += off;
        DrawTextW(dc, g_busyMsg.c_str(), -1, &tr, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
        if (g_busyRestore) {
            RECT track = {rc.left+18, rc.bottom-16, rc.right-18, rc.bottom-8};
            HBRUSH rail = CreateSolidBrush(col::editText); FrameRect(dc, &track, rail); DeleteObject(rail);
            InflateRect(&track, -1, -1);
            int span = int(track.right-track.left), chunk = std::max(1,span/4);
            int range = std::max(1,span-chunk);
            int phase = int(((GetTickCount()-g_busyT0)/8) % DWORD(2*range));
            int pos = phase<=range?phase:2*range-phase;
            RECT bar = {track.left+pos,track.top,track.left+pos+chunk,track.bottom};
            HBRUSH fill = CreateSolidBrush(col::editText); FillRect(dc,&bar,fill); DeleteObject(fill);
        }
        SelectObject(dc, of);
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(h, m, wp, lp);
}
static void BusyPlace() {
    if (!g_busyWnd || !g_dst) return;
    RECT r; GetWindowRect(g_dst, &r);
    int w = std::min<int>(r.right - r.left - 20, 420), hh = g_busyRestore ? 96 : 76;
    if (w < 200) w = 200;
    SetWindowPos(g_busyWnd, nullptr, (r.left + r.right - w) / 2, (r.top + r.bottom - hh) / 2, w, hh, SWP_NOZORDER | SWP_NOACTIVATE);
}
static void BusyText(const wstring& msg) {
    g_busyMsg = msg;
    if (g_busyWnd && g_busyShown) { InvalidateRect(g_busyWnd, nullptr, TRUE); UpdateWindow(g_busyWnd); }
}
static wstring BusyLine() {
    DWORD sec = (GetTickCount() - g_busyT0) / 1000;
    wstring m = g_busyRestore ? L"문단 복구 중입니다…" : L"정리하는 중입니다…";
    int tot = g_progTotal.load(), done = g_progDone.load();
    if (tot > 1 && !g_busyRestore) m += L"  (" + std::to_wstring(std::min(done, tot)) + L" / " + std::to_wstring(tot) + L" 파일)";
    m += L"\n" + std::to_wstring(sec) + L"초 지남 · 큰 글은 잠시 걸립니다. 그동안 설정을 바꿔도 됩니다.";
    return m;
}
static void BusyShow(bool on) {
    if (!on) {
        KillTimer(g_hwnd, TIMER_BUSY);
        if (g_busyWnd) ShowWindow(g_busyWnd, SW_HIDE);
        g_busyShown = false;
        return;
    }
    if (!g_busyWnd) {
        WNDCLASSEXW wc = {sizeof(wc)};
        wc.lpfnWndProc = BusyNoteProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"YCRBusyNote";
        wc.hCursor = LoadCursorW(nullptr, IDC_WAIT);
        RegisterClassExW(&wc);
        g_busyWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"YCRBusyNote", L"", WS_POPUP, 0, 0, 10, 10,
                                    g_hwnd, nullptr, wc.hInstance, nullptr);
    }
    SetTimer(g_hwnd, TIMER_BUSY, g_busyRestore ? 100 : 500, nullptr);  // 0.5초가 넘게 걸릴 때만 보임 (짧은 정리는 깜빡이지 않게)
}
static void BusyTick() {
    if (!g_busy) { BusyShow(false); return; }
    if (!g_busyShown && GetTickCount() - g_busyT0 >= 500 && g_busyWnd && !IsIconic(g_hwnd)) {
        BusyPlace();
        g_busyMsg = BusyLine();
        ShowWindow(g_busyWnd, SW_SHOWNOACTIVATE);
        g_busyShown = true;
    }
    if (g_busyShown) {
        BusyPlace();
        BusyText(BusyLine());
        SetStatus((g_busyRestore ? wstring(L"문단 복구 중입니다… ") : wstring(L"정리하는 중입니다… ")) + std::to_wstring((GetTickCount() - g_busyT0) / 1000) + L"초");
    }
}

static DWORD WINAPI ProcThread(LPVOID p) {
    ProcJob* j = (ProcJob*)p;
    auto t0 = std::chrono::steady_clock::now();
    if(j->restore==paragraph_restore::Mode::Off) j->out = TidyParts(*j->text, j->bounds, j->o, &j->r, &j->map);
    else j->out = RestoreDocument(*j->text, j->bounds, j->restore, &j->r, &j->map, &j->restoreStats);
    j->ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    j->srcChars = CountChars(*j->text);
    j->outChars = CountChars(j->out);
    j->text.reset();
    if (!PostMessageW(g_hwnd, WM_APP_PROCDONE, 0, (LPARAM)j)) delete j;
    return 0;
}
static void StartJob() {
    ProcJob* j = new ProcJob;
    j->text = std::make_shared<U32>(g_text);
    j->bounds = g_mergeBounds;
    j->restore = ReadRestoreMode();
    if(j->restore==paragraph_restore::Mode::Off) j->o = ReadOptions();
    j->gen = g_gen;
    if (!g_busy) g_busyT0 = GetTickCount();  // 설정을 바꿔 다시 정리할 때도 처음 시작한 때부터 셈
    g_busyRestore = j->restore != paragraph_restore::Mode::Off;
    g_progTotal = (int)std::max<size_t>(1, j->bounds.size());
    g_progDone = 0;
    g_busy = true;
    g_again = false;
    BusyShow(true);
    SetStatus(L"정리하는 중입니다… (큰 파일은 몇 초 걸립니다)");
    AfterTextChange();
    HANDLE th = CreateThread(nullptr, 8 << 20, ProcThread, j, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (th) CloseHandle(th);
    else {  // 스레드를 못 만들면 그냥 여기서
        ProcThread(j);
    }
}
// 뒤에서 한 정리가 끝남
static void OnProcDone(ProcJob* j) {
    if (j->gen != g_gen || g_again) {  // 그 사이 글이나 옵션이 바뀜: 다시
        delete j;
        if (!g_text.empty()) { BusyText(L"설정이 바뀌어 다시 정리하는 중입니다…"); StartJob(); }
        else { g_busy = false; BusyShow(false); AfterTextChange(); }
        return;
    }
    // 결과를 화면에 넣는 동안(큰 글은 몇 초) 창이 멈춘 것처럼 보이지 않게 안내를 바꿔 둠
    if (g_busyShown) BusyText(L"정리를 마쳤습니다. 결과를 화면에 넣는 중입니다…");
    g_busy = false;
    MEAS_MARK(L"정리 엔진 (뒤에서 처리, 엔진만 " + meas::Num(j->ms) + L" ms)");
    FinishReprocess(*j);
    delete j;
    BusyShow(false);
    SetStatus((g_path.empty() ? L"정리했습니다." : L"정리했습니다: " + (g_mergeFiles.empty() ? g_path : FileName(g_path))) + g_restoreNote + g_dropNote);
    g_restoreNote.clear();
    g_dropNote.clear();
    AfterTextChange();
}

static void Reprocess() {
    ++g_gen;
    if (g_text.empty()) {
        g_out.clear(); g_outToSrc.clear(); g_srcToOut.clear();
        SetRichText(g_dst, L"");
        g_dstDirty = false;
        g_metaSrc.clear(); g_metaDst.clear(); g_sizeText.clear(); g_chips.clear();
        return;
    }
    if (g_busy) { g_again = true; return; }
    if (g_text.size() > kAsyncChars || (ReadRestoreMode()!=paragraph_restore::Mode::Off && g_text.size()>20000)) { MEAS_MARK(L"정리 시작 전"); StartJob(); return; }
    ProcJob j;
    j.restore = ReadRestoreMode();
    if(j.restore==paragraph_restore::Mode::Off) j.o = ReadOptions();
    auto t0 = std::chrono::steady_clock::now();
    if(j.restore==paragraph_restore::Mode::Off) j.out = TidyParts(g_text, g_mergeBounds, j.o, &j.r, &j.map);
    else j.out = RestoreDocument(g_text, g_mergeBounds, j.restore, &j.r, &j.map, &j.restoreStats);
    j.ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    j.srcChars = CountChars(g_text);
    j.outChars = CountChars(j.out);
    MEAS_MARK(L"정리 엔진 (바로 처리)");
    FinishReprocess(j);
    if (!g_dropNote.empty()) { SetStatus(L"새 설정으로 다시 정리했습니다." + g_dropNote); g_dropNote.clear(); }
}

static bool HasUnsavedEdits();
static void ForgetSaved();

// 최근 파일 (ini [recent] r0..r19).
// Windows WritePrivateProfileStringW still writes to an ANSI INI in the current
// system code page. Unrepresentable CJK characters become literal '?' and paths
// can no longer be opened. Use an ASCII-only lossless UTF-16 hex representation.
// Keep other INI sections, reading positions, and older Unicode/ANSI entries as-is.
static wstring RecentEncodePath(const wstring& path) {
    static const wchar_t* hex = L"0123456789ABCDEF";
    wstring out = L"u16:";
    out.reserve(4 + path.size() * 4);
    for (wchar_t c : path) {
        unsigned v = (unsigned)(unsigned short)c;
        out += hex[(v >> 12) & 15];
        out += hex[(v >> 8) & 15];
        out += hex[(v >> 4) & 15];
        out += hex[v & 15];
    }
    return out;
}
static bool RecentDecodePath(const wstring& stored, wstring& path) {
    if (stored.compare(0, 4, L"u16:") != 0) { path = stored; return true; }
    if (stored.size() <= 4 || (stored.size() - 4) % 4 != 0) return false;
    wstring decoded;
    decoded.reserve((stored.size() - 4) / 4);
    for (size_t i = 4; i < stored.size(); i += 4) {
        unsigned v = 0;
        for (int j = 0; j < 4; ++j) {
            wchar_t c = stored[i + j];
            unsigned digit = c >= L'0' && c <= L'9' ? (unsigned)(c - L'0') :
                             c >= L'A' && c <= L'F' ? (unsigned)(c - L'A' + 10) : 16u;
            if (digit >= 16) return false;
            v = (v << 4) | digit;
        }
        if (v == 0) return false; // embedded NUL is not a valid Windows path
        decoded += (wchar_t)v;
    }
    path.swap(decoded);
    return true;
}
static wstring RecentIniValue(int index) {
    const wstring key = L"r" + std::to_wstring(index);
    std::vector<wchar_t> buf(1024);
    while (buf.size() <= 32768) {
        DWORD n = GetPrivateProfileStringW(L"recent", key.c_str(), L"", buf.data(), (DWORD)buf.size(), g_ini.c_str());
        if (n < buf.size() - 1) return wstring(buf.data(), n);
        buf.resize(buf.size() * 2);
    }
    return L""; // never accept a truncated path
}
static std::vector<wstring> LoadRecent() {
    std::vector<wstring> v;
    for (int i = 0; i < g_adv.recentMax; ++i) {
        wstring stored = RecentIniValue(i), path;
        if (!stored.empty() && RecentDecodePath(stored, path) && !path.empty()) v.push_back(path);
    }
    return v;
}
static void SaveRecent(const std::vector<wstring>& v) {
    // Only this section is rewritten. Do not change the legacy INI encoding or
    // other settings in place: a global file conversion would be much riskier.
    WritePrivateProfileStringW(L"recent", nullptr, nullptr, g_ini.c_str());
    for (size_t i = 0; i < v.size() && i < (size_t)g_adv.recentMax; ++i) {
        const wstring encoded = RecentEncodePath(v[i]);
        WritePrivateProfileStringW(L"recent", (L"r" + std::to_wstring(i)).c_str(), encoded.c_str(), g_ini.c_str());
    }
}
// Previously ANSI-damaged names may contain literal '?' characters, which are
// forbidden in Windows file names. Recover ONLY a unique exact-length filename
// match from the original, still-valid parent directory. Ambiguous matches
// are deliberately left alone rather than opening the wrong novel.
static bool RecentMaskedNameMatch(const wstring& mask, const wstring& name) {
    if (mask.size() != name.size()) return false;
    for (size_t i = 0; i < mask.size(); ++i)
        if (mask[i] != L'?' && towlower(mask[i]) != towlower(name[i])) return false;
    return true;
}
static wstring RecoverDamagedRecentPath(const wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    if (slash == wstring::npos) return L"";
    wstring dir = path.substr(0, slash + 1), mask = path.substr(slash + 1);
    if (dir.find(L'?') != wstring::npos || mask.find(L'?') == wstring::npos || mask.empty()) return L"";
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return L"";
    wstring recovered;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (!RecentMaskedNameMatch(mask, fd.cFileName)) continue;
        wstring full = dir + fd.cFileName;
        if (!recovered.empty()) { recovered.clear(); break; }
        recovered = full;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return recovered;
}
static void AddRecent(const wstring& path) {
    if (g_ini.empty() || path.empty()) return;
    std::vector<wstring> v = LoadRecent(), o;
    o.push_back(path);
    for (auto& x : v) if (lstrcmpiW(x.c_str(), path.c_str()) != 0) o.push_back(x);
    if (o.size() > (size_t)g_adv.recentMax) o.resize(g_adv.recentMax);
    SaveRecent(o);
}
static bool LoadFile(const wstring& path) {
    MEAS_BEGIN(wstring(L"파일 열기 — ") + (g_reading ? L"읽기 모드" : L"정리 모드"));
    wstring why = CheckTextFile(path, kMaxOpenBytes);
    if (!why.empty()) { ShowNotSupported(path, why); return false; }
    std::string bytes;
    MEAS_MARK(L"파일 검사");
    bool readOk = ReadAll(path, bytes);
    MEAS_MARK(L"파일 읽기 (" + SizeText((long long)bytes.size()) + L")");
    if (!readOk) {
#ifdef MEASURE
        meas::on = false;
#endif
        MessageBoxW(g_hwnd, (L"파일을 열 수 없습니다:\n" + path).c_str(), L"야문 클린리더", MB_ICONERROR);
        return false;
    }
    int enc = E_UTF8;
    U32 text;
    if (!ReadTextOf(path, bytes, text, enc, why)) { ShowNotSupported(path, why); return false; }
    MEAS_MARK(IsEpubPath(path) ? L"EPUB에서 본문 꺼내기" : L"인코딩 판별·글자 풀기");
    std::string().swap(bytes);
    g_text.swap(text);
    g_epub = IsEpubPath(path);
    g_enc = enc;
    g_path = path;
    g_mergeFiles.clear();
    g_mergeBounds.clear();
    g_lastSaved.clear();
    ForgetSaved();
    ShowSource();
    MEAS_MARK(L"원본 칸 준비 (읽기 모드는 비워 둠)");
    LoadWantPos(path);
    AddRecent(path);
    UpdateTitle();
    MEAS_MARK(L"읽던 곳·최근 파일 기록");
    Reprocess();
    if (!g_busy) { SetStatus(L"열었습니다: " + path + g_restoreNote); g_restoreNote.clear(); }
    return true;
}

// 보이지 않는 서식 문자가 들어 있는가 — ANSI(CP949)로 표현할 수 없으므로 UTF-8로 저장
static bool HasInvisible(const wstring& w) {
    for (wchar_t c : w) {
        unsigned u = (unsigned short)c;
        if (u == 0x200B || u == 0x200C || u == 0x200D || u == 0xFEFF || u == 0x2060 || u == 0xAD || u == 0x180E ||
            u == 0x200E || u == 0x200F || (u >= 0x202A && u <= 0x202E) || (u >= 0x2061 && u <= 0x2064) ||
            (u >= 0x2066 && u <= 0x2069) || (u >= 0xFE00 && u <= 0xFE0F))
            return true;
    }
    return false;
}

// 저장할 정리 결과 (큰 파일은 화면(앞부분)이 아니라 전체 결과)
// 고친 결과 글(nt)을 정리 결과(g_out)로 삼고 원본↔결과 위치 표를 맞춤 (v2.5.7).
//  - 읽기 모드에서 고친 글(수정 모드·목차 삽입·바꾸기): 원본(g_text)의 같은 자리에도 반영 → 정리 모드의 원본 칸에도 보이고,
//    옵션을 바꿔 다시 정리해도 남음. 파일에는 [저장]할 때만 씀
//  - 정리 모드 결과 칸에서 직접 고친 글: 예전처럼 결과에만 (원본 칸은 그대로, 위치 표만 맞춤)
static void CommitResult(U32& nt) {
    std::vector<int> nm;
    if (g_reading) {
        U32 ns;
        std::vector<int> pos;  // 원본 위치 → 새 원본 위치
        rt::ApplyEdit(g_text, g_out, g_outToSrc, nt, ns, nm, &pos);
        auto np = [&](size_t v) { return (size_t)pos[std::min(v, pos.size() - 1)]; };
        g_prevSrcEnd = np(g_prevSrcEnd);                  // 큰 글: 원본 칸에 보이는 앞부분의 끝
        for (size_t& b : g_mergeBounds) b = np(b);       // 합친 글: 파일마다의 시작
        g_text.swap(ns);
        g_srcEdited = true;
        if (!g_srcStale) { SetRichText(g_src, L""); g_srcStale = true; }  // 원본 칸은 정리 모드로 갈 때 새 원본으로 채움
        if (g_busy) g_again = true;                       // 뒤에서 정리하는 중이면 새 원본으로 다시
    } else {
        rt::PatchMap(g_out, g_outToSrc, nt, nm);
        g_resultOnly = true;
    }
    g_out.swap(nt);
    g_outToSrc.swap(nm);
    SeriesFor(g_out);  // 반복 회차 모양 (v2.6.1)
    BuildMaps();
    ++g_chgResGen;  // 바뀐 곳 표시: 새 위치 표
}
// 결과 칸에서 고친 글을 정리 결과에 옮김 (위 CommitResult).
// 이렇게 해야 정리 모드로 돌아갔을 때 원본 클릭 연동·바뀐 곳 표시·책갈피·큰 글 미리보기가 고친 글 기준으로 맞음.
// 글을 고칠 때마다가 아니라 수정 모드를 끝낼 때·모드를 바꿀 때·저장할 때 등 필요할 때 한 번만 함 (읽기 속도와 무관)
static void EditCommit() {
    if (!g_editPending) return;
    g_editPending = false;
    if (g_text.empty() || (g_preview && !g_reading)) return;  // 정리 모드의 큰 글은 앞부분만 보이고 고칠 수 없음
    wstring w = GetRichText(g_dst);
    U32 nt = NormalizeNL(WToU32(w.data(), w.size()));
    if (nt == g_out) return;
    CommitResult(nt);
}
// 다시 정리하면 없어질 고친 내용(결과에만 있는 것)이 있나
static bool ResultOnlyEdits() { EditCommit(); return g_resultOnly && g_dstDirty; }
static wstring ResultText() { EditCommit(); return g_preview ? U32ToW(g_out, true) : GetRichText(g_dst); }
static unsigned long long TextHash(const wstring& w) {
    unsigned long long h = 1469598103934665603ULL;
    for (wchar_t c : w) { h ^= (unsigned)c; h *= 1099511628211ULL; }
    return h ^ (unsigned long long)w.size();
}
static bool SavedIsScreen() {
    if (!g_savedValid) return false;
    return TextHash(g_preview && !g_editPending ? U32ToW(g_out, true) : GetRichText(g_dst)) == g_savedHash;
}
// 결과 창(찾기·바꾸기 포함)에서 직접 고친 내용 중 저장하지 않은 것이 있나.
// 정리 중이면 그 결과로 바뀔 글이므로 묻지 않음 (이미 바꾸기로 동의한 경우).
static bool HasUnsavedEdits() {
    if (!(g_dstDirty || g_srcEdited) || g_busy || g_text.empty()) return false;
    return !(g_savedValid && TextHash(ResultText()) == g_savedHash);
}

// 저장: 1 저장함 · 0 사용자가 취소 · -1 쓰지 못함 (알림은 부르는 쪽에서: 다른 위치를 고르게 함)
static int SaveTo(const wstring& path) {
    if (g_busy) return 0;
    wstring w = ResultText();
    int enc = SaveEncoding(g_enc);
    if (EncCp(enc) && HasInvisible(w)) enc = E_UTF8BOM;
    int lossy = 0;
    std::string bytes = Encode(w, enc, &lossy);
    if (lossy) {
        wstring m = wstring(kEncName[enc]) + L"로 표현할 수 없는 글자 " + std::to_wstring(lossy) +
                    L"개가 '?'로 바뀝니다.\n그래도 저장할까요? (아니요를 누르면 UTF-8로 저장합니다)";
        int r = MessageBoxW(g_hwnd, m.c_str(), L"야문 클린리더", MB_YESNOCANCEL | MB_ICONWARNING);
        if (r == IDCANCEL) return 0;
        if (r == IDNO) bytes = Encode(w, E_UTF8BOM, nullptr), enc = E_UTF8BOM;
    }
    if (!WriteAll(path, bytes)) return -1;
    {
        size_t sl = path.find_last_of(L"\\/");
        wstring dir = sl == wstring::npos ? L"" : path.substr(0, sl);
        SetStatus(L"저장했습니다: " + FileName(path) + L"   (" + wstring(kEncName[enc]) + L" · 폴더: " + dir + L")");
        g_statusOk = true;
        InvalidateRect(g_hwnd, &g_rcStatus, FALSE);
    }
    g_lastSaved = path;
    g_savedHash = TextHash(w); g_savedValid = true;
    g_savedFlash = true;
    InvalidateRect(g_btnSave, nullptr, FALSE);
    SetTimer(g_hwnd, TIMER_SAVED, 2000, nullptr);
    return 1;
}
static bool SamePath(const wstring& a, const wstring& b) {
    if (a.empty() || b.empty()) return false;
    wchar_t fa[MAX_PATH * 4] = {}, fb[MAX_PATH * 4] = {};
    DWORD na = GetFullPathNameW(a.c_str(), MAX_PATH * 4, fa, nullptr), nb = GetFullPathNameW(b.c_str(), MAX_PATH * 4, fb, nullptr);
    if (!na || !nb || na >= MAX_PATH * 4 || nb >= MAX_PATH * 4) return _wcsicmp(a.c_str(), b.c_str()) == 0;
    return _wcsicmp(fa, fb) == 0;
}
static void BusySaveNote() {
    MessageBeep(MB_ICONASTERISK);
    SetStatus(L"정리하는 중이라 아직 저장하지 않았습니다. 정리가 끝난 뒤 다시 저장하세요.");
}

static bool DoSaveAs() {
    if (g_busy) { BusySaveNote(); return false; }
    wchar_t buf[MAX_PATH * 4] = {};
    wstring def = g_path.empty() ? L"정리된 글.txt" : FileName(OutPath(g_path));
    wcsncpy(buf, def.c_str(), MAX_PATH * 4 - 1);
    OPENFILENAMEW of = {};
    of.lStructSize = sizeof(of);
    of.hwndOwner = g_hwnd;
    of.lpstrFilter = kFilter;
    of.lpstrFile = buf;
    of.nMaxFile = MAX_PATH * 4;
    of.lpstrDefExt = L"txt";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    for (;;) {
        if (!GetSaveFileNameW(&of)) return false;
        wstring target = buf;
        // v2.4.6: 전자책 파일 위에 글자 파일을 쓰면 그 EPUB은 더는 열리지 않음
        if (IsEpubPath(target)) {
            MessageBoxW(g_hwnd, L"EPUB 전자책 파일 이름으로는 저장할 수 없습니다.\n정리 결과는 글자 파일(.txt)로 저장하세요.",
                        L"야문 클린리더", MB_ICONWARNING);
            continue;
        }
        // v2.4.6: 열어 둔 원본 위에 저장하면 원본이 정리 결과로 바뀜 — 한 번 더 확인 (기본: 아니요)
        bool original = SamePath(target, g_path);
        for (auto& f : g_mergeFiles) if (SamePath(target, f)) original = true;
        if (original && MessageBoxW(g_hwnd, (L"고른 파일은 지금 열어 둔 원본입니다.\n\n" + target +
                        L"\n\n원본이 정리 결과로 바뀌며 되돌릴 수 없습니다. 그래도 저장할까요?").c_str(),
                        L"원본 위에 저장", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
            continue;
        int r = SaveTo(target);
        if (r < 0) {
            MessageBoxW(g_hwnd, (L"저장하지 못했습니다:\n" + target + L"\n\n다른 위치나 이름을 고르세요.").c_str(), L"야문 클린리더", MB_ICONERROR);
            continue;
        }
        return r > 0;
    }
}

static bool DoSave() {
    if (g_text.empty()) return false;
    if (g_busy) { BusySaveNote(); return false; }
    if (g_path.empty()) return DoSaveAs();
    wstring out = OutPath(g_path);
    if (FileExists(out) && _wcsicmp(out.c_str(), g_lastSaved.c_str()) != 0) {
        wstring m = SamePath(out, g_path) ? L"지금 연 파일에 덮어씁니다. 저장할까요?\n\n" + out : L"이미 있는 파일입니다. 덮어쓸까요?\n\n" + out;
        if (MessageBoxW(g_hwnd, m.c_str(), L"야문 클린리더", MB_YESNO | MB_ICONQUESTION) != IDYES) return false;
    }
    int r = SaveTo(out);
    if (r >= 0) return r > 0;
    // v2.4.6: 원본 폴더에 쓸 수 없음 (읽기 전용 폴더·압축 파일 안 등) → 다른 위치에 저장할지 물음
    if (MessageBoxW(g_hwnd, (L"저장하지 못했습니다:\n" + out + L"\n\n이 폴더에 쓸 수 없을 수 있습니다. 다른 위치에 저장할까요?").c_str(),
                    L"야문 클린리더", MB_YESNO | MB_ICONWARNING) != IDYES) return false;
    return DoSaveAs();
}

// 새 설정으로 다시 정리하기 전에: 저장하지 않은 고친 내용(정리 모드·읽기 모드 수정, 목차 삽입, 바꾸기)이 있으면 물음.
// 예 = 저장한 뒤 다시 정리(저장하지 못하면 그대로 둠) · 아니요 = 저장하지 않고 다시 정리 · 취소 = 그대로 둠 (부르는 쪽이 설정을 되돌림)
// 저장하지 않은 고친 내용을 어떻게 할지 물음: 예 = 저장한 뒤 진행(저장하지 못하면 그대로 둠) · 아니요 = 저장하지 않고 진행 · 취소 = 그대로 둠
static bool AskSaveFirst(HWND owner, const wstring& msg) {
    int r = MessageBoxW(owner, msg.c_str(), L"야문 클린리더", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return false;
    if (r == IDYES) return DoSave();
    return true;
}
static bool ConfirmDiscardEdits() {
    if (!ResultOnlyEdits()) return true;  // v2.5.7: 읽기 모드에서 고친 내용은 원본에도 들어가 있어 다시 정리해도 남음
    if (!HasUnsavedEdits()) return true;  // v2.4.6: 이미 저장한 수정은 다시 묻지 않음
    return AskSaveFirst(g_hwnd, L"정리 모드 결과 칸에서 직접 고친 내용(찾기·바꾸기 포함)을 아직 저장하지 않았습니다.\n"
                                L"새 설정으로 다시 정리하면 이 내용은 없어집니다.\n\n"
                                L"예: 저장한 뒤 다시 정리\n아니요: 저장하지 않고 다시 정리\n취소: 설정을 되돌리고 그대로 둠");
}
// 결과 창에서 고친 내용을 저장하지 않은 채 다른 글로 바꾸거나 닫을 때 (v2.4.6).
// 예: 저장 후 진행 · 아니요: 저장하지 않고 진행 · 취소: 그대로 둠. 고친 내용이 없으면 묻지 않음.
static unsigned long long g_srcHoldHash = 0;  // 원본 칸 수정 반영을 [취소]한 때의 결과 창 내용
static bool SrcHeld() { return g_srcHoldHash != 0; }
static bool ConfirmLeave(const wchar_t* action) {
    if (!HasUnsavedEdits()) return true;
    HWND owner = g_hwnd;
    if (!IsWindowEnabled(g_hwnd)) { HWND pop = GetLastActivePopup(g_hwnd); if (pop) owner = pop; }
    return AskSaveFirst(owner, L"결과 창에서 직접 고친 내용(찾기·바꾸기 포함)을 아직 저장하지 않았습니다.\n저장할까요?\n\n"
                               L"예: 저장한 뒤 " + wstring(action) + L"\n아니요: 저장하지 않고 " + action + L"\n취소: 그대로 둠");
}

// 여러 파일을 순서대로 합쳐서 화면에 엶 (저장하면 "첫 파일_합본_정리.txt")
static wstring MergedPath(const std::vector<wstring>& files) {
    const wstring& f = files[0];
    size_t sl = f.find_last_of(L"\\/"), d = f.find_last_of(L'.');
    wstring stem = (d == wstring::npos || (sl != wstring::npos && d < sl)) ? f : f.substr(0, d);
    return stem + L"_합본.txt";
}
static bool LoadMerged(const std::vector<wstring>& files, HWND owner) {
    if (files.empty()) return false;
    U32 all;
    std::vector<size_t> bounds;
    std::vector<wstring> used;
    int firstEnc = -1;
    long long total = 0;
    wstring bad;
    for (auto& f : files) {
        wstring why = CheckTextFile(f, kMaxBatchBytes);
        if (!why.empty()) { bad += L"\n" + FileName(f) + L"  (" + why + L")"; continue; }
        std::string bytes;
        if (!ReadAll(f, bytes)) { bad += L"\n" + FileName(f) + L"  (읽을 수 없음)"; continue; }
        total += (long long)bytes.size();
        if (total > kMaxBatchBytes) {
            MessageBoxW(owner, (L"합친 크기가 " + std::to_wstring(kMaxBatchBytes / (1024 * 1024)) + L"MB를 넘어 합칠 수 없습니다.").c_str(),
                        L"여러 파일 합치기", MB_ICONWARNING);
            return false;
        }
        int enc = E_UTF8;
        U32 t;
        if (!ReadTextOf(f, bytes, t, enc, why)) { bad += L"\n" + FileName(f) + L"  (" + why + L")"; continue; }
        if (firstEnc < 0) firstEnc = enc;
        while (!t.empty() && t.back() == '\n') t.pop_back();
        if (!all.empty()) all += kMergeSep;  // 파일 사이는 빈 줄 두 개 (장면 구분처럼)
        bounds.push_back(all.size());
        used.push_back(f);
        all += t;
    }
    if (!bad.empty()) {
        wstring m = L"다음 파일은 지원하지 않거나 읽을 수 없어 빼고 합칩니다:" + bad;
        if (all.empty()) { MessageBoxW(owner, (L"합칠 수 있는 파일이 없습니다.\n" + bad).c_str(), L"여러 파일 합치기", MB_ICONWARNING); return false; }
        MessageBoxW(owner, m.c_str(), L"여러 파일 합치기", MB_ICONWARNING);
    }
    g_text.swap(all);
    g_enc = firstEnc < 0 ? E_UTF8 : firstEnc;
    g_mergeFiles = used;
    g_mergeBounds = bounds;
    g_epub = false;
    g_path = MergedPath(used);
    g_lastSaved.clear();
    ForgetSaved();
    ShowSource();
    UpdateTitle();
    Reprocess();
    if (!g_busy) SetStatus(std::to_wstring(used.size()) + L"개 파일을 순서대로 합쳤습니다. 저장하면 '" + FileName(OutPath(g_path)) + L"'로 저장됩니다.");
    return true;
}
// 읽기 인코딩을 바꿨을 때 다시 읽기
static void Reload() {
    if (!g_mergeFiles.empty()) { std::vector<wstring> f = g_mergeFiles; LoadMerged(f, g_hwnd); }
    else if (!g_path.empty()) LoadFile(g_path);
}

static void DoOpen() {
    wchar_t buf[MAX_PATH * 4] = {};
    OPENFILENAMEW of = {};
    of.lStructSize = sizeof(of);
    of.hwndOwner = g_hwnd;
    of.lpstrFilter = kOpenFilter;
    of.lpstrFile = buf;
    of.nMaxFile = MAX_PATH * 4;
    of.Flags = OFN_FILEMUSTEXIST | OFN_EXPLORER;
    if (GetOpenFileNameW(&of) && ConfirmLeave(L"다른 파일을 엶")) LoadFile(buf);
}

// ---------------------------------------------------------------------------
// 디자인
// 화면 색 (밝게 / 어둡게 테마)
namespace col {
COLORREF win, panel, panelLine, label, border, text, sub, faint, checkMark, checkBorder, accent, accentHover, onAccent,
    accentDown, hover, hoverBorder, chipBg, chipText, selBg, boxBorder, paneHead, headSrc, headDst, status, segBg, segLine,
    field, fieldDis, comboHoverEdge, okText, segActive, segActiveEdge, segHover, segActiveText, swatchEdge, savedFill,
    accentDis, accentDisText, tbHover, tbDown, tbIcon, btnFill, btnDown, editText, editBg,
    body, head, card, cardHead[5], bar;  // body: 글 칸 바깥 바탕, head: 메뉴 영역 바탕, card: 옵션·보기 설정 상자, cardHead: 다섯 옵션 상자의 제목 줄(앞 아이콘 색을 옅게), bar: 모든 창의 제목 표시줄
}
// 화면 색 세 벌 (v2.9.3): 청회색 · 미색 · 어두운 색. 묶음 이름 앞 아이콘만 색을 달리하고, 누르는 단추의 아이콘은 한 가지 색으로 둠
enum { SKIN_BLUE = 0, SKIN_IVORY = 1, SKIN_DARK = 2 };
struct Skin { COLORREF bg, pane, paper, line, edge, ink, sub, faint, ac, acHover, acDown, on, sel, down, ok, strip, src, dst, dis, disText, cardHead[5], bar; };
static const Skin kSkins[3] = {
    {RGB(236, 239, 248), RGB(247, 249, 253), RGB(255, 255, 255), RGB(203, 210, 224), RGB(140, 150, 169), RGB(27, 33, 48), RGB(86, 96, 118), RGB(94, 104, 124),
     RGB(46, 98, 196), RGB(38, 84, 172), RGB(30, 69, 146), RGB(255, 255, 255), RGB(220, 231, 250), RGB(202, 217, 243), RGB(30, 122, 82),
     RGB(233, 237, 246), RGB(224, 233, 250), RGB(223, 242, 232), RGB(214, 221, 235), RGB(96, 108, 134),
     {RGB(208, 224, 255), RGB(213, 238, 223), RGB(228, 219, 255), RGB(249, 230, 205), RGB(208, 235, 239)}, RGB(61, 84, 134)},
    {RGB(241, 235, 221), RGB(249, 245, 234), RGB(255, 253, 246), RGB(217, 207, 184), RGB(156, 143, 115), RGB(43, 36, 24), RGB(106, 94, 72), RGB(112, 100, 78),
     RGB(138, 90, 22), RGB(118, 76, 16), RGB(98, 62, 12), RGB(255, 255, 255), RGB(239, 226, 194), RGB(228, 211, 172), RGB(30, 122, 82),
     RGB(239, 231, 211), RGB(230, 230, 224), RGB(226, 234, 211), RGB(226, 217, 196), RGB(118, 106, 84),
     {RGB(211, 226, 245), RGB(216, 233, 208), RGB(230, 218, 245), RGB(244, 221, 184), RGB(207, 230, 228)}, RGB(107, 86, 56)},
    {RGB(29, 33, 43), RGB(36, 41, 53), RGB(42, 48, 61), RGB(59, 67, 84), RGB(120, 131, 154), RGB(230, 234, 242), RGB(167, 177, 196), RGB(152, 163, 184),
     RGB(141, 180, 255), RGB(165, 196, 255), RGB(118, 158, 236), RGB(17, 22, 34), RGB(52, 66, 94), RGB(64, 80, 112), RGB(127, 211, 168),
     RGB(50, 58, 74), RGB(43, 58, 87), RGB(38, 63, 54), RGB(56, 64, 82), RGB(146, 157, 179),
     {RGB(47, 76, 128), RGB(42, 74, 61), RGB(68, 58, 112), RGB(84, 66, 46), RGB(34, 74, 84)}, RGB(53, 71, 110)},
};
static bool g_dark = false;
static int g_skin = SKIN_BLUE;
static HBRUSH g_brPanel, g_brField, g_brFieldDis;
static void ApplyThemeColors(int skin) {
    using namespace col;
    g_skin = skin >= SKIN_BLUE && skin <= SKIN_DARK ? skin : SKIN_BLUE;
    g_dark = g_skin == SKIN_DARK;
    const Skin& k = kSkins[g_skin];
    head = body = status = k.bg;
    win = panel = field = btnFill = segBg = card = k.paper;  // 따로 뜨는 창의 몸통도 종이색
    paneHead = fieldDis = k.pane;
    panelLine = segLine = k.line;
    border = boxBorder = checkBorder = swatchEdge = k.edge;
    text = label = editText = k.ink;
    sub = tbIcon = k.sub;
    faint = k.faint;
    accent = checkMark = segActiveText = k.ac;
    chipText = k.ink;
    accentHover = k.acHover; accentDown = k.acDown; onAccent = k.on;
    hoverBorder = comboHoverEdge = k.ac;
    chipBg = selBg = segActive = segActiveEdge = tbHover = k.sel;
    hover = segHover = k.strip;
    tbDown = btnDown = k.down;
    headSrc = k.src; headDst = k.dst; for (int i = 0; i < 5; ++i) cardHead[i] = k.cardHead[i];
    bar = k.bar;
    okText = k.ok;
    savedFill = RGB(22, 140, 72);
    accentDis = k.dis; accentDisText = k.disText;
    editBg = k.paper;
    if (g_brPanel) DeleteObject(g_brPanel);
    if (g_brField) DeleteObject(g_brField);
    if (g_brFieldDis) DeleteObject(g_brFieldDis);
    g_brPanel = CreateSolidBrush(panel);
    g_brField = CreateSolidBrush(field);
    g_brFieldDis = CreateSolidBrush(fieldDis);
}
static bool SystemDark() {  // Windows: 앱 모드 어둡게?
    DWORD v = 1, sz = sizeof(v), type = 0;
    if (SHGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", &type, &v, &sz) == ERROR_SUCCESS)
        return v == 0;
    return false;
}
// 화면 색 설정값(ini theme): 0 Windows 설정 따르기 (밝으면 청회색, 어두우면 어두운 색), 1 청회색, 2 어두운 색, 3 미색
static int SkinOf(int mode) { return mode == 0 ? (SystemDark() ? SKIN_DARK : SKIN_BLUE) : mode == 2 ? SKIN_DARK : mode == 3 ? SKIN_IVORY : SKIN_BLUE; }
static const wchar_t* ThemeName(int mode) { return mode == 0 ? L"Windows 설정 따르기" : mode == 2 ? L"어두운 색" : mode == 3 ? L"미색" : L"청회색"; }
static void ApplyTitleBar(HWND h, bool accentEdge = false) {  // 제목 표시줄 색 (지원되는 Windows에서만)
    static HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm || !h) return;
    typedef HRESULT(WINAPI * SetAttr)(HWND, DWORD, LPCVOID, DWORD);
    auto f = (SetAttr)(void*)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (!f) return;
    // 모든 창이 같은 짙은 제목 줄 + 흰 글씨. 색을 받지 않는 Windows 10에서는 윈도우 기본색 (어두운 색일 때만 어둡게)
    COLORREF cap = col::bar, brd = accentEdge ? col::accent : col::bar, tx = RGB(255, 255, 255);
    BOOL dk = SUCCEEDED(f(h, 35, &cap, sizeof(cap))) || g_dark;
    if (FAILED(f(h, 20, &dk, sizeof(dk)))) f(h, 19, &dk, sizeof(dk));
    f(h, 36, &tx, sizeof(tx));
    f(h, 34, &brd, sizeof(brd));
}
// 우리 창이 알림·열기 같은 윈도우 창에 차례를 넘길 때(WM_ACTIVATE) 그 창의 제목 줄도 같은 색으로
static void ApplyDialogTitle(WPARAM wp, LPARAM lp) {
    HWND h = (HWND)lp;
    if (LOWORD(wp) != WA_INACTIVE || !h) return;
    DWORD pid = 0;
    wchar_t cls[16] = {};
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && GetClassNameW(h, cls, 16) && !wcscmp(cls, L"#32770")) ApplyTitleBar(h);
}
static void ApplyCtlTheme(HWND h, const wchar_t* darkName) {  // 선택목록 등도 어둡게 테마에 맞춤
    static HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    if (!ux || !h) return;
    typedef HRESULT(WINAPI * SetTh)(HWND, LPCWSTR, LPCWSTR);
    if (auto f = (SetTh)(void*)GetProcAddress(ux, "SetWindowTheme")) f(h, g_dark ? darkName : nullptr, nullptr);
}
static void ApplyScrollTheme(HWND h) {  // 스크롤 막대도 테마에 맞춤
    static HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    if (!ux || !h) return;
    typedef HRESULT(WINAPI * SetTh)(HWND, LPCWSTR, LPCWSTR);
    if (auto f = (SetTh)(void*)GetProcAddress(ux, "SetWindowTheme")) f(h, g_dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
}
using namespace Gdiplus;
static Color GC(COLORREF c, BYTE a = 255) { return Color(a, GetRValue(c), GetGValue(c), GetBValue(c)); }
static void RoundPath(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r) {
    REAL d = r * 2;
    if (d > w) d = w;
    if (d > h) d = h;
    if (d < 1) { p.AddRectangle(RectF(x, y, w, h)); return; }
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}
static void FillRound(Graphics& g, const RECT& rc, int r, COLORREF fill, long long borderC = -1) {
    GraphicsPath path;
    REAL x = (REAL)rc.left, y = (REAL)rc.top, w = (REAL)(rc.right - rc.left), h = (REAL)(rc.bottom - rc.top);
    if (borderC >= 0) { w -= 1; h -= 1; }  // GDI+는 정수 좌표가 화소 가운데: 반 칸 걸치면 테두리가 흐려지고 오른쪽·아래가 잘림
    RoundPath(path, x, y, w, h, (REAL)r);
    SolidBrush b(GC(fill));
    g.FillPath(&b, &path);
    if (borderC >= 0) { Pen pen(GC((COLORREF)borderC), 1.0f); g.DrawPath(&pen, &path); }
}
static void FillRect2(HDC dc, const RECT& rc, COLORREF c) {
    SetBkColor(dc, c);
    ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &rc, nullptr, 0, nullptr);
}
static void DrawTxt(HDC dc, const wstring& s, RECT rc, HFONT f, COLORREF c,
                    UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS) {
    HGDIOBJ old = SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s.c_str(), (int)s.size(), &rc, fmt);
    SelectObject(dc, old);
}
static int MeasureW(HFONT f, const wstring& s) {
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz = {};
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &sz);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return sz.cx;
}
static int MeasureH(HFONT f) {
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, f);
    TEXTMETRICW tm = {};
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return tm.tmHeight;
}
static wstring WinText(HWND h) {
    wchar_t buf[256];
    int n = GetWindowTextW(h, buf, 256);
    return wstring(buf, n);
}

// ---------------------------------------------------------------------------
// 사용자 규칙 파일
static const wchar_t* kRulesHelp =
    L"# 한 줄에 규칙 하나씩 적습니다. #으로 시작하는 줄은 설명입니다.\r\n"
    L"#\r\n"
    L"#   찾을 글 => 바꿀 글           찾은 글을 바꿉니다 (바꿀 글을 비우면 지웁니다)\r\n"
    L"#   줄삭제: 문구                 이 문구가 들어 있는 줄을 통째로 지웁니다 (광고 문구 등)\r\n"
    L"#   정규식: 패턴 => 바꿀 글      정규식으로 찾아 바꿉니다 (바꿀 글에 $1 $2 $& 사용)\r\n"
    L"#   줄삭제정규식: 패턴           정규식에 맞는 줄을 통째로 지웁니다\r\n"
    L"#\r\n"
    L"# 예)\r\n"
    L"#   줄삭제: 무단 배포\r\n"
    L"#   줄삭제: 텍본 제공\r\n"
    L"#   쟈 => 자\r\n"
    L"#   ㅡㅡ =>\r\n"
    L"#   정규식: ([!?])\\1+ => $1          (!!!! -> !, ???? -> ?)\r\n"
    L"#   정규식: ㅋ{3,} => ㅋㅋ              (ㅋㅋㅋㅋㅋ -> ㅋㅋ)\r\n"
    L"#   정규식: (\\d+)\\s*화 => 제$1화        (12 화 -> 제12화)\r\n"
    L"#   줄삭제정규식: ^\\s*-\\s*\\d+\\s*-\\s*$    (- 12 - 같은 쪽 번호 줄)\r\n"
    L"#\r\n"
    L"# 정규식은 한 문단(문장) 안에서 적용됩니다. 줄바꿈을 넣거나 빼는 규칙은 옵션이 대신합니다.\r\n";

// 규칙 한 줄 → 규칙 (kind: 0 바꾸기, 1 줄 지우기, 2 정규식 바꾸기, 3 정규식 줄 지우기)
struct RuleItem { int kind = 0; wstring f, t; bool on = true; };
static bool ParseRuleLine(const wstring& line, RuleItem& r) {
    auto trimL = [](wstring v) { size_t b = 0; while (b < v.size() && (v[b] == L' ' || v[b] == L'\t')) ++b; return v.substr(b); };
    auto trimR = [](wstring v) { while (!v.empty() && (v.back() == L' ' || v.back() == L'\t')) v.pop_back(); return v; };
    r = RuleItem();
    if (line.compare(0, 6, L"줄삭제정규식") == 0) {
        size_t c = line.find(L':');
        if (c == wstring::npos) return false;
        r.kind = 3; r.f = trimL(line.substr(c + 1));
        return !r.f.empty();
    }
    if (line.compare(0, 3, L"정규식") == 0) {
        size_t c = line.find(L':');
        if (c == wstring::npos) return false;
        wstring body = line.substr(c + 1);
        size_t arrow = body.find(L"=>");
        r.kind = 2;
        r.f = trimR(trimL(arrow == wstring::npos ? body : body.substr(0, arrow)));
        r.t = arrow == wstring::npos ? L"" : trimL(body.substr(arrow + 2));
        return !r.f.empty();
    }
    if (line.compare(0, 3, L"줄삭제") == 0) {
        size_t c = line.find(L':');
        if (c == wstring::npos) return false;
        wstring v = line.substr(c + 1);
        size_t b = 0; while (b < v.size() && v[b] == L' ') ++b;
        r.kind = 1; r.f = v.substr(b);
        return !r.f.empty();
    }
    size_t arrow = line.find(L"=>");
    if (arrow == wstring::npos) return false;
    wstring f = line.substr(0, arrow), t = line.substr(arrow + 2);
    while (!f.empty() && f.back() == L' ') f.pop_back();
    size_t b = 0; while (b < t.size() && t[b] == L' ') ++b;
    r.kind = 0; r.f = f; r.t = t.substr(b);
    return !r.f.empty();
}
static wstring RuleLine(const RuleItem& r);
// 규칙 파일에 적었다가 다시 읽어도 같은 규칙이 되는가 (앞뒤 공백·특수 머리말·=> 등)
static bool RuleStorable(const RuleItem& r) {
    if (r.f.empty() || r.f[0] == L'#') return false;
    RuleItem r2;
    wstring line = RuleLine(r);
    size_t a = 0;  // 파일을 읽을 때처럼 앞 공백을 떼고 읽어 봄
    while (a < line.size() && (line[a] == L' ' || line[a] == L'\t' || line[a] == 0xFEFF)) ++a;
    if (!ParseRuleLine(line.substr(a), r2)) return false;
    return r2.kind == r.kind && r2.f == r.f && r2.t == r.t;
}
static wstring RuleLine(const RuleItem& r) {
    wstring s = r.on ? L"" : L"#끔 ";
    switch (r.kind) {
    case 1: s += L"줄삭제: " + r.f; break;
    case 2: s += L"정규식: " + r.f + L" => " + r.t; break;
    case 3: s += L"줄삭제정규식: " + r.f; break;
    default: s += r.f + L" => " + r.t; break;
    }
    while (!s.empty() && s.back() == L' ') s.pop_back();  // 지우기 규칙: "찾을 말 =>"
    return s;
}
// 글 → 규칙 목록 (끈 규칙 "#끔 "도 읽음)
static std::vector<RuleItem> RulesFromText(const wstring& w, std::vector<wstring>* comments = nullptr) {
    std::vector<RuleItem> v;
    size_t i = 0;
    while (i <= w.size()) {
        size_t e = w.find(L'\n', i);
        if (e == wstring::npos) e = w.size();
        wstring line = w.substr(i, e - i);
        i = e + 1;
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ' || line.back() == L'\t')) line.pop_back();
        size_t a = 0;
        while (a < line.size() && (line[a] == L' ' || line[a] == L'\t' || line[a] == 0xFEFF)) ++a;
        line = line.substr(a);
        bool on = true;
        if (line.compare(0, 3, L"#끔 ") == 0) {
            on = false;
            size_t k = 3; while (k < line.size() && (line[k] == L' ' || line[k] == L'\t')) ++k;
            line = line.substr(k);
        } else if (line.empty()) continue;
        else if (line[0] == L'#') {  // 설명 줄은 그대로 남김 (프로그램이 붙이는 머리줄은 빼고)
            if (comments && line.find(L"야문 클린리더 바꾸기·지우기 목록") == wstring::npos) comments->push_back(line);
            continue;
        }
        RuleItem r;
        if (ParseRuleLine(line, r)) { r.on = on; v.push_back(r); }
    }
    return v;
}
static void ParseRules(const wstring& w) {
    g_ruleReplace.clear();
    g_ruleDelete.clear();
    g_ruleRegex.clear();
    g_ruleRegexDel.clear();
    g_ruleErrors.clear();
    int lineNo = 0;
    auto valid = [&](const wstring& pat) {
        try { std::wregex re(pat, std::regex::ECMAScript); return true; }
        catch (...) { g_ruleErrors += L"\n" + std::to_wstring(lineNo) + L"번째 줄: " + pat; return false; }
    };
    size_t i = 0;
    while (i <= w.size()) {
        size_t e = w.find(L'\n', i);
        if (e == wstring::npos) e = w.size();
        wstring line = w.substr(i, e - i);
        i = e + 1;
        lineNo++;
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ' || line.back() == L'\t')) line.pop_back();
        size_t a = 0;
        while (a < line.size() && (line[a] == L' ' || line[a] == L'\t' || line[a] == 0xFEFF)) ++a;
        line = line.substr(a);
        if (line.empty() || line[0] == L'#') continue;  // 설명·끈 규칙
        RuleItem r;
        if (!ParseRuleLine(line, r)) continue;
        switch (r.kind) {
        case 0: g_ruleReplace.push_back({WToU32(r.f.data(), r.f.size()), WToU32(r.t.data(), r.t.size())}); break;
        case 1: g_ruleDelete.push_back(WToU32(r.f.data(), r.f.size())); break;
        case 2: if (valid(r.f)) g_ruleRegex.push_back({r.f, r.t}); break;
        case 3: if (valid(r.f)) g_ruleRegexDel.push_back(r.f); break;
        }
    }
}
static wstring LoadRulesText() {
    std::string bytes;
    if (!ReadAll(g_rulesPath, bytes)) return wstring(kRulesHelp);
    int enc;
    U32 t = Decode(bytes, enc, 0);
    return U32ToW(NormalizeNL(t), true);
}

// ---------------------------------------------------------------------------
// 컨트롤
static bool g_fold = false;
struct PanelItem { RECT rc; wstring text; int kind; };  // kind 0 그룹 제목, 1 라벨, 2 흐린 설명
static std::vector<PanelItem> g_items;
static std::vector<PanelItem> g_readItems;  // 읽기 모드 보기 설정 줄의 이름표
static RECT g_rcModeSeg;                    // 모드 전환 묶음
static bool g_showTitle = true;             // 도구줄에 프로그램 이름 표시
struct Card { RECT rc; int strip; };   // strip: 제목 줄 높이 (0 = 제목 줄 없음)
static std::vector<Card> g_cards;      // 옵션 묶음·읽기 모드 보기 설정의 상자
static int g_panelNeedW = 0, g_viewNeedW = 0;  // 옵션 칸 / 보기 설정 줄이 한 줄에 들어가는 창 안쪽 폭
static int g_toolBtnLeft = 0;          // 도구줄 버튼들의 왼쪽 끝
static RECT g_rcTool, g_rcPanel, g_rcSrcHead, g_rcDstHead;
static std::vector<RECT> g_chipRc;
static std::vector<int> g_chipIdx;

static bool IsCheck(int id) {
    return id == ID_COLLAPSE || id == ID_JUNK || id == ID_SYNC || id == ID_RESTORE || id == ID_HANJA || id == ID_RP_CASE || id == ID_RP_WORD ||
           id == ID_RP_UP || id == ID_RP_REGEX || id == ID_RP_JOSA || id == ID_RL_REGEX || id == ID_RL_LINE || id == ID_CHG;
}

static LRESULT CALLBACK BtnProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    switch (msg) {
    case WM_MOUSEMOVE:
        if (!(GetWindowLongPtrW(h, GWLP_USERDATA) & 1)) {
            SetWindowLongPtrW(h, GWLP_USERDATA, GetWindowLongPtrW(h, GWLP_USERDATA) | 1);
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            InvalidateRect(h, nullptr, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        SetWindowLongPtrW(h, GWLP_USERDATA, GetWindowLongPtrW(h, GWLP_USERDATA) & ~1);
        InvalidateRect(h, nullptr, FALSE);
        break;
    case WM_LBUTTONDBLCLK:
        return DefSubclassProc(h, WM_LBUTTONDOWN, wp, lp);
    case WM_SETCURSOR:
        SetCursor(LoadCursor(nullptr, IDC_HAND));
        return TRUE;
    case WM_ERASEBKGND:
        return 1;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static HWND Mk(const wchar_t* cls, const wchar_t* text, DWORD style, int id, DWORD ex = 0, HFONT f = nullptr) {
    HWND h = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g_hwnd,
                             (HMENU)(INT_PTR)id, g_hInst, nullptr);
    SendMessageW(h, WM_SETFONT, (WPARAM)(f ? f : g_uiFont), TRUE);
    return h;
}
static HWND MkBtn(int id, const wchar_t* text) {
    HWND h = Mk(L"BUTTON", text, BS_OWNERDRAW | WS_TABSTOP, id);
    SetWindowSubclass(h, BtnProc, 0, 0);
    return h;
}
static HWND MkCheck(int id, const wchar_t* text, bool on) {
    HWND h = MkBtn(id, text);
    SetToggle(h, on);
    return h;
}
// 배색 목록 항목: 그 배색의 바탕색 위에 이름을 글자색으로 (색과 이름이 함께 보여 따로 설명이 필요 없음)
static void DrawColorChip(HDC dc, RECT r, int idx, COLORREF edge) {
    COLORREF fg, bg;
    ViewColorsOf(idx, fg, bg);
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        FillRound(g, r, S(3), bg, edge);
    }
    wchar_t buf[128];
    int n = (int)SendMessageW(g_cbVColor, CB_GETLBTEXT, idx, (LPARAM)buf);
    RECT tr = {r.left + S(8), r.top, r.right - S(4), r.bottom};
    DrawTxt(dc, wstring(buf, n > 0 ? n : 0), tr, g_uiFont, fg, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
}
// 선택목록: 닫힌 모양을 직접 그림 (둥근 테두리 + 가는 화살표, 마우스를 올리면 테두리 강조)
static LRESULT CALLBACK ComboProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        int w = rc.right, hh = rc.bottom;
        if (w > 0 && hh > 0) {
            HDC dc = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, w, hh);
            HGDIOBJ ob = SelectObject(dc, bmp);
            FillRect2(dc, rc, ref ? col::panel : col::card);  // 모서리 바깥: 놓인 곳의 바탕색
            bool hover = (GetWindowLongPtrW(h, GWLP_USERDATA) & 1) != 0;
            bool open = SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0) != 0;
            bool focus = GetFocus() == h;
            bool dis = !IsWindowEnabled(h);
            COLORREF edge = dis ? col::panelLine : (open || focus) ? col::accent : hover ? col::comboHoverEdge : col::border;
            COLORREF arrow = dis ? col::boxBorder : (open || hover) ? col::accent : col::faint;
            int sel = (int)SendMessageW(h, CB_GETCURSEL, 0, 0);
            // 배색 칸: 칸 전체를 그 배색으로 칠하고 이름을 그 글자색으로 (칸 안에 또 테두리 상자를 두지 않음)
            bool scheme = sel >= 0 && h == g_cbVColor && !dis;
            COLORREF sfg = 0, sbg = 0;
            if (scheme) {
                ViewColorsOf(sel, sfg, sbg);
                if (!(open || hover)) arrow = sfg;
            }
            {
                Graphics g(dc);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                FillRound(g, rc, S(5), scheme ? sbg : dis ? col::fieldDis : col::field, edge);
                REAL u = (REAL)g_dpi / 96.0f, cx = (REAL)w - 13.0f * u, cy = (REAL)hh / 2.0f;
                Pen pen(GC(arrow), 1.6f * u);
                pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound); pen.SetLineJoin(LineJoinRound);
                PointF pts[3] = {PointF(cx - 3.5f * u, cy - 1.8f * u), PointF(cx, cy + 1.8f * u), PointF(cx + 3.5f * u, cy - 1.8f * u)};
                g.DrawLines(&pen, pts, 3);
            }
            if (scheme) {
                wchar_t buf[128];
                int n = (int)SendMessageW(h, CB_GETLBTEXT, sel, (LPARAM)buf);
                RECT tr = {S(9), 0, w - S(24), hh};
                DrawTxt(dc, wstring(buf, n > 0 ? n : 0), tr, g_uiFont, sfg, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            } else if (sel >= 0) {
                wchar_t buf[128];
                int n = (int)SendMessageW(h, CB_GETLBTEXT, sel, (LPARAM)buf);
                RECT tr = {S(9), 0, w - S(24), hh};
                DrawTxt(dc, wstring(buf, n > 0 ? n : 0), tr, g_uiFont, dis ? col::faint : col::text,
                        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            }
            BitBlt(hdc, 0, 0, w, hh, dc, 0, 0, SRCCOPY);
            SelectObject(dc, ob);
            DeleteObject(bmp);
            DeleteDC(dc);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE:
        if (!(GetWindowLongPtrW(h, GWLP_USERDATA) & 1)) {
            SetWindowLongPtrW(h, GWLP_USERDATA, GetWindowLongPtrW(h, GWLP_USERDATA) | 1);
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            InvalidateRect(h, nullptr, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        SetWindowLongPtrW(h, GWLP_USERDATA, GetWindowLongPtrW(h, GWLP_USERDATA) & ~1);
        InvalidateRect(h, nullptr, FALSE);
        break;
    case WM_SETFOCUS: case WM_KILLFOCUS: case WM_ENABLE: case CB_SETCURSEL: {
        LRESULT r = DefSubclassProc(h, msg, wp, lp);
        InvalidateRect(h, nullptr, FALSE);
        return r;
    }
    }
    return DefSubclassProc(h, msg, wp, lp);
}
static HWND MkCombo(int id, std::initializer_list<const wchar_t*> items, int sel) {
    HWND h = Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_TABSTOP | WS_VSCROLL, id);
    SetWindowSubclass(h, ComboProc, 0, 0);
    for (auto s : items) SendMessageW(h, CB_ADDSTRING, 0, (LPARAM)s);
    int cnt = (int)items.size();
    SendMessageW(h, CB_SETCURSEL, (sel >= 0 && sel < cnt) ? sel : 0, 0);
    CbRemember(h);
    return h;
}
// 글 칸에 파일을 놓으면 (읽기 모드처럼 고칠 수 없는 칸이어도) 열기와 똑같이 처리
// 칸이 새로 만들어질 수 있으므로 바로 열지 않고 메인 창에 넘김
static bool RpUndoAll();
static bool DocUndoRestore();
// Tested B mode: Windows wheel settings + immediate RichEdit scrolling (no delayed inertia).
static bool HandleRichEditWheel(HWND h, WPARAM wp) {
    if (GET_KEYSTATE_WPARAM(wp) & (MK_CONTROL | MK_SHIFT)) return false;
    const int delta = GET_WHEEL_DELTA_WPARAM(wp);
    int& remainder = g_wheelRemainder[h == g_src ? 0 : 1];
    const int total = remainder + delta;
    const int ticks = total / WHEEL_DELTA;
    remainder = total % WHEEL_DELTA; // high-resolution wheel partial deltas
    if (!ticks) return true;
    UINT configuredLines = 3;
    if (!SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &configuredLines, 0))
        configuredLines = 3;
    if (configuredLines == 0) return true;
    if (configuredLines == WHEEL_PAGESCROLL) {
        WPARAM cmd = ticks > 0 ? SB_PAGEUP : SB_PAGEDOWN;
        for (int i = 0; i < std::abs(ticks); ++i) SendMessageW(h, EM_SCROLL, cmd, 0);
        return true;
    }
    RECT rect = {};
    SendMessageW(h, EM_GETRECT, 0, (LPARAM)&rect);
    int lineH = 16;
    HDC dc = GetDC(h);
    if (dc) {
        HFONT font = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);
        HGDIOBJ prev = font ? SelectObject(dc, font) : nullptr;
        TEXTMETRICW tm = {};
        if (GetTextMetricsW(dc, &tm))
            lineH = std::max(1, (int)(tm.tmHeight + tm.tmExternalLeading));
        if (prev) SelectObject(dc, prev);
        ReleaseDC(h, dc);
    }
    const int visible = std::max<int>(1, (int)((rect.bottom - rect.top) / lineH) - 1);
    const int perNotch = std::min((int)configuredLines, visible);
    SendMessageW(h, EM_LINESCROLL, 0, (LPARAM)(-ticks * perNotch));
    return true;
}
static LRESULT CALLBACK DropProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_MOUSEWHEEL && HandleRichEditWheel(h, wp)) return 0;
    if (msg == WM_DROPFILES) {
        if (!PostMessageW(g_hwnd, WM_DROPFILES, wp, 0)) DragFinish((HDROP)wp);
        return 0;
    }
    if (msg == WM_COPY || msg == WM_CUT) { if (DmCopySel(h, msg == WM_CUT)) return 0; }
    if (msg == WM_PASTE && IsRichMode(h)) {  // 서식 텍스트 방식의 칸: 글자만 붙여 넣음
        UseBaseFontAtCaret(h);
        SendMessageW(h, EM_PASTESPECIAL, CF_UNICODETEXT, 0);
        return 0;
    }
    if ((msg == WM_CHAR && wp >= 0x20) || msg == WM_IME_STARTCOMPOSITION) UseBaseFontAtCaret(h);
    if (msg == WM_LBUTTONDOWN && GetKeyState(VK_SHIFT) >= 0) {  // 선택한 글을 끌어 옮기지 않도록: 선택 위를 누르면 선택을 풀고 시작
        DispMap* m = DmOf(h);
        if (m && m->on) {
            CHARRANGE cr; SendMessageW(h, EM_EXGETSEL, 0, (LPARAM)&cr);
            if (cr.cpMax > cr.cpMin) {
                POINTL pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                long ci = (long)SendMessageW(h, EM_CHARFROMPOS, 0, (LPARAM)&pt);
                if (ci >= cr.cpMin && ci <= cr.cpMax) SendMessageW(h, EM_SETSEL, ci, ci);
            }
        }
    }
    if (msg == WM_KEYDOWN) {
        bool ctl = GetKeyState(VK_CONTROL) < 0, sh = GetKeyState(VK_SHIFT) < 0;
        bool copy = ctl && !sh && (wp == 'C' || wp == VK_INSERT), cut = (ctl && !sh && wp == 'X') || (sh && !ctl && wp == VK_DELETE);
        if ((copy || cut) && DmCopySel(h, cut)) return 0;
        if (((ctl && !sh && wp == 'V') || (sh && !ctl && wp == VK_INSERT)) && IsRichMode(h)) {  // 서식 텍스트 방식: 글자만 붙여 넣음
            UseBaseFontAtCaret(h);
            SendMessageW(h, EM_PASTESPECIAL, CF_UNICODETEXT, 0);
            return 0;
        }
        if (ctl && !sh && wp == 'Z' && DocUndoRestore()) return 0;            // 바로 앞의 [붙여넣기]·[지우기] 되돌리기
        if (ctl && !sh && wp == 'Z' && h == g_dst && RpUndoAll()) return 0;  // 바로 앞의 "모두 바꾸기" 되돌리기
    }
    return DefSubclassProc(h, msg, wp, lp);
}
static HWND MkRich(int id) {
    HWND h = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                             WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | ES_NOHIDESEL,
                             0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)id, g_hInst, nullptr);
    SendMessageW(h, EM_SETTEXTMODE, TM_PLAINTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
    SendMessageW(h, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    LRESULT lo = SendMessageW(h, EM_GETLANGOPTIONS, 0, 0);
    SendMessageW(h, EM_SETLANGOPTIONS, 0, lo & ~(IMF_AUTOFONT | IMF_AUTOFONTSIZEADJUST | IMF_DUALFONT));
    SendMessageW(h, WM_SETFONT, (WPARAM)g_edFont, TRUE);
    SendMessageW(h, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_DROPFILES | ENM_SELCHANGE);
    // 고급 글자 배치(Uniscribe): 폭이 없는 서식 문자를 메모장처럼 폭 0으로 그림 (글자는 그대로)
    SendMessageW(h, EM_SETTYPOGRAPHYOPTIONS, TO_ADVANCEDTYPOGRAPHY, TO_ADVANCEDTYPOGRAPHY);
    RevokeDragDrop(h);  // 글 칸 자체의 끌어놓기 대신 파일 놓기(WM_DROPFILES)로 받음
    DragAcceptFiles(h, TRUE);
    SetWindowSubclass(h, DropProc, 1, 0);
    ApplyScrollTheme(h);
    return h;
}


// ---------------------------------------------------------------------------
// 읽던 위치 기억 (파일마다)
static wstring PosKey(const wstring& path) {
    unsigned long long h = 1469598103934665603ULL;
    for (wchar_t c : path) {
        wchar_t l = (c >= L'A' && c <= L'Z') ? (wchar_t)(c + 32) : c;
        h ^= (unsigned)l; h *= 1099511628211ULL;
    }
    wchar_t buf[20]; swprintf(buf, 20, L"%016llx", h);
    return buf;
}
static void SaveReadPos() {
    if (g_posPath.empty() || g_ini.empty() || g_out.empty() || RichLen(g_dst) <= 0) return;
    long top = GlobalTop();
    if (g_pendingTop > top) top = g_pendingTop;  // 큰 글을 앞부분만 보는 중이면 기억해 둔 자리 유지
    if (top <= 0) {  // 맨 처음이면 기록을 지움
        WritePrivateProfileStringW(L"pos", PosKey(g_posPath).c_str(), nullptr, g_ini.c_str());
        return;
    }
    wstring v = std::to_wstring(top) + L"," + std::to_wstring((long)g_out.size()) + L"," + std::to_wstring((long)(time(nullptr) / 60));
    WritePrivateProfileStringW(L"pos", PosKey(g_posPath).c_str(), v.c_str(), g_ini.c_str());
    // 파일이 200개를 넘으면 오래된 것부터 지워 150개만 남김
    std::vector<wchar_t> buf(64 * 1024);
    DWORD got = GetPrivateProfileSectionW(L"pos", buf.data(), (DWORD)buf.size(), g_ini.c_str());
    if (got == 0 || got >= buf.size() - 2) return;
    struct E { wstring line; long stamp; };
    std::vector<E> es;
    for (const wchar_t* q = buf.data(); *q; q += wcslen(q) + 1) {
        long a = 0, b = 0, st = 0;
        const wchar_t* eq = wcschr(q, L'=');
        if (eq) swscanf(eq + 1, L"%ld,%ld,%ld", &a, &b, &st);
        es.push_back({q, st});
    }
    if (es.size() <= (size_t)g_adv.posMax + 50) return;  // 고급 설정 posmax(기본 150)보다 50개 넘게 쌓이면 정리
    std::sort(es.begin(), es.end(), [](const E& x, const E& y) { return x.stamp > y.stamp; });
    es.resize((size_t)g_adv.posMax);
    wstring sec;
    for (auto& e : es) { sec += e.line; sec += L'\0'; }
    sec += L'\0';
    WritePrivateProfileSectionW(L"pos", sec.c_str(), g_ini.c_str());
}
static void LoadWantPos(const wstring& path) {
    g_wantIdx = -1; g_wantLen = 0;
    if (g_ini.empty()) return;
    wchar_t buf[64] = {};
    GetPrivateProfileStringW(L"pos", PosKey(path).c_str(), L"", buf, 64, g_ini.c_str());
    long a = 0, b = 0;
    if (swscanf(buf, L"%ld,%ld", &a, &b) == 2 && a > 0 && b > 0) { g_wantIdx = a; g_wantLen = b; }
}

// 읽기 모드: 한 쪽 넘김 (화면 맨 아래 줄이 다음 쪽 첫 줄이 됨)
static void PageFlip(int dir) {
#ifdef MEASURE
    LARGE_INTEGER pf0; QueryPerformanceCounter(&pf0);
    struct FlipLog {
        LARGE_INTEGER a;
        ~FlipLog() {
            LARGE_INTEGER b; QueryPerformanceCounter(&b);
            LARGE_INTEGER f; QueryPerformanceFrequency(&f);
            long long ms = (b.QuadPart - a.QuadPart) * 1000 / f.QuadPart;
            if (meas::flipPending) {  // 열고 나서 첫 쪽 넘김
                meas::flipPending = false;
                meas::LogLine(L"[첫 쪽 넘김] " + meas::Num(ms) + L" ms" + (meas::mon ? L" (줄 나눔 지켜보는 중)" : L"") + L"\r\n\r\n");
                SetStatus(L"측정판: 첫 쪽 넘김 " + meas::Num(ms) + L" ms");
            }
        }
    } flipLog{pf0};
#endif
    RECT fr; SendMessageW(g_dst, EM_GETRECT, 0, (LPARAM)&fr);
    long first = (long)SendMessageW(g_dst, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (dir > 0) {  // 화면 맨 아래(잘린) 줄이 다음 쪽 맨 위로
        POINTL pt = {fr.left + 1, fr.bottom - 2};
        long ci = (long)SendMessageW(g_dst, EM_CHARFROMPOS, 0, (LPARAM)&pt);
        long last = (long)SendMessageW(g_dst, EM_EXLINEFROMCHAR, 0, ci);
        if (last <= first) last = first + 1;
        // 쪽 맨 위가 빈 줄이면 건너뜀. 다음 줄이 있는지는 그 줄만 물어봄
        // (전체 줄 수를 물으면 큰 글은 글 끝까지 줄 나눔이 끝날 때까지 기다리게 됨)
        for (int k = 0; k < 3; ++k) {
            long ci2 = (long)SendMessageW(g_dst, EM_LINEINDEX, last, 0);
            if (ci2 < 0 || SendMessageW(g_dst, EM_LINELENGTH, ci2, 0) > 0) break;
            if ((long)SendMessageW(g_dst, EM_LINEINDEX, last + 1, 0) < 0) break;  // 마지막 줄
            ++last;
        }
        long c = (long)SendMessageW(g_dst, EM_LINEINDEX, last, 0);
        if (c >= 0 && ci >= 0) ScrollToChar(g_dst, c);
    } else if (first > 0) {  // 지금 맨 위 줄이 앞쪽 화면의 맨 아래 줄이 되도록
        long fc = (long)SendMessageW(g_dst, EM_LINEINDEX, first, 0);
        POINTL a = {}, b = {};
        SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&a, fc);
        SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&b, (long)SendMessageW(g_dst, EM_LINEINDEX, first + 1, 0));
        int lh = b.y > a.y ? b.y - a.y : S(20);
        int room = (fr.bottom - fr.top) - lh;  // 새 맨 위 줄 ~ 지금 맨 위 줄 사이에 들어갈 높이
        long t = first - 1;
        for (long k = first - 1; k >= 0 && first - k < 400; --k) {
            POINTL p = {};
            SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&p, (long)SendMessageW(g_dst, EM_LINEINDEX, k, 0));
            if (a.y - p.y > room) break;
            t = k;
        }
        ScrollToChar(g_dst, (long)SendMessageW(g_dst, EM_LINEINDEX, t, 0));
    }
    {   // 커서도 보이는 첫 줄로 (화살표 키를 눌렀을 때 예전 자리로 튀지 않게)
        bool os = g_syncing; g_syncing = true;
        long c = TopChar(g_dst);
        SendMessageW(g_dst, EM_SETSEL, c, c);
        g_syncing = os;
    }
}
static int ReadPercent() {
    SCROLLINFO si = {sizeof(si), SIF_ALL};
    if (!GetScrollInfo(g_dst, SB_VERT, &si) || si.nMax <= si.nMin) return RichLen(g_dst) > 0 ? 100 : 0;
    double span = (double)si.nMax - si.nMin + 1;
    double seen = (double)si.nPos - si.nMin + std::max<UINT>(si.nPage, 1);
    double f = seen / span;
    if (f > 1) f = 1;
    int pct = (int)(f * 100.0 + 0.5);
    return pct > 100 ? 100 : pct < 0 ? 0 : pct;
}
static void SetReading(bool on);
// 결과 창: 읽기 모드에서 위쪽·아래쪽 클릭으로 쪽 넘김
// 위쪽·왼쪽 = 앞 쪽, 아래쪽·오른쪽 = 다음 쪽 (가운데만 넘기지 않음)
static bool InFlipZone(HWND h, int x, int y, int* dir) {
    RECT r; GetClientRect(h, &r);
    int hh = r.bottom - r.top, ww = r.right - r.left;
    if (hh <= 0 || ww <= 0) return false;
    if (y < hh / 3) { *dir = -1; return true; }
    if (y > hh * 2 / 3) { *dir = 1; return true; }
    if (x < ww / 4) { *dir = -1; return true; }
    if (x > ww * 3 / 4) { *dir = 1; return true; }
    return false;
}
static void SetFullscreen(bool on);
static void StepFontSize(int dir);
static void AutoArm();
static void AutoStop(const wchar_t* why);
static void ScrPause();           // 자동 스크롤: 잠시 멈춤 ↔ 계속
static void TtsPause(bool on);    // 소리 내어 읽기: 잠시 멈춤 ↔ 계속
static bool TtsKey(WPARAM wp, LPARAM lp);
static void TtsClick(int x, int y);   // 소리 내어 읽는 중의 클릭: 그 문장부터 / 잠시 멈춤
static long TtsPick(int x, int y);
static void ScrSpeed(int dir);    // 자동 스크롤: 빠르기 한 단계 (1 = 빠르게)
// 글 앞 목차 클릭 (읽기 모드, 수정 모드가 아닐 때): 아래 TocInsert 뒤에 있음
static int TocHitAt(int x, int y);     // 마우스 아래 목차 줄 번호 (없으면 -1)
static void TocHoverSet(int idx);      // 마우스를 올린 목차 줄 밑줄 (-1: 지움)
static void TocClickJump(int idx);     // 그 목차 줄의 본문 회차로 이동
static void TocHoverPaint(HWND h);     // 밑줄 그리기 (글 칸을 그린 뒤)
static void ChapEmphTick();            // 읽기 모드: 회차 제목 강조 (v2.5.8)
// 수정 모드 (읽기 모드에서만): 켜면 결과 칸 잠금을 풀고, 끄면 고친 글을 정리 결과에 옮긴 뒤 다시 잠금.
// 켜져 있는 동안 마우스·키는 글 고치기용 (클릭 = 커서 놓기, 끌기 = 선택, Space·PgUp/PgDn·←→ = 보통 편집 동작).
// quiet: 새 글을 열거나 모드를 바꾸는 중이라 안내하지 않음
static void SetReadEdit(bool on, bool quiet = false) {
    if (on == g_readEdit) return;
    if (on) {
        if (!g_reading || g_text.empty() || g_busy) {
            if (!quiet) SetStatus(L"수정은 글을 연 뒤 읽기 모드에서 할 수 있습니다.");
            return;
        }
        AutoStop(nullptr);  // 고치는 동안 쪽이 저절로 넘어가면 안 됨
        TocHoverSet(-1);    // 목차 줄 밑줄은 읽기 때만
        g_readEdit = true;
        ChapEmphTick();     // 회차 제목 강조를 지움 (치는 글자가 강조 모양을 이어받지 않게)
        SendMessageW(g_dst, EM_SETREADONLY, FALSE, 0);
        {   // 커서는 보이는 첫 줄 맨 앞에 (예전 자리로 화면이 튀지 않게)
            bool os = g_syncing; g_syncing = true;
            long c = TopChar(g_dst);
            SendMessageW(g_dst, EM_SETSEL, c, c);
            g_syncing = os;
        }
        SetFocus(g_dst);
        if (!quiet) SetStatus(L"수정 모드: 글을 바로 고칠 수 있습니다 (클릭 = 커서 놓기, 끌기 = 선택).   끝내기: [수정] 단추 또는 Esc");
    } else {
        g_readEdit = false;
        EditCommit();
        if (g_reading) SendMessageW(g_dst, EM_SETREADONLY, TRUE, 0);
        if (!quiet) SetStatus(g_dstDirty ? L"수정 모드를 끝냈습니다. 고친 내용을 파일에 남기려면 [저장]하세요." : L"수정 모드를 끝냈습니다.");
        if (g_reading) SetFocus(g_dst);
    }
    if (g_btnEdit) InvalidateRect(g_btnEdit, nullptr, FALSE);
}
static LRESULT CALLBACK DstProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (g_reading && g_readEdit) {  // 수정 모드: 쪽 넘김 클릭·키를 쓰지 않고 글 칸 본래 동작 (커서·선택·입력)
        switch (msg) {
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) { SetReadEdit(false); return 0; }
            break;
        case WM_CHAR:
            if (wp == 27) return 0;
            break;
        case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: case WM_MBUTTONUP:
            return 0;  // 휠 단추: 수정 중에는 쪽을 넘기지 않음
        case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: case WM_XBUTTONUP:
            return TRUE;  // 마우스 옆 단추: 수정 중에는 쪽을 넘기지 않음
        case WM_MOUSEWHEEL:  // Ctrl+휠: 글자 크기 (읽기 모드와 같음)
            if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) { StepFontSize(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1); return 0; }
            break;
        }
    } else if (g_reading) {
        int dir = 0;
        // 화면이 움직이기 전에 목차 줄 밑줄을 지움 (밀려 올라간 밑줄이 다른 줄에 남지 않게)
        if (msg == WM_MOUSEWHEEL || msg == WM_VSCROLL || msg == WM_KEYDOWN || msg == WM_MBUTTONDOWN || msg == WM_XBUTTONDOWN) TocHoverSet(-1);
        if (g_scrMs > 0) {  // 자동 스크롤 중: 클릭·Space = 잠시 멈춤/계속, ↑·↓ = 빠르기 (그 밖의 키·휠은 아래 보통 읽기 동작)
            switch (msg) {
            case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: SetFocus(h); ScrPause(); return 0;
            case WM_MOUSEMOVE: return 0;
            case WM_SETCURSOR:
                if (LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursor(nullptr, IDC_ARROW)); return TRUE; }
                break;
            case WM_KEYDOWN:
                if (wp == VK_SPACE) { if (!(lp & (1 << 30))) ScrPause(); return 0; }  // 누르고 있어도 한 번만
                if (wp == VK_UP || wp == VK_DOWN) { ScrSpeed(wp == VK_UP ? 1 : -1); return 0; }
                break;
            }
        }
        if (g_ttsOn) {  // 소리 내어 읽는 중: 다른 문장 클릭 = 거기부터, 지금 문장·빈 곳 클릭과 Space = 잠시 멈춤/계속, ←·→ = 앞·뒤 문장, ↑·↓ = 빠르기
            switch (msg) {
            case WM_LBUTTONDOWN: SetFocus(h); TtsClick((short)LOWORD(lp), (short)HIWORD(lp)); return 0;
            case WM_LBUTTONDBLCLK: return 0;
            case WM_MOUSEMOVE: return 0;
            case WM_SETCURSOR:
                if (LOWORD(lp) == HTCLIENT) {
                    POINT p; GetCursorPos(&p); ScreenToClient(h, &p);
                    SetCursor(LoadCursor(nullptr, TtsPick(p.x, p.y) >= 0 ? IDC_HAND : IDC_ARROW)); return TRUE;
                }
                break;
            case WM_KEYDOWN: if (TtsKey(wp, lp)) return 0; break;
            }
        }
        switch (msg) {
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
            int ti = TocHitAt((short)LOWORD(lp), (short)HIWORD(lp));  // 글 앞 목차 줄: 그 회차로 (줄 끝 빈 곳 포함)
            if (ti >= 0) { SetFocus(h); TocClickJump(ti); AutoArm(); return 0; }
            if (InFlipZone(h, (short)LOWORD(lp), (short)HIWORD(lp), &dir)) { SetFocus(h); PageFlip(dir); AutoArm(); return 0; }
            break;
        }
        case WM_MOUSEMOVE: {
            int ti = TocHitAt((short)LOWORD(lp), (short)HIWORD(lp));
            TocHoverSet(ti);
            if (ti >= 0) { TRACKMOUSEEVENT te = {sizeof(te), TME_LEAVE, h, 0}; TrackMouseEvent(&te); }
            break;
        }
        case WM_MOUSELEAVE:
            TocHoverSet(-1);
            break;
        case WM_PAINT: {
            LRESULT r = DefSubclassProc(h, msg, wp, lp);
            TocHoverPaint(h);
            return r;
        }
        // 휠 단추(가운데 단추) = 다음 쪽, 마우스 옆 단추 = 뒤로 앞 쪽 / 앞으로 다음 쪽 (한 손으로 넘기기)
        case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK:
            SetFocus(h); PageFlip(1); AutoArm(); return 0;
        case WM_MBUTTONUP:
            return 0;
        case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK:
            SetFocus(h); PageFlip(GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? -1 : 1); AutoArm(); return TRUE;
        case WM_XBUTTONUP:
            return TRUE;  // (처리했다고 알려야 Windows가 "뒤로·앞으로" 명령을 따로 보내지 않음)
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT p; GetCursorPos(&p); ScreenToClient(h, &p);
                if (TocHitAt(p.x, p.y) >= 0 || InFlipZone(h, p.x, p.y, &dir)) { SetCursor(LoadCursor(nullptr, IDC_HAND)); return TRUE; }
            }
            break;
        case WM_KEYDOWN:
            if (wp == VK_SPACE) { PageFlip(GetKeyState(VK_SHIFT) < 0 ? -1 : 1); AutoArm(); return 0; }
            if (wp == VK_NEXT) { PageFlip(1); AutoArm(); return 0; }
            if (wp == VK_PRIOR) { PageFlip(-1); AutoArm(); return 0; }
            if ((wp == VK_LEFT || wp == VK_RIGHT) && GetKeyState(VK_SHIFT) >= 0 && GetKeyState(VK_CONTROL) >= 0) {  // ←·→ 키: 앞·다음 쪽
                PageFlip(wp == VK_RIGHT ? 1 : -1); AutoArm(); return 0;
            }
            if (wp == VK_ESCAPE) {  // 자동 넘김 → 전체 화면 → 읽기 모드 순서로 닫음
                if (g_ttsOn) AutoStop(L"소리 내어 읽기를 끝냈습니다.");
                else if (g_scrMs > 0) AutoStop(L"자동 스크롤을 멈췄습니다.");
                else if (g_autoSec > 0) AutoStop(L"자동 넘김을 멈췄습니다.");
                else if (g_fullscreen) SetFullscreen(false);
                else SetReading(false);
                return 0;
            }
            break;
        case WM_CHAR:
            if (wp == L' ' || wp == 27) return 0;
            break;
        case WM_MOUSEWHEEL:  // Ctrl+휠: 글자 크기 (확대 대신)
            if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) { StepFontSize(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1); return 0; }
            break;
        }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static void UpdateSwatches() {
    if (g_btnVFg) InvalidateRect(g_btnVFg, nullptr, FALSE);
    if (g_btnVBg) InvalidateRect(g_btnVBg, nullptr, FALSE);
}
// 보기 설정을 두 창에 적용
// 결과 창을 비우고 글꼴·모양을 정한 뒤 글을 다시 넣음 (보던 곳 유지)
// 긴 글에 글꼴·줄 간격을 바로 적용하면 글 전체를 여러 번 다시 배치해 느려서 이렇게 함
static void ReloadDst(long top) {
    EditCommit();  // 큰 글을 읽기 모드에서 고친 중이면 먼저 정리 결과에 옮김 (다시 넣을 때 g_out을 씀)
    bool dirty = g_dstDirty;
    bool fromOut = g_preview || !dirty;  // 직접 고친 적이 없으면 정리 결과에서 다시
    wstring keep;
    if (!fromOut) keep = GetRichText(g_dst);
    {
        bool ol = g_loading; g_loading = true;
        SETTEXTEX st = {ST_DEFAULT, 1200};
        if (RichLen(g_dst) > 20000) RecreateRich(g_dst);  // 긴 글은 새 칸으로
        else SendMessageW(g_dst, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)L"");
        SendMessageW(g_dst, WM_SETFONT, (WPARAM)(g_reading ? g_readFont : g_edFont), FALSE);
        g_loading = ol;
    }
    MEAS_MARK(L"결과 칸 비우기(새 칸)·글꼴 정하기");
    Layout();
    MEAS_MARK(L"창 배치(빈 칸)");
    if (fromOut) ShowResultText();
    else SetRichText(g_dst, keep);
    g_dstDirty = dirty;
    GoToGlobal(top);
    MEAS_MARK(top > 0 ? L"보던 곳으로 이동" : L"맨 처음으로 (이동 없음)");
    if (MEAS_ON()) {
        MEAS_NOTE(L"글자 수: 결과 " + meas::Num((long long)g_out.size()) + L"자" + (g_preview && !g_reading ? L" (정리 모드: 앞부분만 화면에)" : L" (화면에 전체)"));
        PostMessageW(g_hwnd, WM_APP_MEAS, 0, 0);
    }
}
// 보기 설정 적용: 글꼴·크기·줄 간격은 다시 넣기, 색·여백은 그대로 적용
static void ApplyView(bool fontChanged, bool relayout) {
    HFONT old = nullptr;
    if (fontChanged) { old = g_readFont; g_readFont = MakeReadFont(); }
    if (g_reading) {
        SetCursor(LoadCursor(nullptr, IDC_WAIT));
        if (fontChanged || relayout) { MEAS_BEGIN(L"보기 설정 바꾸기 (글꼴·크기·줄 간격 등)"); ReloadDst(GlobalTop()); }
        else { RecolorEdit(g_dst); Layout(); }
    }
    if (old) DeleteObject(old);  // 결과 창은 이미 새 글꼴을 씀
    UpdateSwatches();
    for (HWND e : {g_src, g_dst}) RedrawWindow(e, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void SaveView() {
    WritePrivateProfileStringW(L"opt", L"vfont", g_vFont.c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"opt", L"vsize", std::to_wstring(g_vSize).c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"opt", L"vcolor3", std::to_wstring(g_vColor).c_str(), g_ini.c_str());
    // 예전 판이 읽는 번호 (전자잉크는 종이 회색으로, 사용자 지정은 예전 8번)
    int old2 = g_vColor == kColorCustom ? 8 : g_vColor == 8 ? 4 : g_vColor;
    WritePrivateProfileStringW(L"opt", L"vcolor2", std::to_wstring(old2).c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"opt", L"vfg", std::to_wstring((unsigned)g_vfg).c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"opt", L"vbg", std::to_wstring((unsigned)g_vbg).c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"opt", L"vline2", std::to_wstring(g_vLine).c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"opt", L"vline", std::to_wstring(std::max(0, g_vLine - 1)).c_str(), g_ini.c_str());  // 예전 판이 읽는 값 (좁게는 보통으로)
    WritePrivateProfileStringW(L"opt", L"vbold", g_vBold ? L"1" : L"0", g_ini.c_str());
    WritePrivateProfileStringW(L"opt", L"vmargin", std::to_wstring(g_vMargin).c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"opt", L"vindent", g_vIndent ? L"1" : L"0", g_ini.c_str());
}
// 색 고르기 창 제목
static UINT_PTR CALLBACK ColorHook(HWND h, UINT msg, WPARAM, LPARAM lp) {
    if (msg == WM_INITDIALOG) { CHOOSECOLORW* cc = (CHOOSECOLORW*)lp; SetWindowTextW(h, (const wchar_t*)cc->lCustData); return TRUE; }
    return 0;
}
static bool PickColor(COLORREF& c, const wchar_t* title) {
    CHOOSECOLORW cc = {sizeof(cc)};
    cc.hwndOwner = g_hwnd;
    cc.rgbResult = c;
    cc.lpCustColors = g_custCols;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT | CC_ENABLEHOOK;
    cc.lpfnHook = ColorHook;
    cc.lCustData = (LPARAM)title;
    if (!ChooseColorW(&cc)) return false;
    c = cc.rgbResult;
    return true;
}
// 글자색 또는 바탕색 하나만 바꿈 → 색 조합은 "사용자 지정"
static void PickViewColor(bool text) {
    COLORREF fg, bg;
    ViewColors(fg, bg);
    COLORREF c = text ? fg : bg;
    if (!PickColor(c, text ? L"글자색 고르기" : L"바탕색 고르기")) return;
    g_vfg = text ? c : fg;
    g_vbg = text ? bg : c;
    g_vColor = kColorCustom;
    SendMessageW(g_cbVColor, CB_SETCURSEL, kColorCustom, 0);
    SaveView();
    ApplyView(false, false);
}

static void SetFullscreen(bool on);
static void ChgModeSwitch(bool reading);
static void SetReading(bool on) {
    if (on == g_reading) return;
    if (!on) SetReadEdit(false, true);  // 정리 모드로: 수정 모드를 끝내고 고친 글을 정리 결과에 옮김
    EditCommit();
    if (!on && g_fullscreen) SetFullscreen(false);
    if (!on) AutoStop(nullptr);
    ChgModeSwitch(on);  // 바뀐 곳 표시는 정리 모드에서만
    MEAS_BEGIN(on ? L"모드 전환 — 정리 → 읽기" : L"모드 전환 — 읽기 → 정리");
    long top = GlobalTop();
    if (on && g_pendingTop > top) top = g_pendingTop;
    SetCursor(LoadCursor(nullptr, IDC_WAIT));
    g_reading = on;
    if (!on && g_srcStale) FillSource();
    MEAS_MARK(L"전환 준비");  // 읽기 모드에서 연 글: 이제 원본 칸을 채움
    SendMessageW(g_dst, EM_SETREADONLY, (on || g_preview) ? TRUE : FALSE, 0);
    ReloadDst(top);  // 글꼴·모양을 바꾸고 (큰 글은 알맞은 부분을) 다시 넣음
    g_pendingTop = (g_preview && !on && top >= RichLen(g_dst) - 1) ? top : -1;  // 정리 모드의 앞부분 밖에서 읽던 자리는 기억
    for (HWND b : {g_btnRead, g_btnTidy, g_btnSave, g_btnToc, g_btnFind, g_btnMark, g_btnAuto, g_btnScroll, g_btnScrSet, g_btnEdit, g_btnTts, g_btnTtsSet, g_btnFull}) InvalidateRect(b, nullptr, FALSE);  // 모드에 따라 모양이 다른 단추
    {   // 커서를 보이는 첫 줄로 (예전 자리에 남지 않게)
        bool os = g_syncing; g_syncing = true;
        long c = TopChar(g_dst);
        SendMessageW(g_dst, EM_SETSEL, c, c);
        g_syncing = os;
    }
    RedrawWindow(g_dst, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW);
    g_readPct = -1;
    if (on) { SetFocus(g_dst); SetTimer(g_hwnd, TIMER_READ, 300, nullptr); }
    else KillTimer(g_hwnd, TIMER_READ);
    IniSet(L"reading", on ? 1 : 0);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------------------
// 읽기 도구: 찾기 · 목차 · 책갈피 · 전체 화면 · 글자 크기
static bool IsInvisibleCh(char32_t u) {
    return u == 0x200B || u == 0x200C || u == 0x200D || u == 0xFEFF || u == 0x2060 || u == 0xAD || u == 0x180E ||
           u == 0x200E || u == 0x200F || (u >= 0x202A && u <= 0x202E) || (u >= 0x2061 && u <= 0x2064) ||
           (u >= 0x2066 && u <= 0x2069) || (u >= 0xFE00 && u <= 0xFE0F);
}
// 찾을 글: 보통은 정리 결과 전체, 정리 모드에서 직접 고친 글이면 지금 보이는 글
static U32 g_findHay;
static bool g_findOnOut = true;
static const U32& FindHay() {
    g_findOnOut = !g_dstDirty;
    if (g_findOnOut) { SeriesFor(g_out); return g_out; }
    wstring w = GetRichText(g_dst);
    g_findHay = NormalizeNL(WToU32(w.data(), w.size()));
    SeriesFor(g_findHay);
    return g_findHay;
}
// 글 위치(코드 포인트) → 결과 칸 글자 위치 (보조 평면 글자는 칸에서 2자리)
static long CpOf(const U32& hay, size_t idx) {
    long cp = (long)idx;
    for (size_t k = 0; k < idx && k < hay.size(); ++k) if (hay[k] >= 0x10000) cp++;
    return cp;
}

// 풍선 도움말: 직접 그린 둥근 말풍선 (부드러운 그림자, 이름 + 흐린 단축키·설명)
// 마우스를 단추에 잠시 올리면 단추 아래(자리가 없으면 위)에 뜨고, 누르거나 메뉴를 열면 사라짐
struct TipItem { HWND h; wstring name, key; };
static std::vector<TipItem> g_tips;
static HWND g_tipWnd = nullptr;    // 도움말 창 (계층 창)
static HWND g_tipHover = nullptr;  // 마우스가 올라간 단추
static HWND g_tipShown = nullptr;  // 지금 도움말이 떠 있는 단추
static HWND g_tipMuted = nullptr;  // 눌렀거나 메뉴를 연 단추: 마우스가 떠날 때까지 다시 띄우지 않음
static DWORD g_tipLastHide = 0;    // 방금까지 떠 있었으면 옆 단추로 옮길 때 바로 띄움
static const UINT_PTR kTipTimer = 1;
static TipItem* TipOf(HWND h) { for (auto& t : g_tips) if (t.h == h) return &t; return nullptr; }
static void TipWindowHide() {
    if (g_tipWnd && IsWindowVisible(g_tipWnd)) { ShowWindow(g_tipWnd, SW_HIDE); g_tipLastHide = GetTickCount(); }
    g_tipShown = nullptr;
}
static void HideTip() {  // 팝업 메뉴·펼친 목록을 열 때 등
    if (g_tipWnd) KillTimer(g_tipWnd, kTipTimer);
    TipWindowHide();
    if (g_tipHover) g_tipMuted = g_tipHover;
}
static void ShowTipNow(HWND b) {
    TipItem* t = TipOf(b);
    if (!t || !g_tipWnd || !IsWindowVisible(b)) return;
    HDC sdc = GetDC(nullptr);
    Gdiplus::Font font(sdc, g_smallFont);
    StringFormat sf(StringFormat::GenericTypographic());
    sf.SetFormatFlags(sf.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces | StringFormatFlagsNoWrap);
    RectF rn, rk;
    {
        Graphics mg(sdc);
        mg.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        mg.MeasureString(t->name.c_str(), -1, &font, PointF(0, 0), &sf, &rn);
        if (!t->key.empty()) mg.MeasureString(t->key.c_str(), -1, &font, PointF(0, 0), &sf, &rk);
    }
    const int padX = S(8), padY = S(4), gap = S(8), sh = S(4), rad = S(4);
    int wName = (int)ceil(rn.Width) + 1, wKey = t->key.empty() ? 0 : (int)ceil(rk.Width) + 1;
    int th = std::max((int)ceil(rn.Height), MeasureH(g_smallFont));
    int bw = padX * 2 + wName + (wKey ? gap + wKey : 0), bh = padY * 2 + th;
    int W = bw + sh * 2, H = bh + sh * 2;
    RECT br; GetWindowRect(b, &br);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromRect(&br, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wa = mi.rcWork;
    int x = (br.left + br.right) / 2 - bw / 2, y = br.bottom + S(4);
    if (y + bh > wa.bottom) y = br.top - S(4) - bh;  // 아래에 자리가 없으면 위로
    if (x + bw > wa.right - S(4)) x = wa.right - S(4) - bw;
    if (x < wa.left + S(4)) x = wa.left + S(4);
    // 메뉴보다 눈에 띄지 않게: 밝은 테마는 흰 바탕 + 옅은 테두리, 어두운 테마는 메뉴보다 조금 밝은 회색
    COLORREF bg = col::field, edge = col::border;
    COLORREF tc = col::text, kc = col::faint;
    Bitmap bmp(W, H, PixelFormat32bppPARGB);
    {
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));
        for (int k = sh; k >= 1; --k) {  // 부드러운 그림자 (아래로 조금 치우침)
            GraphicsPath p;
            RoundPath(p, (REAL)(sh - k), (REAL)(sh - k + S(1)), (REAL)(bw + 2 * k), (REAL)(bh + 2 * k), (REAL)(rad + k));
            SolidBrush sb(Color((BYTE)(2 + 5 * (sh - k + 1) / sh), 0, 0, 0));
            g.FillPath(&sb, &p);
        }
        GraphicsPath body;
        RoundPath(body, (REAL)sh, (REAL)sh, (REAL)bw, (REAL)bh, (REAL)rad);
        SolidBrush bb(GC(bg));
        g.FillPath(&bb, &body);
        if (edge != bg) { Pen ep(GC(edge), 1.0f); g.DrawPath(&ep, &body); }
        SolidBrush tb(GC(tc)), kb(GC(kc));
        REAL ty = (REAL)sh + padY + (th - rn.Height) / 2;
        g.DrawString(t->name.c_str(), -1, &font, PointF((REAL)(sh + padX), ty), &sf, &tb);
        if (wKey) g.DrawString(t->key.c_str(), -1, &font, PointF((REAL)(sh + padX + wName + gap), ty), &sf, &kb);
    }
    // 계층 창에 그대로 올림 (모서리·그림자는 투명도로)
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib && bits) {
        BitmapData bd;
        Rect lr(0, 0, W, H);
        if (bmp.LockBits(&lr, ImageLockModeRead, PixelFormat32bppPARGB, &bd) == Ok) {
            for (int row = 0; row < H; ++row) memcpy((BYTE*)bits + (size_t)row * W * 4, (BYTE*)bd.Scan0 + (size_t)row * bd.Stride, (size_t)W * 4);
            bmp.UnlockBits(&bd);
            HDC mdc = CreateCompatibleDC(sdc);
            HGDIOBJ ob = SelectObject(mdc, dib);
            POINT pos = {x - sh, y - sh}, src = {0, 0};
            SIZE sz = {W, H};
            BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            UpdateLayeredWindow(g_tipWnd, sdc, &pos, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
            SelectObject(mdc, ob);
            DeleteDC(mdc);
            SetWindowPos(g_tipWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            g_tipShown = b;
        }
    }
    if (dib) DeleteObject(dib);
    ReleaseDC(nullptr, sdc);
}
static LRESULT CALLBACK TipWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_TIMER:
        if (wp == kTipTimer) {
            KillTimer(h, kTipTimer);
            HWND b = g_tipHover;
            if (!b || b == g_tipMuted) return 0;
            POINT pt; GetCursorPos(&pt);
            RECT r; GetWindowRect(b, &r);
            HWND fg = GetForegroundWindow();
            bool ours = fg == g_hwnd || (fg && GetWindow(fg, GW_OWNER) == g_hwnd);
            if (PtInRect(&r, pt) && ours) ShowTipNow(b);
        }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static LRESULT CALLBACK TipHoverProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    switch (msg) {
    case WM_MOUSEMOVE:
        if (g_tipHover != h) {
            if (g_tipShown && g_tipShown != h) TipWindowHide();
            if (g_tipMuted != h) g_tipMuted = nullptr;
            g_tipHover = h;
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            if (g_tipWnd && g_tipMuted != h) {
                bool quick = g_tipShown || GetTickCount() - g_tipLastHide < 600;  // 옆 단추로 옮겨 가면 바로
                SetTimer(g_tipWnd, kTipTimer, quick ? 60 : 450, nullptr);
            }
        }
        break;
    case WM_MOUSELEAVE:
        if (g_tipHover == h) {
            if (g_tipWnd) KillTimer(g_tipWnd, kTipTimer);
            TipWindowHide();
            g_tipHover = nullptr;
            if (g_tipMuted == h) g_tipMuted = nullptr;
        }
        break;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MOUSEWHEEL: case WM_KEYDOWN:
        if (g_tipHover == h || g_tipShown == h) HideTip();
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(h, TipHoverProc, 77);
        if (g_tipHover == h) g_tipHover = nullptr;
        if (g_tipShown == h) TipWindowHide();
        break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}
// name: 이름, key: 흐리게 덧붙일 단축키·설명 (없으면 nullptr)
static void AddTip(HWND b, const wchar_t* name, const wchar_t* key = nullptr) {
    if (!b) return;
    if (TipItem* t = TipOf(b)) { t->name = name; t->key = key ? key : L""; return; }
    g_tips.push_back({b, name, key ? key : L""});
    SetWindowSubclass(b, TipHoverProc, 77, 0);
}
static void SetTip(HWND b, const wchar_t* name, const wchar_t* key = nullptr) {
    TipItem* t = TipOf(b);
    if (!t) return;
    t->name = name; t->key = key ? key : L"";
    if (g_tipShown == b) ShowTipNow(b);
}
static void CreateTipWindow() {
    WNDCLASSEXW wc = {sizeof(wc)};
    wc.lpfnWndProc = TipWndProc;
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"YamoonTip";
    RegisterClassExW(&wc);
    g_tipWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"YamoonTip", L"",
                               WS_POPUP, 0, 0, 0, 0, g_hwnd, nullptr, g_hInst, nullptr);
}
static void FullTip() {  // 전체 화면 단추 (켜짐에 따라 이름이 바뀜)
    if (g_fullscreen) SetTip(g_btnFull, L"전체 화면 끝", L"F11 · Esc");
    else SetTip(g_btnFull, L"전체 화면", L"F11");
}

// 메뉴 항목 글자: '&'는 밑줄 표시 기호라서 두 번 써야 글자 그대로 보임
static wstring MenuText(const wstring& s) {
    wstring o;
    o.reserve(s.size() + 4);
    for (wchar_t c : s) {
        if (c == L'&') o += L"&&";
        else if (c == L'\t' || c == L'\r' || c == L'\n') o += L' ';  // 탭은 오른쪽 칸(%) 구분 기호
        else o += c;
    }
    return o;
}
// 단추로 여는 팝업 메뉴: 메뉴가 열린 채 같은 단추를 다시 누르면 메뉴만 닫히고 다시 열리지 않게 함
static HWND g_menuCloseBtn = nullptr;
static DWORD g_menuCloseTick = 0;
static int TrackBtnMenu(HMENU m, HWND btn, UINT flags, int x, int y) {
    int cmd = TrackPopupMenu(m, flags | TPM_RETURNCMD, x, y, 0, g_hwnd, nullptr);
    g_menuCloseBtn = nullptr;
    if (cmd == 0 && btn) {
        POINT pt; GetCursorPos(&pt);
        RECT br; GetWindowRect(btn, &br);
        if (PtInRect(&br, pt)) {
            // 메뉴를 닫은 그 클릭이 단추에 전달되면 메뉴가 곧바로 다시 열림 → 그 클릭을 버림.
            // 아직 줄에 남아 있으면 지우고, 이미 전달됐으면 곧 이어지는 단추 클릭 한 번을 무시한다.
            MSG msg;
            while (PeekMessageW(&msg, btn, WM_LBUTTONDOWN, WM_LBUTTONDBLCLK, PM_REMOVE)) {}
            g_menuCloseBtn = btn;
            g_menuCloseTick = GetTickCount();
        }
    }
    return cmd;
}
static bool SwallowMenuReclick(HWND btn) {
    bool hit = btn && g_menuCloseBtn == btn && GetTickCount() - g_menuCloseTick < 800;
    g_menuCloseBtn = nullptr;
    return hit;
}

// 목차: 회차·장 제목 줄
static bool IsDigitCh(char32_t c) { return (c >= '0' && c <= '9') || (c >= 0xFF10 && c <= 0xFF19); }
static bool StartsWithStr(const U32& t, size_t i, const char32_t* w) {
    for (; *w; ++w, ++i) if (i >= t.size() || t[i] != *w) return false;
    return true;
}
// 글의 [from, to)를 줄마다 f(시작, 끝)으로 넘김 (끝 = 줄바꿈 글자 자리 또는 to, 빈 줄도 넘김). f가 false면 멈춤.
// 목차·찾기 창 회차 칸이 같이 씀 (U32는 '\n', 글 칸 글(wstring)은 L'\r')
template <class S, class F> static void ForEachLine(const S& t, size_t from, size_t to, typename S::value_type nl, F f) {
    if (to > t.size()) to = t.size();
    size_t a = from;
    for (size_t i = from; i <= to; ++i) {
        if (i < to && t[i] != nl) continue;
        if (!f(a, i)) return;
        a = i + 1;
    }
}
// v2.4.4까지의 판별 (그대로 둠: 여기서 잡히던 줄은 계속 목차에 들어감)
static bool IsChapterLineBase(const U32& t, size_t a, size_t b) {
    while (a < b && (t[a] == ' ' || t[a] == 0x3000 || t[a] == '\t' || IsInvisibleCh(t[a]))) ++a;
    while (b > a && (t[b - 1] == ' ' || t[b - 1] == 0x3000 || t[b - 1] == '\t' || IsInvisibleCh(t[b - 1]))) --b;
    if (b <= a || b - a > 40) return false;
    size_t i = a;
    if (t[i] == '[' || t[i] == 0x3010 || t[i] == '<' || t[i] == 0x3008 || t[i] == 0x300A || t[i] == 0x300C || t[i] == 0x300E || t[i] == '#') ++i;
    while (i < b && t[i] == ' ') ++i;
    for (const char32_t* w : {U"프롤로그", U"에필로그", U"외전", U"서장", U"종장", U"Prologue", U"Epilogue", U"PROLOGUE", U"EPILOGUE"})
        if (StartsWithStr(t, i, w)) return true;
    size_t j = i;
    if (StartsWithStr(t, j, U"Chapter") || StartsWithStr(t, j, U"CHAPTER")) { j += 7; while (j < b && t[j] == ' ') ++j; return j < b && IsDigitCh(t[j]); }
    bool je = t[j] == U'제' || t[j] == U'第';
    if (je) { ++j; while (j < b && t[j] == ' ') ++j; }
    size_t d = j;
    while (j < b && IsDigitCh(t[j])) ++j;
    if (j == d) return false;
    while (j < b && t[j] == ' ') ++j;
    if (j >= b) return false;
    char32_t u = t[j];
    if (u == U'화' || u == U'話' || u == U'回' || u == U'章') return true;
    if (je && (u == U'장' || u == U'권' || u == U'부' || u == U'회' || u == U'편' || u == U'막')) return true;
    if (!je && u == U'장' && (j + 1 >= b || t[j + 1] == ' ' || t[j + 1] == '.' || t[j + 1] == ']' || t[j + 1] == 0x3011)) return true;
    return false;
}
// v2.4.5 보완: 위 판별이 놓치던 형태를 더함 (첫째 판별에 걸리던 줄은 그대로 목차에 남음)
//  - 한자 숫자 장 번호: 第一章 第十二章 第一百零三回 第二十話 (第 다음에 한자 숫자)
//  - 중국어·일본어 단위: 第3卷 第2节 第5集 第1幕 第4话(간체) 第2巻
//  - 줄 안의 제로폭 글자(제​1화), 앞 꾸밈(◆ ★ ■ ※ - = 《 （ 등)
//  - Chapter/Part/Episode/Vol. 의 대소문자, 로마 숫자, 영어 숫자 낱말 (Chapter One, Part II, ch.12, EP 3)
//  - 序章 楔子 番外 尾声 后记 プロローグ あとがき 서막 막간 번외 등
//  - 40자를 넘는 긴 제목 (제/第·Chapter가 있고 단위 뒤가 띄어쓰기·구두점인 줄만 80자까지)
static bool TocSpace(char32_t c) { return c == ' ' || c == '\t' || c == 0x3000 || c == 0xA0; }
static bool TocIn(char32_t c, const char32_t* set) { for (; *set; ++set) if (*set == c) return true; return false; }
static bool TocHanNum(char32_t c) { return TocIn(c, U"零〇○一二两兩三四五六七八九十百千万萬壹贰貳叁參肆伍陆陸柒捌玖拾佰仟廿卅"); }
// 제목 단위·낱말 뒤: 줄 끝, 띄어쓰기, 구두점, 닫는 괄호, 숫자
static bool TocEdge(const U32& L, size_t j) {
    if (j >= L.size()) return true;
    char32_t c = L[j];
    return TocSpace(c) || IsDigitCh(c) || TocIn(c, U".:：．。、,，-–—―~～·・!！?？)）]］】>＞〉》」』〕\"“”'‘’|/_*＊");
}
static char32_t TocLower(char32_t c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static bool TocStartsCI(const U32& L, size_t i, const char* w) {
    for (; *w; ++w, ++i) if (i >= L.size() || TocLower(L[i]) != (char32_t)*w) return false;
    return true;
}
static bool TocNumberWord(const U32& L, size_t& j) {   // One, Twenty-One, Hundred
    static const char* ws[] = {"seventeen", "thirteen", "fourteen", "eighteen", "nineteen", "fifteen", "sixteen", "hundred",
        "eleven", "twelve", "twenty", "thirty", "seventy", "forty", "fifty", "sixty", "eighty", "ninety",
        "three", "seven", "eight", "four", "five", "nine", "one", "two", "six", "ten", nullptr};
    bool any = false;
    for (;;) {
        bool hit = false;
        for (int k = 0; ws[k]; ++k)
            if (TocStartsCI(L, j, ws[k])) {
                size_t e = j + strlen(ws[k]);
                if (e < L.size() && ((L[e] >= 'a' && L[e] <= 'z') || (L[e] >= 'A' && L[e] <= 'Z'))) continue;
                j = e; hit = any = true; break;
            }
        if (!hit) return any;
        if (j < L.size() && L[j] == '-' && j + 1 < L.size() && ((L[j + 1] >= 'a' && L[j + 1] <= 'z') || (L[j + 1] >= 'A' && L[j + 1] <= 'Z'))) { ++j; continue; }
        return true;
    }
}
static bool IsChapterLineMore(const U32& t, size_t a, size_t b) {
    U32 L;                                                  // 보이지 않는 글자를 뺀 줄
    for (size_t q = a; q < b && L.size() < 200; ++q) if (!IsInvisibleCh(t[q]) && t[q] != '\r') L += t[q];
    size_t s0 = 0, e0 = L.size();
    while (s0 < e0 && TocSpace(L[s0])) ++s0;
    while (e0 > s0 && TocSpace(L[e0 - 1])) --e0;
    L = L.substr(s0, e0 - s0);
    size_t n = L.size();
    if (n == 0 || n > 80) return false;
    size_t i = 0;
    bool hash = false;
    for (int k = 0; i < n && k < 6; ++k) {                  // 앞 꾸밈·여는 괄호
        char32_t c = L[i];
        if (TocSpace(c)) { ++i; --k; continue; }
        if (c == '#' || c == 0xFF03) { hash = true; ++i; continue; }
        if (TocIn(c, U"[［【<＜〈《「『(（〔◆◇■□●○◎★☆※▶▷►◀◁▣◈♠♣♥♦♡♤♧•·・*＊=＝-–—―~～_")) { ++i; continue; }
        break;
    }
    while (i < n && TocSpace(L[i])) ++i;
    if (i >= n) return false;
    // 1) 머리말·맺음말 낱말
    if (n <= 40) {
        for (const char32_t* w : {U"프롤로그", U"에필로그", U"외전", U"서장", U"종장", U"서막", U"막간", U"번외", U"작가의 말", U"작가의말",
                                  U"序章", U"序幕", U"序言", U"楔子", U"引子", U"尾声", U"尾聲", U"后记", U"後記", U"番外", U"终章", U"終章",
                                  U"结局", U"結局", U"间章", U"間章", U"幕间", U"幕間", U"プロローグ", U"エピローグ", U"あとがき", U"番外編"})
            if (StartsWithStr(L, i, w) && TocEdge(L, i + std::char_traits<char32_t>::length(w))) return true;
        for (const char* w : {"prologue", "epilogue", "interlude", "afterword", "side story"})
            if (TocStartsCI(L, i, w) && TocEdge(L, i + strlen(w))) return true;
    }
    // 2) Chapter / Part / Episode / Volume … + 숫자·로마 숫자·영어 숫자 낱말
    {
        static const char* kw[] = {"chapter", "chap.", "ch.", "part", "episode", "ep.", "ep", "volume", "vol.", "book", nullptr};
        for (int k = 0; kw[k]; ++k) {
            size_t kl = strlen(kw[k]);
            if (!TocStartsCI(L, i, kw[k])) continue;
            size_t j = i + kl;
            bool dot = kw[k][kl - 1] == '.';
            if (!dot && j < n && !TocSpace(L[j]) && !IsDigitCh(L[j]) && L[j] != '.' && L[j] != '#') continue;   // party, chapters, epic
            while (j < n && (TocSpace(L[j]) || L[j] == '.' || L[j] == '#')) ++j;
            if (j >= n) continue;
            size_t d = j;
            while (j < n && IsDigitCh(L[j])) ++j;
            bool ok = j > d, word = false;
            if (!ok) {                                       // 로마 숫자 (대문자)
                while (j < n && TocIn(L[j], U"IVXLCDM")) ++j;
                ok = j > d && j - d <= 8;
                if (!ok) { j = d; ok = TocNumberWord(L, j); }
                word = ok;
            }
            if (!ok || !TocEdge(L, j)) continue;
            // Chapter·Ch.는 번호 뒤 띄어쓰기 허용. Part·Book·Vol.·Episode, 로마 숫자·영어 숫자 낱말은
            // 번호 뒤가 줄 끝이거나 구두점일 때만 (Part 2 of the plan…, Book I bought… 같은 문장 제외)
            bool chap = k <= 2;
            if ((!chap || word) && j < n && TocSpace(L[j])) {
                size_t m = j; while (m < n && TocSpace(L[m])) ++m;
                if (m < n && !TocIn(L[m], U":：-–—―.．|/)）]】")) continue;
            }
            return n <= 60;
        }
    }
    // 3) 제/第 + 숫자(아라비아·한자) + 단위
    bool je = L[i] == U'제' || L[i] == U'第';
    size_t j = i + (je ? 1 : 0);
    while (j < n && TocSpace(L[j])) ++j;
    size_t d = j;
    bool han = false;
    while (j < n && IsDigitCh(L[j])) ++j;
    if (j == d && je) { while (j < n && TocHanNum(L[j])) ++j; han = j > d; }
    if (j == d) return false;
    if (hash && !je && TocEdge(L, j) && (j >= n || !IsDigitCh(L[j]))) return n <= 40;   // #12
    while (j < n && TocSpace(L[j])) ++j;
    if (j >= n) return false;
    char32_t u = L[j];
    bool edge = TocEdge(L, j + 1);
    if (n > 40) {   // 긴 줄은 단위 바로 뒤가 줄 끝·띄어쓰기·쌍점·줄표·닫는 괄호일 때만 (제1화, 그리고… 같은 문장 제외)
        size_t q = j + 1;
        while (q < n && TocIn(L[q], U")）]］】>＞〉》」』〕")) ++q;
        if (q < n && !TocSpace(L[q]) && !TocIn(L[q], U":：-–—―~～|")) return false;
        edge = true;
    }
    if (!je) {   // 第·제 없이: 3화 12話 5回 7章 4话 (뒤가 띄어쓰기·구두점일 때만)
        return TocIn(u, U"화話回章话") && edge && n <= 60;
    }
    if (TocIn(u, U"章話话")) return true;                         // 第一章我… 처럼 붙여 쓴 제목도
    if (TocIn(u, U"卷巻幕")) return edge;                         // 第一卷今天全部發完了～～ 같은 작가 말 제외 (v2.6.1)
    if (TocIn(u, U"回节節集部篇季")) return edge;                 // 第一回见面·第一节课·第一部分 같은 문장 제외
    if (!han && TocIn(u, U"화장권부회편막절")) return edge || n <= 40;
    return false;
}
static bool IsChapterLine(const U32& t, size_t a, size_t b) {
    if (IsChapterLineBase(t, a, b)) return true;
    if (b - a > 200) return false;
    U32 L(t, a, b - a);
    if (chapseries::endMarker(L)) return false;                  // 권 끝 표시 "（第一卷【古代修真】・完）" (v2.6.1)
    return IsChapterLineMore(t, a, b) || g_series.match(L);       // 반복 회차 "【古代修真】01"·"01｜제목" (v2.6.1)
}
// ---------------------------------------------------------------------------
// 목차 복사·삽입 (v2.5.6)
// 글 앞 목차 덩어리: 머리 줄("목차"·"차례"·"Contents"·"目录" 등, 꾸밈 기호 허용) 뒤에 빈 줄 없이 이어진 줄들.
// 글 맨 앞쪽(60줄·8000자 안)에서만 찾음. 덩어리 안의 회차 제목 줄은 목차 목록에 넣지 않음 (회차가 두 번 나오지 않게).
// 프로그램이 넣은 목차는 머리 줄이 kTocHead와 같아서 "다시 넣기(새로 고침)"로 바꿀 수 있음.
static const char32_t kTocHead[] = U"── 목차 ──";
struct TocBlock { bool found = false, ours = false; size_t a = 0, b = 0, next = 0; };  // [a, b): 머리 줄 ~ 마지막 목차 줄 끝, next: 뒤 빈 줄 다음
static bool TocHeadLine(const U32& t, size_t a, size_t b, bool& ours) {
    ours = false;
    U32 k;
    for (size_t i = a; i < b && k.size() < 40; ++i) if (!IsInvisibleCh(t[i])) k += t[i];
    size_t s0 = 0, e0 = k.size();
    while (s0 < e0 && TocSpace(k[s0])) ++s0;
    while (e0 > s0 && TocSpace(k[e0 - 1])) --e0;
    if (e0 <= s0 || e0 - s0 > 30) return false;
    if (k.compare(s0, e0 - s0, kTocHead) == 0) { ours = true; return true; }
    U32 w;  // 꾸밈 기호·띄어쓰기를 뺀 낱말 (영문은 소문자)
    for (size_t i = s0; i < e0; ++i) {
        char32_t c = k[i];
        if (TocSpace(c) || TocIn(c, U"─━═—–-=~～·•・◆◇■□●○◎★☆※▶▷◀◁【】[]［］<>＜＞《》〈〉「」『』()（）〔〕:：|*＊_")) continue;
        w += (c >= 'A' && c <= 'Z') ? c + 32 : c;
    }
    for (const char32_t* x : {U"목차", U"차례", U"contents", U"tableofcontents", U"目录", U"目錄", U"目次", U"もくじ"})
        if (w == x) return true;
    return false;
}
static TocBlock FindTocBlock(const U32& t) {
    TocBlock r;
    size_t a = 0;
    for (int line = 0; line < 60 && a < t.size() && a < 8000; ++line) {
        size_t e = a; while (e < t.size() && t[e] != '\n') ++e;
        bool ours = false;
        if (e > a && TocHeadLine(t, a, e, ours)) {
            size_t p = e < t.size() ? e + 1 : e;
            for (int k = 0; k < 2 && p < t.size() && t[p] == '\n'; ++k) ++p;  // 머리 줄 뒤 빈 줄 (두 줄까지)
            size_t q = p, lastEnd = p;
            int lines = 0, chap = 0;
            bool longLine = false;  // 목차 줄은 짧음: 긴 줄(본문 문단)이 섞이면 목차 덩어리가 아님
            while (q < t.size() && t[q] != '\n') {  // 빈 줄 없이 이어진 줄들
                size_t qe = q; while (qe < t.size() && t[qe] != '\n') ++qe;
                ++lines;
                if (qe - q > 80) longLine = true;
                if (IsChapterLine(t, q, qe)) ++chap;
                lastEnd = qe;
                q = qe < t.size() ? qe + 1 : qe;
            }
            if (lines > 0 && chap > 0 && chap * 2 >= lines && !longLine) {
                r.found = true; r.ours = ours; r.a = a; r.b = lastEnd;
                size_t n = lastEnd;
                while (n < t.size() && t[n] == '\n') ++n;
                r.next = n;
                return r;
            }
        }
        a = e + 1;
    }
    return r;
}
// 목차 줄의 층: 0 = 권·부·편·Part·Vol, 1 = 장·화·회·Chapter, 2 = 절(节), -1 = 번호 없는 제목 (프롤로그 등)
static int TocLevelOf(const U32& L) {
    size_t i = 0, n = L.size();
    while (i < n && (TocSpace(L[i]) || TocIn(L[i], U"[［【<＜〈《「『(（〔◆◇■□●○◎★☆※▶▷►•·・*＊=＝-–—―~～_#＃"))) ++i;
    for (const char* w : {"part", "volume", "vol.", "vol", "book"}) if (TocStartsCI(L, i, w)) return 0;
    for (const char* w : {"chapter", "episode", "chap.", "ch.", "ep.", "ep"}) if (TocStartsCI(L, i, w)) return 1;
    size_t j = i;
    if (j < n && (L[j] == U'제' || L[j] == U'第')) { ++j; while (j < n && TocSpace(L[j])) ++j; }
    size_t d = j;
    while (j < n && (IsDigitCh(L[j]) || TocHanNum(L[j]))) ++j;
    if (j == d) return -1;
    while (j < n && TocSpace(L[j])) ++j;
    if (j >= n) return -1;
    char32_t u = L[j];
    if (TocIn(u, U"권卷巻부部편篇季")) return 0;
    if (TocIn(u, U"장章화話话회回集幕막")) return 1;
    if (TocIn(u, U"절节節")) return 2;
    return -1;
}
// 목차 줄 목록 (보이지 않는 글자·앞뒤 띄어쓰기를 뺀 제목, 층에 따라 전각 칸 들여쓰기)
// 층이 한 가지뿐이면 들여쓰지 않음. 번호 없는 제목은 외전·번외·에필로그·후기면 맨 위 층, 아니면 앞에 큰 층(권·부)이 나온 뒤에만 그 아래 층
static std::vector<U32> TocEntries(const U32& hay, const TocBlock& blk) {
    std::vector<U32> titles;
    std::vector<int> lv;
    ForEachLine(hay, 0, hay.size(), U'\n', [&](size_t a, size_t i) {
        bool inBlk = blk.found && a >= blk.a && a < blk.b;
        if (i > a && !inBlk && IsChapterLine(hay, a, i)) {
            U32 t;
            for (size_t q = a; q < i; ++q) if (!IsInvisibleCh(hay[q])) t += hay[q];
            size_t s0 = 0, e0 = t.size();
            while (s0 < e0 && TocSpace(t[s0])) ++s0;
            while (e0 > s0 && TocSpace(t[e0 - 1])) --e0;
            if (e0 > s0) { titles.push_back(t.substr(s0, e0 - s0)); lv.push_back(TocLevelOf(titles.back())); }
            if (titles.size() >= 3000) return false;
        }
        return true;
    });
    bool has[3] = {false, false, false};
    for (int v : lv) if (v >= 0) has[v] = true;
    int rank[3] = {0, 0, 0}, kinds = 0;
    for (int v = 0; v < 3; ++v) if (has[v]) rank[v] = kinds++;
    std::vector<U32> out;
    bool bigSeen = false;  // 권·부 같은 큰 층이 이미 나왔나
    for (size_t k = 0; k < titles.size(); ++k) {
        int r = 0;
        if (kinds >= 2) {
            int v = lv[k];
            if (v >= 0) { r = rank[v]; if (v == 0) bigSeen = true; }
            else {
                const U32& t = titles[k];
                bool side = false;
                // 외전·번외와 글 전체의 끝 (에필로그·후기 등)은 맨 위 층
                for (const char32_t* w : {U"외전", U"번외", U"番外", U"特别篇", U"特別篇", U"특별편", U"에필로그", U"종장", U"후기", U"작가 후기",
                                          U"尾声", U"終章", U"终章", U"後記", U"后记", U"エピローグ", U"あとがき"})
                    if (StartsWithStr(t, 0, w)) side = true;
                for (const char* w : {"side story", "epilogue", "afterword"}) if (TocStartsCI(t, 0, w)) side = true;
                r = (side || !bigSeen || !has[0]) ? 0 : 1;
            }
        }
        U32 line(r, (char32_t)0x3000);
        line += titles[k];
        out.push_back(line);
    }
    return out;
}
// 목차를 넣은 새 글 (화면과 관계없는 계산만). 넣을 수 없으면 false
// (원래 있던 목차가 앞에 있거나, 회차 제목이 없음). oldBody·newBody: 본문이 시작하는 곳 (옛 글·새 글 기준)
static bool BuildTocInsert(const U32& cur, U32& nt, size_t& oldBody, size_t& newBody, size_t& count, bool& replaced) {
    TocBlock blk = FindTocBlock(cur);
    replaced = blk.found;
    if (blk.found && !blk.ours) return false;
    std::vector<U32> lines = TocEntries(cur, blk);
    count = lines.size();
    if (lines.empty()) return false;
    size_t keepFrom = 0, preLen = 0;
    if (blk.found) { preLen = blk.a; keepFrom = blk.next; }
    else while (keepFrom < cur.size() && cur[keepFrom] == '\n') ++keepFrom;
    U32 toc = kTocHead;
    toc += U"\n\n";
    for (auto& l : lines) { toc += l; toc += '\n'; }
    toc += U"\n\n";  // 마지막 목차와 본문 사이 빈 줄 두 줄
    nt.clear();
    nt.reserve(preLen + toc.size() + cur.size() - keepFrom);
    nt.append(cur, 0, preLen); nt += toc; nt.append(cur, keepFrom, U32::npos);
    oldBody = keepFrom; newBody = preLen + toc.size();
    return true;
}
// 글 앞 목차의 k번째 회차 줄(0부터)이 가리키는 본문 회차 줄의 시작 위치 (못 찾으면 npos).
// 같은 제목(띄어쓰기·보이지 않는 글자 빼고 비교)이 여러 번 나오면 목차에서 몇 번째인지 순서대로 짝지음.
// 제목 글자가 달라 못 찾으면(원래 있던 목차: "1화 시작" ↔ 본문 "제1화 시작") 같은 번호·단위의 회차로 찾음
static U32 TocKey(const U32& t, size_t a, size_t b) {
    U32 k;
    for (size_t i = a; i < b; ++i) if (!IsInvisibleCh(t[i]) && !TocSpace(t[i])) k += t[i];
    return k;
}
static size_t TocTargetOf(const U32& hay, size_t k) {
    TocBlock blk = FindTocBlock(hay);
    if (!blk.found) return U32::npos;
    std::vector<std::pair<size_t, size_t>> ent, body;  // 줄 [시작, 끝)
    ForEachLine(hay, 0, hay.size(), U'\n', [&](size_t a, size_t i) {
        if (i > a && IsChapterLine(hay, a, i)) {
            if (a >= blk.a && a < blk.b) ent.push_back({a, i});
            else if (a >= blk.b) body.push_back({a, i});
        }
        return true;
    });
    if (k >= ent.size() || body.empty()) return U32::npos;
    U32 key = TocKey(hay, ent[k].first, ent[k].second);
    size_t nth = 0;
    for (size_t q = 0; q < k; ++q) if (TocKey(hay, ent[q].first, ent[q].second) == key) ++nth;
    for (auto& bl : body)
        if (TocKey(hay, bl.first, bl.second) == key && nth-- == 0) return bl.first;
    // 번호로 찾기
    auto numOf = [&](size_t s, size_t e, char32_t& u) {
        U32 L;
        for (size_t q = s; q < e && L.size() < 80; ++q) if (!IsInvisibleCh(hay[q])) L += hay[q];
        return rt::TocNumber(L, u);
    };
    char32_t u = 0;
    long v = numOf(ent[k].first, ent[k].second, u);
    if (v < 0) return U32::npos;
    nth = 0;
    for (size_t q = 0; q < k; ++q) { char32_t u2 = 0; if (numOf(ent[q].first, ent[q].second, u2) == v && u2 == u) ++nth; }
    for (auto& bl : body) { char32_t u2 = 0; if (numOf(bl.first, bl.second, u2) == v && u2 == u && nth-- == 0) return bl.first; }
    return U32::npos;
}
static void TocCopy(const std::vector<U32>& lines);  // 목차 복사 (클립보드: 아래에 둠)
static void TocInsert();  // 목차 삽입 (책갈피 함수 뒤에 둠)
static void ShowTocMenu(HWND anchor) {
    HideTip();
    const U32& hay = FindHay();
    TocBlock blk = FindTocBlock(hay);
    std::vector<size_t> pos;
    ForEachLine(hay, 0, hay.size(), U'\n', [&](size_t a, size_t i) {
        bool inBlk = blk.found && a >= blk.a && a < blk.b;  // 글 앞 목차 줄은 목록에 넣지 않음
        if (i > a && !inBlk && IsChapterLine(hay, a, i)) pos.push_back(a);
        return pos.size() < 3000;
    });
    HMENU m = CreatePopupMenu();
    int rows = 0;
    auto add = [&](UINT flags, UINT id, const wstring& t) {
        AppendMenuW(m, flags | (rows && rows % 40 == 0 ? MF_MENUBARBREAK : 0), id, t.c_str());
        ++rows;
    };
    if (pos.empty()) add(MF_STRING | MF_GRAYED, 0, L"회차·장 제목을 찾지 못했습니다");
    else {
        add(MF_STRING | (g_busy ? MF_GRAYED : 0), ID_TOC_COPY, L"목차 복사\t클립보드로");
        if (!blk.found) add(MF_STRING | (g_busy ? MF_GRAYED : 0), ID_TOC_INSERT, L"목차 삽입\t글 맨 앞에");
        else if (blk.ours) add(MF_STRING | (g_busy ? MF_GRAYED : 0), ID_TOC_INSERT, L"목차 다시 넣기\t글 앞 목차를 새로");
        else add(MF_STRING | MF_GRAYED, 0, L"목차 삽입\t글 앞에 목차가 이미 있음");
    }
    if (blk.found) add(MF_STRING, ID_TOC_SHOW, L"글 앞 목차 보기");
    if (rows > 1 || blk.found) add(MF_SEPARATOR, 0, L"");
    long top = g_findOnOut ? GlobalTop() : TopChar(g_dst);
    int cur = -1;
    for (size_t k = 0; k < pos.size(); ++k) if ((long)pos[k] <= top + 2) cur = (int)k;
    std::vector<U32> titles(pos.size());
    std::vector<long> nums(pos.size(), -1);
    std::vector<char32_t> units(pos.size(), 0);
    for (size_t k = 0; k < pos.size(); ++k) {
        size_t e = pos[k];
        while (e < hay.size() && hay[e] != '\n') ++e;
        U32 line;
        for (size_t q = pos[k]; q < e && line.size() < 40; ++q) if (!IsInvisibleCh(hay[q])) line += hay[q];
        titles[k] = line;
        nums[k] = rt::TocNumber(line, units[k]);
    }
    // 회차 번호 확인: 빠진 번호는 그 자리에 흐린 줄로, 같은 번호가 또 나오면 그 제목 옆에 표시 (번호가 5개 이상일 때만)
    rt::TocCheck chk = rt::CheckTocNumbers(nums, units);
    auto numText = [&](long v, char32_t u) {
        wstring n = std::to_wstring(v);
        if (u == 'C') return L"Chapter " + n;
        if (u == '#') return L"#" + n;
        return n + wstring(1, (wchar_t)u);
    };
    char32_t mainUnit = 0;
    for (size_t k = 0; k < pos.size() && !mainUnit; ++k) if (chk.counted && nums[k] >= 0) {
        // 확인에 쓴 단위 (가장 많이 쓴 단위)
        int c = 0; for (size_t q = 0; q < pos.size(); ++q) if (units[q] == units[k] && nums[q] >= 0) ++c;
        if (c == chk.counted) mainUnit = units[k];
    }
    if (chk.counted && (!chk.gap.empty() || !chk.dup.empty())) {
        wstring head = L"회차 번호 확인:  ";
        if (chk.missingTotal) head += L"빠진 번호 " + std::to_wstring(chk.missingTotal) + L"개";
        if (chk.missingTotal && !chk.dup.empty()) head += L"  ·  ";
        if (!chk.dup.empty()) head += L"겹친 번호 " + std::to_wstring(chk.dup.size()) + L"개";
        add(MF_STRING | MF_GRAYED, 0, head);
        add(MF_SEPARATOR, 0, L"");
    }
    size_t gi = 0;
    for (size_t k = 0; k < pos.size(); ++k) {
        for (; gi < chk.gap.size() && chk.gap[gi].first == (int)k; ++gi) {
            long a = chk.gap[gi].second.first, b = chk.gap[gi].second.second;
            wstring t = L"      ┄  " + numText(a, mainUnit) + (b > a ? L" ~ " + numText(b, mainUnit) : wstring()) + L" 없음";
            add(MF_STRING | MF_GRAYED, 0, t);
        }
        wstring w = MenuText(U32ToW(titles[k], false));
        if (std::find(chk.dup.begin(), chk.dup.end(), (int)k) != chk.dup.end()) w += L"\t번호 겹침";
        add(MF_STRING | ((int)k == cur ? MF_CHECKED : 0), ID_TOC_BASE + (UINT)k, w);
    }
    RECT r; GetWindowRect(anchor, &r);
    int cmd = TrackBtnMenu(m, anchor, TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom);
    DestroyMenu(m);
    if (cmd >= ID_TOC_BASE && cmd < ID_TOC_BASE + (int)pos.size()) {
        size_t at = pos[cmd - ID_TOC_BASE];
        ScrollToChar(g_dst, CpOf(hay, at));
        g_readPct = -1;
    } else if (cmd == ID_TOC_SHOW && blk.found) {
        ScrollToChar(g_dst, CpOf(hay, blk.a));
        g_readPct = -1;
    } else if (cmd == ID_TOC_COPY) {
        TocCopy(TocEntries(hay, blk));
    } else if (cmd == ID_TOC_INSERT) {
        TocInsert();  // (hay는 여기서 바뀔 수 있으므로 이 뒤로 쓰지 않음)
        return;
    }
    SetFocus(g_dst);
}

static void TocCopy(const std::vector<U32>& lines) {
    U32 all;
    for (size_t k = 0; k < lines.size(); ++k) { if (k) all += '\n'; all += lines[k]; }
    if (!PutClipboardText(g_hwnd, U32ToW(all, true))) { SetStatus(L"클립보드를 열지 못했습니다. 잠시 뒤 다시 해 보세요."); return; }
    SetStatus(L"목차 " + std::to_wstring(lines.size()) + L"줄을 복사했습니다. 원하는 곳에 붙여 넣으세요.");
    g_statusOk = true;
    InvalidateRect(g_hwnd, &g_rcStatus, FALSE);
}
// 책갈피 (파일마다): [mark] 파일키 = 글자수;위치,위치,...
static std::vector<long> LoadMarks() {
    std::vector<long> v;
    if (g_posPath.empty() || g_ini.empty()) return v;
    std::vector<wchar_t> buf(8192);
    GetPrivateProfileStringW(L"mark", PosKey(g_posPath).c_str(), L"", buf.data(), (DWORD)buf.size(), g_ini.c_str());
    long len = 0;
    const wchar_t* p = buf.data();
    if (swscanf(p, L"%ld", &len) != 1) return v;
    p = wcschr(p, L';');
    while (p && *p) {
        ++p;
        long x = 0;
        if (swscanf(p, L"%ld", &x) == 1) v.push_back((len > 0 && len != (long)g_out.size()) ? (long)((double)x * g_out.size() / len) : x);
        p = wcschr(p, L',');
    }
    std::sort(v.begin(), v.end());
    return v;
}
// ini의 한 구역 전체 ("키=값" 줄들)
static std::vector<wstring> IniSection(const wchar_t* sect) {
    std::vector<wstring> out;
    std::vector<wchar_t> buf(64 * 1024);
    for (;;) {
        DWORD got = GetPrivateProfileSectionW(sect, buf.data(), (DWORD)buf.size(), g_ini.c_str());
        if (got < buf.size() - 2 || buf.size() >= 8u * 1024 * 1024) break;
        buf.resize(buf.size() * 2);
    }
    for (const wchar_t* q = buf.data(); *q; q += wcslen(q) + 1) out.push_back(q);
    return out;
}
// v2.4.6: 책갈피 기록은 지우는 곳이 없어 쌓이기만 했음 — 파일이 200개를 넘으면 읽던 곳 기록이 남아 있는
// (최근에 읽은) 파일과 지금 파일의 책갈피만 남김. 읽던 곳 기록도 150개만 남기는 규칙과 맞춤.
static void PruneMarks() {
    std::vector<wstring> marks = IniSection(L"mark");
    const size_t cap = std::max<size_t>(200, (size_t)g_adv.posMax + 50);  // 읽던 곳 기록을 늘려 두었으면 책갈피도 그만큼
    if (marks.size() <= cap) return;
    std::vector<wstring> pos = IniSection(L"pos");
    const wstring me = g_posPath.empty() ? wstring() : PosKey(g_posPath);
    auto keyOf = [](const wstring& line) { size_t e = line.find(L'='); return e == wstring::npos ? line : line.substr(0, e); };
    std::vector<wstring> keep;
    for (auto& m : marks) {
        wstring k = keyOf(m);
        bool live = k == me;
        for (auto& pl : pos) if (!live && keyOf(pl) == k) live = true;
        if (live) keep.push_back(m);
    }
    if (keep.size() > cap) keep.resize(cap);
    wstring sec;
    for (auto& e : keep) { sec += e; sec += L'\0'; }
    sec += L'\0';
    WritePrivateProfileSectionW(L"mark", sec.c_str(), g_ini.c_str());
}
static void SaveMarks(const std::vector<long>& v) {
    if (g_posPath.empty() || g_ini.empty()) return;
    if (v.empty()) { WritePrivateProfileStringW(L"mark", PosKey(g_posPath).c_str(), nullptr, g_ini.c_str()); return; }
    wstring s = std::to_wstring((long)g_out.size());
    for (size_t i = 0; i < v.size(); ++i) s += (i ? L"," : L";") + std::to_wstring(v[i]);
    WritePrivateProfileStringW(L"mark", PosKey(g_posPath).c_str(), s.c_str(), g_ini.c_str());
    PruneMarks();
}
// 글 맨 앞에 목차를 넣음 (프로그램이 넣었던 목차가 있으면 새 목차로 바꿈).
// 화면 칸이 아니라 정리 결과 자체를 바꾸므로 큰 글도 저장·결과 복사·정리 모드 전환 뒤에 그대로 남음.
// 책갈피는 넣은 길이만큼 뒤로 옮겨 같은 글을 가리키게 하고, 화면은 넣은 목차로 이동함
static void TocInsert() {
    if (g_busy || g_text.empty() || !g_reading) return;
    EditCommit();         // 고친 글은 정리 결과에 옮김 (v2.5.7: 글 크기와 상관없이) → 정리 결과 = 지금 화면 글
    const U32& cur = g_out;
    U32 nt;
    size_t ob = 0, nb = 0, count = 0;
    bool replaced = false;
    if (!BuildTocInsert(cur, nt, ob, nb, count, replaced)) return;
    // 위치 옮김 (결과 칸 글자 위치 기준)
    long oldBody = CpOf(cur, ob), newBody = CpOf(nt, nb);
    long delta = newBody - oldBody;
    std::vector<long> marks = LoadMarks();  // 지금 길이 기준으로 읽음 (g_out을 바꾸기 전)
    CommitResult(nt);  // 원본 맨 앞에도 넣고 위치 표를 맞춤 (v2.5.7: 정리 모드 원본 칸·연동·다시 정리에도 목차가 남음)
    g_editPending = false;
    g_dstDirty = false;  // 다시 넣을 때 정리 결과(지금 바꾼 글)에서 넣게 함
    // 넣은 목차를 바로 확인하도록 화면과 커서를 목차 머리 줄(── 목차 ──) 앞으로
    TocBlock head = FindTocBlock(g_out);
    long headCp = head.found ? CpOf(g_out, head.a) : 0;
    ReloadDst(headCp);
    {
        bool os = g_syncing; g_syncing = true;
        SendMessageW(g_dst, EM_SETSEL, headCp, headCp);
        g_syncing = os;
    }
    g_dstDirty = true;   // 저장하지 않은 고친 내용
    ++g_rpTextSerial;
    if (!marks.empty()) {
        for (long& x : marks) if (x >= oldBody) x += delta;
        SaveMarks(marks);
    }
    g_readPct = -1;
    SetStatus(L"목차 " + std::to_wstring(count) + (replaced ? L"줄로 글 앞 목차를 새로 바꿨습니다." : L"줄을 글 맨 앞에 넣었습니다.") +
              L"  읽던 곳으로: [목차]에서 회차 고르기   ·   파일에 남기려면 [저장]");
    g_statusOk = true;
    InvalidateRect(g_hwnd, &g_rcStatus, FALSE);
    SetFocus(g_dst);
}
// ---------------------------------------------------------------------------
// 글 앞 목차 클릭 (v2.5.6): 읽기 모드에서 글 앞 목차의 회차 줄을 누르면 본문의 그 회차로 이동.
// 줄 어디를 눌러도(글자 끝 오른쪽 빈 곳 포함) 같음. 마우스를 올린 줄은 밑줄로 표시(글 칸 위에 그리기만 함: 글·서식은 그대로).
// 수정 모드에서는 쓰지 않음(보통 편집). 목차 줄 위치는 글이 바뀔 때만 글 앞부분에서 다시 찾음(마우스를 움직일 때 빠르게).
struct TocClickCache { HWND w = nullptr; unsigned long long serial = ~0ULL; std::vector<std::pair<long, long>> ent; };  // 줄마다 [시작, 줄 끝 글자) (결과 칸 글자 위치)
static TocClickCache g_tcc;
static int g_tocHover = -1;
static void TocClickBuild() {
    if (g_tcc.w == g_dst && g_tcc.serial == g_rpTextSerial) return;
    g_tcc.w = g_dst; g_tcc.serial = g_rpTextSerial; g_tcc.ent.clear();
    g_tocHover = -1;  // 글이 바뀜: 칸을 다시 그렸으므로 밑줄도 없음
    long n = std::min(RichLen(g_dst), 300000L);  // 글 앞 목차는 앞쪽 60줄 안에서 시작 (목차가 길어도 3000줄 안팎)
    if (n <= 0) return;
    wstring w((size_t)n + 1, L'\0');
    TEXTRANGEW tr; tr.chrg.cpMin = 0; tr.chrg.cpMax = n; tr.lpstrText = &w[0];
    long got = (long)SendMessageW(g_dst, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
    w.resize(got > 0 ? (size_t)got : 0);
    U32 t;
    std::vector<long> cp;  // t의 글자마다 결과 칸 위치
    t.reserve(w.size()); cp.reserve(w.size() + 1);
    for (size_t i = 0; i < w.size(); ++i) {
        wchar_t c = w[i];
        long at = (long)i;
        char32_t u = c;
        if (c == L'\n' && i > 0 && w[i - 1] == L'\r') continue;
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) { u = 0x10000 + ((c - 0xD800) << 10) + (w[i + 1] - 0xDC00); ++i; }
        if (u == '\r' || u == 0x0B) u = '\n';
        t += u; cp.push_back(at);
    }
    cp.push_back((long)w.size());
    TocBlock blk = FindTocBlock(t);
    if (!blk.found) return;
    ForEachLine(t, blk.a, blk.b, U'\n', [&](size_t a, size_t i) {
        if (i > a && IsChapterLine(t, a, i)) g_tcc.ent.push_back({cp[a], cp[i]});
        return true;
    });
}
static int TocHitAt(int x, int y) {
    if (!g_reading || g_readEdit || g_text.empty() || g_busy) return -1;
    TocClickBuild();
    const auto& e = g_tcc.ent;
    if (e.empty()) return -1;
    POINTL pt = {x, y};
    long ci = (long)SendMessageW(g_dst, EM_CHARFROMPOS, 0, (LPARAM)&pt);
    if (ci < e.front().first || ci > e.back().second) return -1;
    size_t lo = 0, hi = e.size();  // ci를 품은 줄 (시작 <= ci <= 줄 끝)
    while (hi - lo > 1) { size_t m = (lo + hi) / 2; if (e[m].first <= ci) lo = m; else hi = m; }
    if (ci < e[lo].first || ci > e[lo].second) return -1;
    // 위아래로는 그 줄 높이 안일 때만 (마지막 줄 아래 빈 곳에서 가장 가까운 글자로 잡히지 않게)
    POINTL pa = {}, pn = {};
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pa, e[lo].first);
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pn, e[lo].second + 1);
    long bottom = pn.y > pa.y ? pn.y : pa.y + S(20);
    if (y < pa.y || y >= bottom) return -1;
    return (int)lo;
}
// 목차 줄 idx의 밑줄 (화면 줄마다 한 토막): x0, x1, y
struct TocSeg { int x0, x1, y; };
static std::vector<TocSeg> TocSegs(int idx, int& top, int& bottom) {
    std::vector<TocSeg> v;
    top = bottom = 0;
    if (idx < 0 || idx >= (int)g_tcc.ent.size()) return v;
    long a = g_tcc.ent[idx].first, b = g_tcc.ent[idx].second;
    static HFONT mf = nullptr; static int asc = 0, lh = 0;
    if (mf != g_readFont) {
        mf = g_readFont;
        HDC dc = GetDC(g_dst); HGDIOBJ o = SelectObject(dc, g_readFont);
        TEXTMETRICW tm = {}; GetTextMetricsW(dc, &tm);
        SelectObject(dc, o); ReleaseDC(g_dst, dc);
        asc = tm.tmAscent; lh = tm.tmHeight;
    }
    RECT fr; SendMessageW(g_dst, EM_GETRECT, 0, (LPARAM)&fr);
    long la = (long)SendMessageW(g_dst, EM_EXLINEFROMCHAR, 0, a), lb = (long)SendMessageW(g_dst, EM_EXLINEFROMCHAR, 0, b);
    for (long L = la; L <= lb && L - la < 20; ++L) {
        long s0 = L == la ? a : (long)SendMessageW(g_dst, EM_LINEINDEX, L, 0);
        POINTL ps = {}, pe = {};
        SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&ps, s0);
        int x1 = fr.right;
        if (L == lb) { SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pe, b); x1 = pe.x; }
        if (x1 > ps.x) v.push_back({ps.x, x1, ps.y + asc + S(2)});
        if (v.size() == 1) top = ps.y;
        bottom = ps.y + lh + S(4);
    }
    return v;
}
static void TocHoverInvalidate(int idx) {
    int top = 0, bottom = 0;
    if (TocSegs(idx, top, bottom).empty()) return;
    RECT rc; GetClientRect(g_dst, &rc);
    rc.top = std::max<LONG>(rc.top, top); rc.bottom = std::min<LONG>(rc.bottom, bottom);
    if (rc.bottom > rc.top) InvalidateRect(g_dst, &rc, FALSE);
}
static void TocHoverSet(int idx) {
    if (g_tcc.w != g_dst || g_tcc.serial != g_rpTextSerial) g_tocHover = -1;  // 글이 바뀜: 이미 다시 그려짐
    if (idx == g_tocHover) return;
    int old = g_tocHover;
    g_tocHover = idx;
    if (old >= 0) { TocHoverInvalidate(old); UpdateWindow(g_dst); }  // 화면이 움직이기 전에 지운 모습으로
    if (idx >= 0) TocHoverInvalidate(idx);
}
static void TocHoverPaint(HWND h) {
    if (g_tocHover < 0 || h != g_dst || !g_reading || g_readEdit || g_tcc.w != g_dst || g_tcc.serial != g_rpTextSerial) return;
    int top = 0, bottom = 0;
    std::vector<TocSeg> v = TocSegs(g_tocHover, top, bottom);
    if (v.empty()) return;
    COLORREF fg, bg; ViewColors(fg, bg);
    HDC dc = GetDC(h);
    HPEN pen = CreatePen(PS_SOLID, std::max(1, S(1)), fg);
    HGDIOBJ op = SelectObject(dc, pen);
    for (auto& sg : v) { MoveToEx(dc, sg.x0, sg.y, nullptr); LineTo(dc, sg.x1, sg.y); }
    SelectObject(dc, op); DeleteObject(pen);
    ReleaseDC(h, dc);
}
static void TocClickJump(int idx) {
    const U32& hay = FindHay();
    size_t p = TocTargetOf(hay, (size_t)idx);
    if (p == U32::npos) { SetStatus(L"본문에서 이 회차 제목을 찾지 못했습니다."); return; }
    TocHoverSet(-1);
    ScrollToChar(g_dst, CpOf(hay, p));
    g_readPct = -1;
}
// 읽기 모드: 본문의 회차 제목 줄 강조 (v2.5.8) — 글자색을 배색에 어울리는 강조색으로, 짧은 제목은 굵게.
// 바뀐 곳 표시처럼 화면에 보이는 부분(앞뒤 한 화면 여유)만 칠하고, 글·저장 내용·되돌리기 기록에는 남지 않음.
// 줄 높이·줄 나눔이 바뀌지 않게 글자 크기는 그대로 두고, 굵게는 한 줄에 넉넉히 들어가는 짧은 제목만.
// 수정 모드에서는 지움 (치는 글자가 강조 모양을 이어받지 않게). 글 앞 목차 줄은 칠하지 않음 (목차 줄은 마우스 밑줄로 따로 표시)
struct ChapEmph { HWND w = nullptr; long lo = -1, hi = -1; unsigned long long look = ~0ULL, serial = ~0ULL; std::vector<std::pair<long, long>> runs; };
static ChapEmph g_ce;
static const long kChapBoldMax = 24;  // 굵게 하는 제목 길이(글자)
static COLORREF ChapEmphColor() {
    COLORREF fg, bg; ViewColors(fg, bg);
    double lum = (0.299 * GetRValue(bg) + 0.587 * GetGValue(bg) + 0.114 * GetBValue(bg)) / 255.0;
    COLORREF ac = lum < 0.45 ? RGB(128, 178, 255) : RGB(28, 92, 196);  // 어두운 배색: 밝은 파랑, 밝은 배색: 짙은 파랑
    auto mix = [](int a, int b) { return (a * 40 + b * 60) / 100; };  // 글자색 40% + 강조색 60% (배색과 너무 동떨어지지 않게)
    return RGB(mix(GetRValue(fg), GetRValue(ac)), mix(GetGValue(fg), GetGValue(ac)), mix(GetBValue(fg), GetBValue(ac)));
}
static void ChapEmphSet(ITextDocument* doc, long a, long b, bool on) {
    ITextRange* r = nullptr;
    if (FAILED(doc->Range(a, b, &r)) || !r) return;
    ITextFont* f = nullptr;
    if (SUCCEEDED(r->GetFont(&f)) && f) {
        COLORREF fg, bg; ViewColors(fg, bg);
        f->SetForeColor((long)(on ? ChapEmphColor() : fg));
        f->SetBold(((on && b - a <= kChapBoldMax) || g_vBold) ? tomTrue : tomFalse);
        f->Release();
    }
    r->Release();
}
// 앞서 칠한 곳 중 want에 없는 곳은 원래 모양으로, want의 새 곳은 강조 (둘 다 정렬된 목록)
static void ChapEmphPaint(const std::vector<std::pair<long, long>>& want) {
    ITextDocument* doc = TomDocOf(g_dst);
    if (!doc) return;
    bool ol = g_loading, os = g_syncing;
    g_loading = true; g_syncing = true;  // 바뀜·선택 알림 무시 (글은 그대로)
    {
        RoUnlock unlock(g_dst);
        doc->Undo(tomSuspend, nullptr);
        for (auto& r : g_ce.runs) if (!std::binary_search(want.begin(), want.end(), r)) ChapEmphSet(doc, r.first, r.second, false);
        for (auto& r : want) if (!std::binary_search(g_ce.runs.begin(), g_ce.runs.end(), r)) ChapEmphSet(doc, r.first, r.second, true);
        doc->Undo(tomResume, nullptr);
    }
    doc->Release();
    g_loading = ol; g_syncing = os;
    g_ce.runs = want;
}
static void ChapEmphTick() {
    if (g_ce.w != g_dst) { g_ce = ChapEmph(); g_ce.w = g_dst; }
    if (!g_reading) { g_ce.runs.clear(); g_ce.lo = g_ce.hi = -1; return; }  // 정리 모드로 가며 글을 새로 넣음: 칠한 것도 없어짐
    bool show = !g_readEdit && !g_busy && !g_loading && !g_text.empty();
    if (!show) {
        if (!g_ce.runs.empty()) ChapEmphPaint({});
        g_ce.lo = g_ce.hi = -1;
        return;
    }
    RECT rc; GetClientRect(g_dst, &rc);
    POINTL p0 = {0, 0}, p1 = {rc.right > 1 ? rc.right - 1 : 0, rc.bottom > 1 ? rc.bottom - 1 : 0};
    long first = (long)SendMessageW(g_dst, EM_CHARFROMPOS, 0, (LPARAM)&p0);
    long last = (long)SendMessageW(g_dst, EM_CHARFROMPOS, 0, (LPARAM)&p1);
    if (last < first) std::swap(first, last);
    bool fresh = g_ce.look == g_lookGen && g_ce.serial == g_rpTextSerial;
    if (fresh && g_ce.lo >= 0 && first >= g_ce.lo && last <= g_ce.hi) return;  // 그대로
    if (!fresh && !g_ce.runs.empty()) ChapEmphPaint({});  // 글이나 모양이 바뀜: 앞서 칠한 곳을 기본 모양으로 (자리가 조금 어긋나도 기본 모양이라 해가 없음)
    long len = RichLen(g_dst);
    long span = std::max(800L, last - first);
    long lo = std::max(0L, first - span - 200), hi = std::min(len, last + span);
    std::vector<std::pair<long, long>> want;
    if (hi > lo) {
        wstring w((size_t)(hi - lo) + 1, L'\0');
        TEXTRANGEW tr; tr.chrg.cpMin = lo; tr.chrg.cpMax = hi; tr.lpstrText = &w[0];
        long got = (long)SendMessageW(g_dst, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
        w.resize(got > 0 ? (size_t)got : 0);
        TocClickBuild();  // 글 앞 목차 줄 (칠하지 않음)
        long tocA = g_tcc.ent.empty() ? -1 : g_tcc.ent.front().first, tocB = g_tcc.ent.empty() ? -1 : g_tcc.ent.back().second;
        size_t a = 0;
        bool firstLine = lo > 0;  // 범위 앞쪽에서 잘린 줄은 건너뜀
        for (size_t i = 0; i <= w.size(); ++i) {
            if (i < w.size() && w[i] != L'\r' && w[i] != L'\n' && w[i] != 0x0B) continue;
            bool cut = i >= w.size() && hi < len;  // 범위 뒤쪽에서 잘린 줄
            if (!firstLine && !cut && i > a && i - a <= 200) {
                U32 t;
                for (size_t k = a; k < i; ++k) {
                    wchar_t c = w[k];
                    if (c >= 0xD800 && c <= 0xDBFF && k + 1 < i) { t += (char32_t)(0x10000 + ((c - 0xD800) << 10) + (w[k + 1] - 0xDC00)); ++k; }
                    else t += (char32_t)c;
                }
                long ca = lo + (long)a, cb = lo + (long)i;
                bool inToc = tocA >= 0 && cb > tocA && ca <= tocB;
                if (!inToc && IsChapterLine(t, 0, t.size())) want.push_back({ca, cb});
            }
            firstLine = false;
            a = i + 1;
        }
    }
    std::sort(want.begin(), want.end());
    if (want != g_ce.runs) ChapEmphPaint(want);
    g_ce.lo = lo; g_ce.hi = hi; g_ce.look = g_lookGen; g_ce.serial = g_rpTextSerial;
}
static void AddMark() {
    if (!g_reading) return;
    EditCommit();  // 책갈피 위치·%는 고친 글 기준
    if (g_posPath.empty()) { SetStatus(L"책갈피는 파일로 연 글에서 쓸 수 있습니다."); return; }
    std::vector<long> v = LoadMarks();
    long top = GlobalTop();
    for (long x : v) if (labs(x - top) < 20) { SetStatus(L"이미 책갈피가 있는 곳입니다."); return; }
    if (v.size() >= 100) v.erase(v.begin());
    v.push_back(top);
    std::sort(v.begin(), v.end());
    SaveMarks(v);
    SetStatus(L"책갈피를 추가했습니다. (" + std::to_wstring(g_out.empty() ? 0 : (int)(100.0 * top / g_out.size() + 0.5)) + L"%)");
}
static void ShowMarkMenu(HWND anchor) {
    HideTip();
    EditCommit();  // 책갈피 글귀는 고친 글에서 (수정 전 글이 보이지 않게)
    std::vector<long> v = LoadMarks();
    HMENU m = CreatePopupMenu();
    bool file = !g_posPath.empty();
    AppendMenuW(m, MF_STRING | (file ? 0 : MF_GRAYED), ID_MARK_ADD, L"지금 위치에 책갈피 추가\tCtrl+B");
    if (!file) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"(파일로 연 글에서 쓸 수 있습니다)");
    if (!v.empty()) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (size_t k = 0; k < v.size(); ++k) {
        size_t a = (size_t)std::max(0L, v[k]);
        if (a > g_out.size()) a = g_out.size();
        while (a < g_out.size() && (g_out[a] == '\n' || g_out[a] == ' ')) ++a;
        U32 line;
        for (size_t q = a; q < g_out.size() && g_out[q] != '\n' && line.size() < 30; ++q) if (!IsInvisibleCh(g_out[q])) line += g_out[q];
        int pct = g_out.empty() ? 0 : (int)(100.0 * v[k] / g_out.size() + 0.5);
        wstring w = std::to_wstring(pct) + L"%   " + MenuText(U32ToW(line, false));
        AppendMenuW(m, MF_STRING, ID_MARK_BASE + (UINT)k, w.c_str());
    }
    if (!v.empty()) { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AppendMenuW(m, MF_STRING, ID_MARK_CLEAR, L"이 글의 책갈피 모두 지우기"); }
    RECT r; GetWindowRect(anchor, &r);
    int cmd = TrackBtnMenu(m, anchor, TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom);
    DestroyMenu(m);
    if (cmd == ID_MARK_ADD) AddMark();
    else if (cmd == ID_MARK_CLEAR) { SaveMarks({}); SetStatus(L"이 글의 책갈피를 모두 지웠습니다."); }
    else if (cmd >= ID_MARK_BASE && cmd < ID_MARK_BASE + (int)v.size()) { GoToGlobal(v[cmd - ID_MARK_BASE]); g_readPct = -1; }
    SetFocus(g_dst);
}

// 화면 색 바꾸기 (설정값은 SkinOf 참고)
static void RethemeSubWindows();
static void SetTheme(int mode) {
    g_themeMode = (mode >= 0 && mode <= 3) ? mode : 0;
    ApplyThemeColors(SkinOf(g_themeMode));
    ApplyTitleBar(g_hwnd);
    for (HWND e : {g_src, g_dst}) { ApplyScrollTheme(e); RecolorEdit(e); }
    RedrawWindow(g_hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    RethemeSubWindows();
}
// 메뉴 항목 앞의 색 견본: 바탕 · 종이 · 강조색
static HBITMAP SkinSwatch(int skin) {
    int w = S(30), h = S(14);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) return bmp;
    const Skin& k = kSkins[skin];
    auto px = [](COLORREF c) { return 0xFF000000u | (GetRValue(c) << 16) | (GetGValue(c) << 8) | GetBValue(c); };
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        bool edge = y == 0 || x == 0 || y == h - 1 || x == w - 1;
        ((unsigned*)bits)[y * w + x] = px(edge ? k.edge : x * 3 < w ? k.bg : x * 3 < w * 2 ? k.paper : k.ac);
    }
    return bmp;
}
static void ShowThemeMenu(HWND anchor) {
    HideTip();
    HMENU m = CreatePopupMenu();
    static const struct { int mode, skin; } items[] = {{1, SKIN_BLUE}, {3, SKIN_IVORY}, {2, SKIN_DARK}, {0, -1}};
    HBITMAP sw[3] = {};
    for (auto& it : items) {
        if (it.skin < 0) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING | (g_themeMode == it.mode ? MF_CHECKED : 0), ID_THEME_SYS + it.mode, it.mode == 1 ? L"청회색 (기본)" : ThemeName(it.mode));
        if (it.skin < 0) continue;
        MENUITEMINFOW mi = {};
        mi.cbSize = sizeof(mi); mi.fMask = MIIM_BITMAP; mi.hbmpItem = sw[it.skin] = SkinSwatch(it.skin);
        SetMenuItemInfoW(m, ID_THEME_SYS + it.mode, FALSE, &mi);
    }
    RECT r; GetWindowRect(anchor, &r);
    int cmd = TrackBtnMenu(m, anchor, TPM_RIGHTALIGN | TPM_TOPALIGN, r.right, r.bottom);
    DestroyMenu(m);
    for (HBITMAP b : sw) if (b) DeleteObject(b);
    if (cmd >= ID_THEME_SYS && cmd <= ID_THEME_SYS + 3) {
        SetTheme(cmd - ID_THEME_SYS);
        IniSet(L"theme", g_themeMode);
        SetStatus(wstring(L"화면 색: ") + ThemeName(g_themeMode));
    }
}
static void ShowRecentMenu(HWND anchor, HWND clickBtn) {
    HideTip();
    std::vector<wstring> v = LoadRecent();
    bool repaired = false;
    std::vector<bool> missing(v.size(), false);
    for (size_t k = 0; k < v.size(); ++k) {
        if (FileExists(v[k])) continue;
        wstring recovered = RecoverDamagedRecentPath(v[k]);
        if (recovered.empty()) { missing[k] = true; continue; }
        v[k].swap(recovered);
        repaired = true;
    }
    if (repaired) SaveRecent(v); // persist uniquely recovered paths in lossless form
    HMENU m = CreatePopupMenu();
    if (v.empty()) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"(최근에 연 파일이 없습니다)");
    for (size_t k = 0; k < v.size(); ++k) {
        // 옮겨지거나 지워진 파일(연결이 끊긴 외장 드라이브·네트워크 포함)은 회색으로만 표시하고 고를 수 없게 함.
        // 목록에서는 지우지 않으므로 드라이브를 다시 연결하면 그대로 다시 쓸 수 있음.
        wstring name = MenuText(FileName(v[k]));
        wchar_t buf[64] = {};
        GetPrivateProfileStringW(L"pos", PosKey(v[k]).c_str(), L"", buf, 64, g_ini.c_str());
        long a = 0, b = 0;
        wstring w = (v.size() >= 10 && k + 1 < 10 ? L"  " : L"") + std::to_wstring(k + 1) + L"  " + name;  // 10번부터 두 자리 — 한 자리 번호 앞에 공백 두 칸(숫자 한 자리 폭)으로 줄 맞춤
        if (swscanf(buf, L"%ld,%ld", &a, &b) == 2 && b > 0) w += L"\t" + std::to_wstring((int)(100.0 * a / b + 0.5)) + L"%";
        AppendMenuW(m, MF_STRING | (missing[k] ? MF_GRAYED : 0), ID_RECENT_BASE + (UINT)k, w.c_str());
    }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (IniGet(L"resume", 0) ? MF_CHECKED : 0), ID_RESUME, L"프로그램을 켜면 마지막 글 이어서 열기");
    if (!v.empty()) AppendMenuW(m, MF_STRING, ID_RECENT_CLEAR, L"목록 비우기");
    RECT r; GetWindowRect(anchor, &r);
    int cmd = TrackBtnMenu(m, clickBtn, TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom);
    DestroyMenu(m);
    if (cmd == ID_RESUME) {
        bool on = !IniGet(L"resume", 0);
        IniSet(L"resume", on ? 1 : 0);
        SetStatus(on ? L"다음부터 프로그램을 켜면 마지막에 본 글을 읽던 곳에서 이어서 엽니다." : L"프로그램을 켜면 빈 화면으로 시작합니다.");
    } else if (cmd == ID_RECENT_CLEAR) {  // v2.4.6: 실수로 누르면 되돌릴 수 없으므로 한 번 확인 (파일은 지우지 않음)
        if (MessageBoxW(g_hwnd, L"최근 파일 목록을 모두 비울까요?\n(파일과 읽던 곳 기록은 그대로입니다)", L"야문 클린리더",
                        MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) == IDOK) {
            SaveRecent({}); SetStatus(L"최근 파일 목록을 비웠습니다.");
        }
    }
    else if (cmd >= ID_RECENT_BASE && cmd < ID_RECENT_BASE + (int)v.size()) {
        wstring path = v[cmd - ID_RECENT_BASE];
        if (!FileExists(path)) SetStatus(L"파일을 찾을 수 없습니다: " + FileName(path));  // 메뉴를 연 뒤에 옮겨진 경우
        else if (ConfirmLeave(L"다른 파일을 엶")) LoadFile(path);
    }
}

static HWND g_rpWnd;  // 찾기·바꾸기 창
static void RpPlaceCenter(HWND w);
// 전체 화면 (읽기 모드)
static WINDOWPLACEMENT g_wpBeforeFull = {sizeof(WINDOWPLACEMENT)};
static LONG g_styleBeforeFull = 0;
static void SetFullscreen(bool on) {
    if (on == g_fullscreen) return;
    if (on && !g_reading) SetReading(true);
    if (on) {
        g_wpBeforeFull.length = sizeof(g_wpBeforeFull);
        GetWindowPlacement(g_hwnd, &g_wpBeforeFull);
        g_styleBeforeFull = GetWindowLongW(g_hwnd, GWL_STYLE);
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        g_fullscreen = true;
        SetWindowLongW(g_hwnd, GWL_STYLE, (g_styleBeforeFull & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
        SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
    } else {
        g_fullscreen = false;
        SetWindowLongW(g_hwnd, GWL_STYLE, g_styleBeforeFull);
        SetWindowPlacement(g_hwnd, &g_wpBeforeFull);
        SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    SetWindowTextW(g_btnFull, g_fullscreen ? L"전체 화면 끝" : L"전체 화면");
    FullTip();
    Layout();
    InvalidateRect(g_hwnd, nullptr, TRUE);
    for (HWND b : {g_btnToc, g_btnFind, g_btnMark, g_btnAuto, g_btnScroll, g_btnScrSet, g_btnEdit, g_btnTts, g_btnTtsSet, g_btnFull}) InvalidateRect(b, nullptr, FALSE);  // 놓인 곳에 따라 바탕색이 다름
    if (g_rpWnd) RpPlaceCenter(g_rpWnd);  // 찾기·바꾸기 창이 열려 있으면 바뀐 화면의 가운데로
    SetFocus(g_dst);
}
// 글자 크기 한 단계 (Ctrl+휠, Ctrl + / -)
static void StepFontSize(int dir) {
    int n = (int)(sizeof(kSizes) / sizeof(*kSizes)), i = 0;
    for (int k = 0; k < n; ++k) if (kSizes[k] <= g_vSize) i = k;
    i += dir;
    if (i < 0 || i >= n) return;
    g_vSize = kSizes[i];
    SendMessageW(g_cbVSize, CB_SETCURSEL, i, 0);
    SaveView();
    ApplyView(true, true);
}

// 자동 넘김 (읽기 모드): 정한 시간마다 다음 쪽. 손으로 넘기면 그때부터 다시 셈.
// 글 끝에 닿거나, 정리 모드로 가거나, 새 글을 열거나, Esc·같은 단추를 누르면 멈춤
static void AutoArm() { if (g_autoSec > 0) SetTimer(g_hwnd, TIMER_AUTO, (UINT)g_autoSec * 1000, nullptr); }
// 읽는 동안 화면이 저절로 꺼지지 않게 (자동 넘김·자동 스크롤 중에만)
static void AutoAwake(bool on) { SetThreadExecutionState(on ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED) : ES_CONTINUOUS); }
static void ScrEnd(bool ease);
static void TtsStop(const wchar_t* why);
static void AutoStop(const wchar_t* why) {
    if (g_ttsOn) { TtsStop(why); return; }  // 셋 가운데 하나만 켜짐
    if (g_autoSec <= 0 && g_scrMs <= 0) return;
    if (g_scrMs > 0) {
        ScrEnd(why != nullptr);
        if (!why) why = L"자동 스크롤을 멈췄습니다.";  // 조작 안내가 상태줄에 남지 않게
    }
    g_autoSec = 0;
    g_scrMs = 0;
    KillTimer(g_hwnd, TIMER_AUTO);
    AutoAwake(false);
    if (g_fullscreen) InvalidateRect(g_hwnd, &g_rcDstHead, FALSE);  // 안내 글 (전체 화면은 칸 머리에 있음)
    for (HWND b : {g_btnAuto, g_btnScroll, g_btnScrSet}) if (b) InvalidateRect(b, nullptr, FALSE);
    if (why) SetStatus(why);
}
static void AutoStart(int sec) {
    if (!g_reading || g_text.empty()) { SetStatus(L"자동 넘김은 글을 연 뒤 읽기 모드에서 쓸 수 있습니다."); return; }
    if (g_scrMs > 0 || g_ttsOn) AutoStop(nullptr);  // 셋 가운데 하나만
    g_autoSec = sec;
    IniSet(L"autosec", sec);
    AutoArm();
    AutoAwake(true);
    InvalidateRect(g_btnAuto, nullptr, FALSE);
    SetStatus(L"자동 넘김: " + std::to_wstring(sec) + L"초마다 다음 쪽으로 넘깁니다.   멈춤: 같은 단추 또는 Esc");
    SetFocus(g_dst);
}
// ---------------------------------------------------------------------------
// 자동 스크롤 (읽기 모드): 글이 천천히 위로 올라감.
// RichEdit는 긴 글에서 픽셀 단위로 정확히 옮길 수 없으므로(스크롤 위치가 16비트), 글 칸은 한 줄씩 옮기고
// 그 앞뒤 모습을 그림으로 떠서 글 칸을 덮은 창에 1픽셀씩 밀어 보여 줌. 글 칸은 늘 보이는 곳보다 많아야 한 줄 앞에 있음.
// 그림으로 뜰 수 없거나 PC가 따라오지 못하면 덮은 창 없이 한 줄씩 올림. 꺼져 있을 때는 아무 일도 하지 않음.
struct ScrPic {
    HDC dc = nullptr; HBITMAP bm = nullptr; HGDIOBJ old = nullptr; DWORD* px = nullptr;
    void Free() { if (dc) { SelectObject(dc, old); DeleteObject(bm); DeleteDC(dc); } dc = nullptr; bm = nullptr; px = nullptr; }
    bool Make(int w, int h) {
        Free();
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;  // 위에서 아래로
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        void* p = nullptr;
        bm = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &p, nullptr, 0);
        if (!bm) return false;
        dc = CreateCompatibleDC(nullptr);
        if (!dc) { DeleteObject(bm); bm = nullptr; return false; }
        old = SelectObject(dc, bm);
        px = (DWORD*)p;
        return true;
    }
};
static struct ScrState {
    HWND cover = nullptr;       // 글 칸을 덮는 창 (마우스는 뒤의 글 칸으로 지나감)
    ScrPic a, b, f;             // a: 옮기기 전, b: 한 줄 옮긴 뒤(글 칸의 지금 모습), f: 화면에 낼 그림
    int w = 0, h = 0;
    bool smooth = true;         // 거짓: 한 줄씩
    bool ready = false;         // 덮은 창을 쓰는 중
    bool paused = false;
    int how = -1;               // 그림 뜨는 방법 (-1: 아직 모름)
    int checks = 0;             // 두 그림이 이어지는지 확인한 횟수
    int slow = 0;               // 그림 뜨기가 연달아 늦은 횟수
    int d = 0;                  // a → b 사이 픽셀 수
    double pos = 0;             // 지금 밀어 올린 픽셀 수 (0 ~ d)
    double lineMs = 0;          // 한 줄씩 방식: 지난 시간
    double last = 0;            // 앞 틱 시각
    double changed = 0;         // 글 칸이 바뀐 것을 본 시각 (0: 없음)
    double endAt = 0;           // 더 올라가지 않기 시작한 시각
    HWND ed = nullptr; long line = -1; RECT rc = {}; int look = 0; long long serial = 0;  // 마지막으로 본 글 칸
} g_scr;
static const int kScrMs[] = {1000, 1500, 2000, 3000, 4000, 5000};
static const int kScrN = (int)(sizeof(kScrMs) / sizeof(*kScrMs));
static wstring ScrSecText(int ms) { wstring t = std::to_wstring(ms / 1000); if (ms % 1000) t += L"." + std::to_wstring(ms % 1000 / 100); return t; }
static double ScrNow() {  // 1/1000초
    LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}
static RECT ScrRect() {  // 글 칸의 글 부분 (스크롤 막대 제외, 화면 좌표)
    RECT r; GetClientRect(g_dst, &r); MapWindowPoints(g_dst, nullptr, (POINT*)&r, 2); return r;
}
static void ScrNote() {  // 지금 글 칸의 모습을 기억
    g_scr.ed = g_dst; g_scr.look = g_lookGen; g_scr.serial = (long long)g_rpTextSerial;
    g_scr.line = (long)SendMessageW(g_dst, EM_GETFIRSTVISIBLELINE, 0, 0);
    GetClientRect(g_dst, &g_scr.rc);
}
static bool ScrMoved() {  // 우리가 옮긴 것 말고 달라진 것이 있는지 (휠·쪽 넘김·목차·글꼴·창 크기 등)
    RECT r; GetClientRect(g_dst, &r);
    return g_scr.ed != g_dst || g_scr.look != g_lookGen || g_scr.serial != (long long)g_rpTextSerial || !EqualRect(&r, &g_scr.rc) ||
           g_scr.line != (long)SendMessageW(g_dst, EM_GETFIRSTVISIBLELINE, 0, 0);
}
static void ScrHide() {
    if (g_scr.cover && IsWindowVisible(g_scr.cover)) { UpdateWindow(g_dst); ShowWindow(g_scr.cover, SW_HIDE); }
    g_scr.ready = false;
}
static void ScrFree() {
    ScrHide();
    if (g_scr.cover) DestroyWindow(g_scr.cover);
    g_scr.cover = nullptr;
    g_scr.a.Free(); g_scr.b.Free(); g_scr.f.Free();
    g_scr.w = g_scr.h = 0;
}
static void ScrPlace() {  // 창을 옮기면 덮은 창도 따라감
    if (!g_scr.ready || !g_scr.cover) return;
    RECT r = ScrRect();
    SetWindowPos(g_scr.cover, nullptr, r.left, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static bool ScrShot(ScrPic& t, int how) {  // 글 칸의 지금 모습을 그림으로
    COLORREF fg, bg; ViewColors(fg, bg);
    RECT r = {0, 0, g_scr.w, g_scr.h};
    HBRUSH br = CreateSolidBrush(bg);
    FillRect(t.dc, &r, br);
    DeleteObject(br);
    if (how == 0) { if (!PrintWindow(g_dst, t.dc, 1 /*PW_CLIENTONLY*/)) return false; }
    else SendMessageW(g_dst, WM_PRINTCLIENT, (WPARAM)t.dc, PRF_CLIENT | PRF_ERASEBKGND);
    GdiFlush();
    for (size_t i = 0, n = (size_t)g_scr.w * g_scr.h; i < n; ++i) t.px[i] |= 0xFF000000;  // 불투명하게
    return true;
}
static bool ScrHasInk(const ScrPic& t) {  // 글자가 그려졌는지 (빈 그림·까만 그림이면 못 쓰는 방법)
    COLORREF fg, bg; ViewColors(fg, bg);
    const DWORD b = ((DWORD)GetRValue(bg) << 16) | ((DWORD)GetGValue(bg) << 8) | GetBValue(bg);
    size_t n = (size_t)g_scr.w * g_scr.h, ink = 0;
    for (size_t i = 0; i < n; ++i) if ((t.px[i] & 0xFFFFFF) != b) ++ink;
    return ink > 20 && ink < n / 2;
}
static bool ScrJoins() {  // b가 a를 d픽셀 밀어 올린 모습이 맞는지
    COLORREF fg, bg; ViewColors(fg, bg);
    const DWORD bk = ((DWORD)GetRValue(bg) << 16) | ((DWORD)GetGValue(bg) << 8) | GetBValue(bg);
    size_t ink = 0, bad = 0;
    for (int y = g_scr.d; y < g_scr.h - 2 * g_scr.d; ++y) {  // 맨 아래 잘린 줄은 빼고
        const DWORD *p = g_scr.a.px + (size_t)y * g_scr.w, *q = g_scr.b.px + (size_t)(y - g_scr.d) * g_scr.w;
        for (int x = 0; x < g_scr.w; ++x) {
            DWORD u = p[x] & 0xFFFFFF, v = q[x] & 0xFFFFFF;
            if (u != bk) ++ink;
            if (u != v) ++bad;
        }
    }
    return bad <= ink / 5 + 50;
}
static void ScrDraw() {
    int o = (int)g_scr.pos;
    if (o > g_scr.d) o = g_scr.d;
    const size_t w = (size_t)g_scr.w;
    int top = g_scr.d - o;  // 화면 위쪽 이만큼은 앞 그림(a), 나머지는 뒤 그림(b)
    if (top > g_scr.h) top = g_scr.h;
    if (top > 0) memcpy(g_scr.f.px, g_scr.a.px + (size_t)o * w, (size_t)top * w * 4);
    if (top < g_scr.h) memcpy(g_scr.f.px + (size_t)top * w, g_scr.b.px, (size_t)(g_scr.h - top) * w * 4);
    RECT r = ScrRect();
    POINT at = {r.left, r.top}, zero = {0, 0};
    SIZE sz = {g_scr.w, g_scr.h};
    UpdateLayeredWindow(g_scr.cover, nullptr, &at, &sz, g_scr.f.dc, &zero, 0, nullptr, ULW_OPAQUE);
}
static bool ScrAtEnd() {  // 글 끝이 보이는지
    RECT r; GetClientRect(g_dst, &r);
    POINTL p = {}; SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&p, RichLen(g_dst));
    return p.y < r.bottom;
}
static int ScrLine() {  // 글 칸을 한 줄 올리고 움직인 픽셀 수 (0: 더 올라가지 않음)
    long first = (long)SendMessageW(g_dst, EM_GETFIRSTVISIBLELINE, 0, 0);
    long c = (long)SendMessageW(g_dst, EM_LINEINDEX, first + 1, 0);
    if (c < 0) return 0;
    POINTL p = {}, q = {};
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&p, c);
    SendMessageW(g_dst, EM_LINESCROLL, 0, 1);
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&q, c);
    return (int)(p.y - q.y);
}
static void ScrGiveUp(const wchar_t* why) {  // 한 줄씩 방식으로
    ScrFree();
    g_scr.smooth = false;
    g_scr.lineMs = 0;
    ScrNote();
    SetTimer(g_hwnd, TIMER_AUTO, 50, nullptr);
    SetStatus(why);
}
// 다음 한 줄 준비. 거짓: 글 끝이거나 한 줄씩 방식으로 바뀜
static bool ScrStep() {
    double t0 = ScrNow();
    std::swap(g_scr.a, g_scr.b);
    g_scr.pos -= g_scr.d;
    if (g_scr.pos < 0) g_scr.pos = 0;
    int d = ScrLine();
    if (d <= 0 || d >= g_scr.h) { std::swap(g_scr.a, g_scr.b); g_scr.d = 0; g_scr.pos = 0; ScrNote(); return false; }
    g_scr.d = d;
    if (g_scr.pos > d - 1) g_scr.pos = d - 1;
    ChapEmphTick();  // 새로 보일 줄의 회차 제목 강조를 먼저 칠함
    bool ok = ScrShot(g_scr.b, g_scr.how);
    if (ok && g_scr.checks < 3) { ++g_scr.checks; ok = ScrJoins(); }
    ScrNote();
    if (!ok) { ScrGiveUp(L"자동 스크롤: 이 PC에서는 한 줄씩 올라갑니다.   잠시 멈춤: 클릭·Space   멈춤: Esc"); return false; }
    if (ScrNow() - t0 > 80) ++g_scr.slow; else g_scr.slow = 0;
    if (g_scr.slow >= 4) { ScrGiveUp(L"자동 스크롤: PC가 바빠 한 줄씩 올라갑니다.   잠시 멈춤: 클릭·Space   멈춤: Esc"); return false; }
    return true;
}
// 지금 글 칸 모습에서 부드러운 스크롤을 시작 (켤 때, 손으로 옮긴 뒤, 창 크기·글꼴이 바뀐 뒤)
static bool ScrBegin() {
    RECT r = ScrRect();
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w < 20 || h < 60) return false;
    if (!g_scr.cover) {
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc = {sizeof(wc)};
            wc.lpfnWndProc = [](HWND x, UINT m, WPARAM a, LPARAM b) -> LRESULT {
                if (m == WM_NCHITTEST) return HTTRANSPARENT;
                if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
                return DefWindowProcW(x, m, a, b);
            };
            wc.hInstance = g_hInst;
            wc.lpszClassName = L"YamoonCleanReaderScroll";
            RegisterClassExW(&wc);
            reg = true;
        }
        g_scr.cover = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"YamoonCleanReaderScroll", L"",
                                      WS_POPUP, r.left, r.top, w, h, g_hwnd, nullptr, g_hInst, nullptr);
    }
    if (g_scr.w != w || g_scr.h != h) {
        g_scr.w = g_scr.h = 0;
        if (g_scr.a.Make(w, h) && g_scr.b.Make(w, h) && g_scr.f.Make(w, h)) { g_scr.w = w; g_scr.h = h; }
    }
    ChapEmphTick();
    bool ok = g_scr.cover && g_scr.w > 0;
    if (ok && g_scr.how < 0) {
        ok = false;
        for (int k = 0; k < 2 && !ok; ++k) if (ScrShot(g_scr.b, k) && ScrHasInk(g_scr.b)) { g_scr.how = k; ok = true; }
    } else if (ok) ok = ScrShot(g_scr.b, g_scr.how);
    if (!ok) { ScrGiveUp(L"자동 스크롤: 이 PC에서는 한 줄씩 올라갑니다.   잠시 멈춤: 클릭·Space   멈춤: Esc"); return false; }
    g_scr.d = 0; g_scr.pos = 0; g_scr.endAt = 0;
    ScrDraw();  // 지금 모습 그대로 덮은 뒤에 뒤의 글 칸을 옮김
    ShowWindow(g_scr.cover, SW_SHOWNOACTIVATE);
    g_scr.ready = true;
    ScrStep();  // 글 끝이면 d = 0 (다음 틱에서 멈춤)
    if (g_scr.smooth && g_scr.d > 0) ScrDraw();
    g_scr.last = ScrNow();
    return g_scr.smooth;
}
static void ScrEnd(bool ease) {  // ease: 올라가던 줄을 마저 올린 뒤 걷음 (글자가 튀지 않게)
    if (g_scr.ready && ease && g_scr.d > 0 && !ScrMoved()) {
        double from = g_scr.pos, t0 = ScrNow(), t;
        while ((t = (ScrNow() - t0) / 120) < 1) { g_scr.pos = from + (g_scr.d - from) * t; ScrDraw(); Sleep(8); }
        g_scr.pos = g_scr.d; ScrDraw();
    }
    ScrFree();
    if (g_dst && g_reading) {  // 커서도 보이는 첫 줄로 (쪽 넘김과 같음)
        bool os = g_syncing; g_syncing = true;
        long c = TopChar(g_dst);
        RECT fr; SendMessageW(g_dst, EM_GETRECT, 0, (LPARAM)&fr);
        POINTL p = {}; SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&p, c);
        if (p.y < fr.top) {  // 글 끝에서 첫 줄이 잘려 있으면 온전한 다음 줄로 (커서를 보이려고 글이 되돌아가지 않게)
            long n = (long)SendMessageW(g_dst, EM_LINEINDEX, (WPARAM)(SendMessageW(g_dst, EM_GETFIRSTVISIBLELINE, 0, 0) + 1), 0);
            if (n > c) c = n;
        }
        SendMessageW(g_dst, EM_SETSEL, c, c);
        g_syncing = os;
    }
}
static void ScrTick() {
    double now = ScrNow(), dt = now - g_scr.last;
    g_scr.last = now;
    if (dt < 0) dt = 0;
    if (dt > 100) dt = 100;  // 잠깐 멈칫한 만큼 한꺼번에 뛰지 않게
    if (!g_reading || g_text.empty() || g_busy) { AutoStop(nullptr); return; }
    if (g_rpWnd) { if (g_scr.ready) ScrHide(); ScrNote(); return; }     // 찾기·바꾸기 창: 찾은 곳이 보이게 걷고 쉼
    if (IsIconic(g_hwnd) || !IsWindowEnabled(g_hwnd)) return;           // 최소화·확인 창: 쉼
    if (ScrMoved()) {  // 손으로 옮겼거나 모양이 바뀜: 걷어서 바로 보이게 하고, 잠잠해지면 거기서 이어 감
        ScrHide();
        ScrNote();
        g_scr.changed = now;
        g_scr.lineMs = 0;
        return;
    }
    if (g_scr.paused) return;
    if (g_scr.changed > 0) { if (now - g_scr.changed < 250) return; g_scr.changed = 0; }
    if (g_scr.smooth) {
        if (!g_scr.ready) { ScrBegin(); return; }
        if (g_scr.d > 0) {
            int before = (int)g_scr.pos;
            int lineH = MulDiv(EditLineTwips(g_dst, g_readFont), g_dpi, 1440);
            if (lineH < 4) lineH = g_scr.d;
            g_scr.pos += dt * lineH / g_scrMs;
            if (g_scr.pos >= g_scr.d) { if (before != g_scr.d) { double keep = g_scr.pos; g_scr.pos = g_scr.d; ScrDraw(); g_scr.pos = keep; } if (!ScrStep() && !g_scr.smooth) return; before = -1; }
            if ((int)g_scr.pos != before) ScrDraw();
        }
        if (g_scr.d > 0) { g_scr.endAt = 0; return; }
    } else {
        g_scr.lineMs += dt;
        if (g_scr.lineMs < g_scrMs) return;
        g_scr.lineMs = 0;
        TocHoverSet(-1);
        int d = ScrLine();
        ScrNote();
        if (d > 0) { g_scr.endAt = 0; return; }
    }
    // 더 올라가지 않음: 글 끝이면 멈춤. 큰 글을 막 열어 줄 나눔이 덜 끝난 때일 수도 있어 조금 기다려 봄
    if (g_scr.endAt <= 0) g_scr.endAt = now;
    if (ScrAtEnd() || now - g_scr.endAt > 3000) { AutoStop(L"글 끝에 닿아 자동 스크롤을 멈췄습니다."); return; }
    if (g_scr.smooth) { double e = g_scr.endAt; ScrStep(); if (g_scr.d <= 0) g_scr.endAt = e; }
}
static wstring ScrMsg() {
    return L"자동 스크롤: 한 줄에 " + ScrSecText(g_scrMs) + L"초   잠시 멈춤: 클릭·Space   빠르기: ↑·↓   멈춤: 같은 단추 또는 Esc";
}
static void ScrPause() {
    g_scr.paused = !g_scr.paused;
    AutoAwake(!g_scr.paused);
    g_scr.last = ScrNow();
    SetStatus(g_scr.paused ? wstring(L"자동 스크롤을 잠시 멈췄습니다.   계속: 클릭·Space   끝내기: Esc") : ScrMsg());
}
static void ScrSpeed(int dir) {
    int k = 0;
    while (k + 1 < kScrN && kScrMs[k] < g_scrMs) ++k;
    k -= dir;
    if (k < 0 || k >= kScrN) return;
    g_scrMs = kScrMs[k];
    IniSet(L"autoline", g_scrMs);
    SetStatus(ScrMsg());
}
static void ScrStart(int ms) {
    if (!g_reading || g_text.empty()) { SetStatus(L"자동 스크롤은 글을 연 뒤 읽기 모드에서 쓸 수 있습니다."); return; }
    if (g_readEdit) SetReadEdit(false);
    AutoStop(nullptr);  // 둘 가운데 하나만
    g_scr = ScrState();
    g_scrMs = ms;
    IniSet(L"autoline", ms);
    TocHoverSet(-1);
    SetFocus(g_dst);
    SetStatus(ScrMsg());
    for (HWND b : {g_btnScroll, g_btnScrSet}) InvalidateRect(b, nullptr, FALSE);
    if (g_fullscreen) InvalidateRect(g_hwnd, &g_rcDstHead, FALSE);
    AutoAwake(true);
    ScrNote();
    g_scr.last = ScrNow();
    SetTimer(g_hwnd, TIMER_AUTO, 10, nullptr);
}
static void AutoTick() {
    if (g_scrMs > 0) { ScrTick(); return; }
    if (!g_reading || g_text.empty() || g_busy) { AutoStop(nullptr); return; }
    if (IsIconic(g_hwnd) || !IsWindowEnabled(g_hwnd) || g_rpWnd) return;  // 최소화했거나 다른 창(정보·확인·찾기 창 등)을 띄운 동안은 쉼
    long before = TopChar(g_dst);
    TocHoverSet(-1);  // 목차 줄 밑줄이 넘긴 쪽에 남지 않게
    PageFlip(1);
    if (TopChar(g_dst) == before) AutoStop(L"글 끝에 닿아 자동 넘김을 멈췄습니다.");
}
static const int kAutoSecs[] = {5, 8, 10, 15, 20, 30, 45, 60};
static void ShowAutoMenu(HWND anchor) {
    HideTip();
    if (g_autoSec > 0) { AutoStop(L"자동 넘김을 멈췄습니다."); return; }  // 넘기는 중이면 한 번 눌러 바로 멈춤
    int last = IniGet(L"autosec", 15);
    std::vector<int> secs(kAutoSecs, kAutoSecs + sizeof(kAutoSecs) / sizeof(*kAutoSecs));
    if (g_adv.autoExtra > 0 && std::find(secs.begin(), secs.end(), g_adv.autoExtra) == secs.end()) {  // 고급 설정의 간격을 차례에 맞춰 더함
        secs.push_back(g_adv.autoExtra);
        std::sort(secs.begin(), secs.end());
    }
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"다음 쪽으로 넘기는 간격");
    for (size_t k = 0; k < secs.size(); ++k) {
        wstring t = L"   " + std::to_wstring(secs[k]) + L"초마다";
        AppendMenuW(m, MF_STRING | (secs[k] == last ? MF_CHECKED : 0), ID_AUTO_BASE + (UINT)k, t.c_str());
    }
    RECT r; GetWindowRect(anchor, &r);
    int cmd = TrackBtnMenu(m, anchor, TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom);
    DestroyMenu(m);
    if (cmd >= ID_AUTO_BASE && cmd < ID_AUTO_BASE + (int)secs.size()) AutoStart(secs[cmd - ID_AUTO_BASE]);
    else SetFocus(g_dst);
}
// 자동 스크롤 단추: 마지막에 쓴 빠르기로 바로 시작, 켜져 있으면 끝
static int ScrLastMs() {
    int ms = IniGet(L"autoline", 2000);
    return std::find(kScrMs, kScrMs + kScrN, ms) != kScrMs + kScrN ? ms : 2000;
}
static void ScrToggle() {
    HideTip();
    if (g_scrMs > 0) { AutoStop(L"자동 스크롤을 멈췄습니다."); SetFocus(g_dst); }
    else ScrStart(ScrLastMs());
}
// 옆의 ▾: 빠르기 고르기. 스크롤 중이면 멈추지 않고 빠르기만 바꾸고, 꺼져 있으면 그 빠르기로 시작
static void ShowScrMenu(HWND anchor, HWND btn) {
    HideTip();
    int last = ScrLastMs();
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"자동 스크롤 빠르기");
    for (int k = 0; k < kScrN; ++k) {
        wstring t = L"   한 줄에 " + ScrSecText(kScrMs[k]) + L"초";
        AppendMenuW(m, MF_STRING | (kScrMs[k] == last ? MF_CHECKED : 0), ID_SCR_BASE + (UINT)k, t.c_str());
    }
    RECT r; GetWindowRect(anchor, &r);
    int cmd = TrackBtnMenu(m, btn, TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom);
    DestroyMenu(m);
    if (cmd >= ID_SCR_BASE && cmd < ID_SCR_BASE + kScrN) {
        int ms = kScrMs[cmd - ID_SCR_BASE];
        if (g_scrMs <= 0) { ScrStart(ms); return; }
        g_scrMs = ms;
        IniSet(L"autoline", ms);
        if (g_scr.paused) ScrPause();
        SetStatus(ScrMsg());
    }
    SetFocus(g_dst);
}

static void CreateUI() {
    g_btnAbout = MkBtn(ID_ABOUT, L"정보");
    g_btnFold = MkBtn(ID_FOLD, L"옵션 접기");
    g_btnReset = MkBtn(ID_RESET, L"옵션 초기화");
    g_btnSet = MkBtn(ID_SETTINGS, L"설정");
    g_btnOpen = MkBtn(ID_OPEN, L"열기");
    g_btnRecent = MkBtn(ID_RECENT, L"");
    g_btnTheme = MkBtn(ID_THEME, L"");
    g_btnBatch = MkBtn(ID_BATCH, L"여러 파일 변환");
    g_btnSaveAs = MkBtn(ID_SAVEAS, L"다른 이름으로 저장");
    g_btnSave = MkBtn(ID_SAVE, L"저장");

    g_cbBlank = MkCombo(ID_BLANK, {L"자동 판단", L"빈 줄 = 문단 구분", L"빈 줄 1개는 무시"}, IniGet(L"blank", 0));
    g_cbJoin = MkCombo(ID_JOIN, {L"자동으로 합치기", L"합치지 않음"}, IniGet(L"join", 0));
    g_cbSpace = MkCombo(ID_SPACE, {L"자동", L"항상 띄움", L"항상 붙임"}, IniGet(L"space", 0));

    g_cbSplit = MkCombo(ID_SPLIT, {L"문장마다 줄바꿈", L"긴 문단만 나누기", L"원문 문단 유지"},
                         SplitMap(IniGet(L"optver", 1) >= 2 ? IniGet(L"split", 1) : 1));  // ini에는 엔진 값 저장. 옵션판 2부터 기본: 문장마다 줄바꿈
    g_cbParaSep = MkCombo(ID_PARASEP, {L"빈 줄 넣기", L"줄바꿈만"}, IniGet(L"parasep", 0));
    g_cbScene = MkCombo(ID_SCENE, {L"빈 줄 하나 더", (g_adv.sceneMark + L" 넣기").c_str(), L"구분 안 함"}, IniGet(L"scene", 0));  // 표시 글자는 고급 설정

    g_cbIndent = MkCombo(ID_INDENT, {L"없음", L"공백 1칸", L"공백 2칸", L"전각 공백"}, IniGet(L"indent", 0));
    g_cbQuote = MkCombo(ID_QUOTE, {L"그대로", L"둥근 “ ” ‘ ’", L"곧은 \" '", L"낫표 「 」 『 』", L"꺾쇠 « » ‹ ›"}, IniGet(L"quote", 0));
    g_cbEll = MkCombo(ID_ELLIPSIS, {L"그대로", L"…", L"……", L"..."}, IniGet(L"ellipsis", 0));

    g_chkCollapse = MkCheck(ID_COLLAPSE, L"공백·문장부호 다듬기", IniGet(L"collapse", 1) != 0);
    g_chkJunk = MkCheck(ID_JUNK, L"쪽 번호·광고·HTML 제거", IniGet(L"junk", 0) != 0);
    g_chkHanja = MkCheck(ID_HANJA, L"괄호 한자 삭제", IniGet(L"hanja", 0) != 0);

    g_cbReadEnc = MkCombo(ID_READENC, {L"자동 판별", L"UTF-8", L"ANSI (CP949)", L"UTF-16", L"일본어 (Shift-JIS)", L"일본어 (EUC-JP)",
                                       L"중국어 간체 (GBK·GB18030)", L"중국어 번체 (Big5)", L"서유럽 (Windows-1252)", L"한글 조합형 (Johab)",
                                       L"키릴 (Windows-1251)", L"러시아어 (KOI8-R)", L"중·동유럽 (Windows-1250)", L"그리스어 (Windows-1253)",
                                       L"터키어 (Windows-1254)", L"히브리어 (Windows-1255)", L"아랍어 (Windows-1256)", L"발트어 (Windows-1257)",
                                       L"베트남어 (Windows-1258)", L"태국어 (Windows-874)"},
                          ReadEncIndexOf(IniGet(L"readenc2", IniGet(L"readenc", 0))));
    g_forceEnc = ReadEncForceOf(CbSel(g_cbReadEnc));
    g_cbEnc = MkCombo(ID_ENC, {L"원본과 같게", L"UTF-8 (BOM)", L"UTF-8", L"ANSI (CP949)", L"UTF-16"}, IniGet(L"enc", 0));
    g_cbTitle = MkCombo(ID_TITLE, {L"그대로", L"번호 통일 (제1화)", L"위아래 점선 넣기", L"번호 통일 + 위아래 점선", L"【 】로 감싸기", L"번호 통일 + 【 】"},
                        IniGet(L"title", 0));
    g_chkSync = MkCheck(ID_SYNC, L"클릭 연동", IniGet(L"sync", 1) != 0);
    g_chkRestore = MkCheck(ID_RESTORE, L"파괴된 문단 복구", false); // 매 실행 기본 OFF
    UpdateRestoreControls();
    g_chkChg = MkCheck(ID_CHG, L"바뀐 곳 표시", IniGet(L"chgmark", 0) != 0);
    g_btnPaste = MkBtn(ID_PASTE, L"붙여넣기");
    g_btnClear = MkBtn(ID_CLEAR, L"지우기");
    g_btnCopyAll = MkBtn(ID_COPYALL, L"결과 복사");
    g_btnReplace = MkBtn(ID_REPLACE, L"찾기·바꾸기");

    g_btnTidy = MkBtn(ID_MODE_TIDY, L"정리");
    g_btnRead = MkBtn(ID_READ, L"읽기");
    // 읽기 모드의 보기 설정
    g_cbVFont = Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_TABSTOP | WS_VSCROLL, ID_VFONT);
    {
        int sel = 0;
        for (size_t i = 0; i < g_fontNames.size(); ++i) {
            SendMessageW(g_cbVFont, CB_ADDSTRING, 0, (LPARAM)g_fontNames[i].c_str());
            if (g_fontNames[i] == g_vFont) sel = (int)i;
        }
        SendMessageW(g_cbVFont, CB_SETCURSEL, sel, 0);
    }
    SetWindowSubclass(g_cbVFont, ComboProc, 0, 0);
    g_cbVSize = Mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_TABSTOP | WS_VSCROLL, ID_VSIZE);
    SetWindowSubclass(g_cbVSize, ComboProc, 0, 0);
    {
        int sel = 2;
        for (int i = 0; i < (int)(sizeof(kSizes) / sizeof(*kSizes)); ++i) {
            SendMessageW(g_cbVSize, CB_ADDSTRING, 0, (LPARAM)std::to_wstring(kSizes[i]).c_str());
            if (kSizes[i] == g_vSize) sel = i;
        }
        SendMessageW(g_cbVSize, CB_SETCURSEL, sel, 0);
    }
    g_cbVColor = MkCombo(ID_VCOLOR, {L"기본 (테마 색)", L"아이보리", L"세피아", L"보호 녹색", L"종이 회색", L"연하늘",
                                     L"저녁 (앰버)", L"어두운 화면", L"전자잉크", L"사용자 지정"}, g_vColor);
    g_btnVFg = MkBtn(ID_VFG, L"");
    g_btnVBg = MkBtn(ID_VBG, L"");
    g_btnVBold = MkBtn(ID_VBOLD, L"굵게");
    g_btnVIndent = MkBtn(ID_VINDENT, L"들여쓰기");
    g_cbVLine = MkCombo(ID_VLINE, {L"좁게", L"보통", L"조금 넓게", L"넓게", L"아주 넓게"}, g_vLine);
    g_cbVMargin = MkCombo(ID_VMARGIN, {L"좁게", L"보통", L"넓게"}, g_vMargin);
    g_btnVReset = MkBtn(ID_VRESET, L"보기 초기화");
    g_btnToc = MkBtn(ID_RTOC, L"목차");
    g_btnFind = MkBtn(ID_RFIND, L"찾기");
    g_btnMark = MkBtn(ID_RMARK, L"책갈피");
    g_btnAuto = MkBtn(ID_RAUTO, L"자동 넘김");
    g_btnScroll = MkBtn(ID_RSCROLL, L"자동 스크롤");
    g_btnScrSet = MkBtn(ID_RSCRSET, L"");
    g_btnTts = MkBtn(ID_TTS, L"소리 내어 읽기");
    g_btnTtsSet = MkBtn(ID_TTSSET, L"");
    g_btnEdit = MkBtn(ID_REDIT, L"수정");
    g_btnFull = MkBtn(ID_RFULL, L"전체 화면");

    g_src = MkRich(ID_SRC);
    g_dst = MkRich(ID_DST);
    SetWindowSubclass(g_dst, DstProc, 0, 0);
    SendMessageW(g_dst, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_DROPFILES | ENM_SELCHANGE);
    ApplyEditLook(g_src);
    ApplyEditLook(g_dst);
    if (g_reading) { SendMessageW(g_dst, WM_SETFONT, (WPARAM)g_readFont, TRUE); ApplyEditLook(g_dst); SendMessageW(g_dst, EM_SETREADONLY, TRUE, 0); }
    EnableWindow(g_btnSave, FALSE);
    EnableWindow(g_btnSaveAs, FALSE);
    g_fold = IniGet(L"fold", 0) != 0;
    SetWindowTextW(g_btnFold, g_fold ? L"옵션 펼치기" : L"접기");
    SetWindowTextW(g_btnReset, L"초기화");
    SetWindowTextW(g_btnSet, L"설정");
    {   // 아이콘 단추·선택목록에 풍선 도움말 (마우스를 올리면 이름 표시)
        CreateTipWindow();
        AddTip(g_btnOpen, L"열기  ·  TXT, EPUB", L"Ctrl+O");
        AddTip(g_btnRecent, L"최근 파일");
        AddTip(g_btnBatch, L"여러 파일 정리 · 합치기", L"TXT, EPUB");
        AddTip(g_btnSave, L"저장", L"Ctrl+S");
        AddTip(g_btnSaveAs, L"다른 이름으로 저장", L"Ctrl+Shift+S");
        AddTip(g_btnTheme, L"화면 색", L"청회색 · 미색 · 어두운 색");
        AddTip(g_btnAbout, L"정보 · 사용법", L"F1");
        AddTip(g_btnReset, L"모든 옵션을 처음 상태로");
        AddTip(g_btnSet, L"고급 설정 파일 열기", L"고친 뒤 다시 켜면 적용");
        AddTip(g_btnFold, L"옵션 칸 접기 · 펼치기");
        AddTip(g_btnToc, L"목차");
        AddTip(g_btnFind, L"찾기 · 바꾸기", L"Ctrl+F");
        AddTip(g_btnMark, L"책갈피", L"추가 Ctrl+B");
        AddTip(g_btnAuto, L"자동 넘김", L"정한 시간마다 다음 쪽");
        AddTip(g_btnScroll, L"자동 스크롤", L"글이 천천히 위로");
        AddTip(g_btnScrSet, L"스크롤 빠르기");
        AddTip(g_btnTts, L"소리 내어 읽기", L"F5 · 읽는 중 문장을 클릭하면 거기부터");
        AddTip(g_btnTtsSet, L"낭독 방식 · 목소리 · 빠르기 · mp3 저장");
        AddTip(g_btnEdit, L"수정 모드", L"켜면 글을 고칠 수 있음 · 끝내기 Esc");
        AddTip(g_btnVIndent, L"문단 첫머리 들여쓰기", L"화면에만 · 글은 그대로");
        AddTip(g_chkChg, L"정리하며 바뀐 곳", L"원본: 지운 글자 · 결과: 바뀐 글자");
        AddTip(g_chkSync, L"클릭 연동", L"원본에서 누른 곳을 결과의 같은 곳에 보여 줌");
        AddTip(g_chkRestore,L"파괴된 문단 복구",L"문단 재구성 · 끊긴 줄 연결 · 문장마다 줄바꿈 (일반 정리 옵션은 적용하지 않음)");
        AddTip(g_btnFull, L"전체 화면", L"F11");
        FullTip();
        AddTip(g_cbVFont, L"글꼴");
        AddTip(g_cbVSize, L"글자 크기", L"Ctrl+휠");
        AddTip(g_btnVBold, L"굵게");
        AddTip(g_cbVColor, L"배색");
        AddTip(g_btnVFg, L"글자색 직접 고르기");
        AddTip(g_btnVBg, L"바탕색 직접 고르기");
        AddTip(g_cbVLine, L"줄 간격");
        AddTip(g_cbVMargin, L"여백");
        AddTip(g_btnVReset, L"보기 설정 초기화");
    }
}

static void Layout() {
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int W = rc.right, H = rc.bottom;
    int toolH = g_fullscreen ? 0 : S(46), statusH = g_fullscreen ? 0 : S(26);  // 전체 화면: 도구줄·상태줄 없음
    int rowH = S(29), titleH = S(25), padT = S(1), padB = S(5);  // 상자 제목 줄 24 + 선 1
    int blockH = titleH + rowH * 3;  // 그룹 한 줄 높이
    int ch = S(26);                  // 선택목록·입력 칸 높이
    int cbH = ch;                    // 선택목록의 실제 높이 (배율에 따라 1~2px 다를 수 있어 재서 가운데 맞춤)
    { RECT r; if (GetWindowRect(g_cbBlank, &r) && r.bottom - r.top > S(10)) cbH = r.bottom - r.top; }
    HDWP dw = BeginDeferWindowPos(48);
    auto put = [&](HWND h, int x, int y, int w, int hh, bool show = true) {
        dw = DeferWindowPos(dw, h, nullptr, x, y, w, hh, SWP_NOZORDER | SWP_NOACTIVATE | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    };
    auto setText = [](HWND h, const wchar_t* t) { if (WinText(h) != t) SetWindowTextW(h, t); };

    // 도구줄: [아이콘 야문 클린리더] [정리|읽기]  파일 이름 ...  [열기▾][여러 파일] | [다른 이름으로 저장][저장] | [☾][ⓘ]
    g_rcTool = {0, 0, W, toolH};
    if (g_fullscreen) {
        for (HWND hb : {g_btnSave, g_btnSaveAs, g_btnAbout, g_btnBatch, g_btnOpen, g_btnRecent, g_btnTheme, g_btnTidy, g_btnRead}) put(hb, 0, 0, 0, 0, false);
        g_rcModeSeg = {0, 0, 0, 0};
    } else {
        int bx = W - S(8), bh = S(30), by = (toolH - bh) / 2;
        // 오른쪽부터 배치. gap: 이 단추 왼쪽 간격 (묶음 사이는 조금 더 넓게)
        struct TB { HWND h; int gap; };
        std::vector<TB> order = {{g_btnAbout, S(5)}, {g_btnTheme, S(12)}, {g_btnSave, S(5)}, {g_btnSaveAs, S(12)}};
        if (g_reading) { order.push_back({g_btnTtsSet, 0}); order.push_back({g_btnTts, S(12)}); }  // 읽기 모드: [소리 내어 읽기][▾] ([여러 파일 변환] 자리)
        else { put(g_btnTtsSet, 0, 0, 0, 0, false); put(g_btnTts, 0, 0, 0, 0, false); }
        if (!g_reading) order.push_back({g_btnBatch, S(5)});
        order.push_back({g_btnRecent, 0});  // [열기]와 붙은 한 덩어리
        order.push_back({g_btnOpen, 0});
        if (g_reading) put(g_btnBatch, 0, 0, 0, 0, false);  // 읽기 모드에서는 여러 파일 변환 숨김
        for (const TB& t : order) {
            HFONT f = t.h == g_btnSave ? g_btnBold : g_btnFont;
            int w = MeasureW(f, WinText(t.h)) + S(16) + S(7) + S(22);  // 아이콘 + 간격 + 좌우 여백
            if (t.h == g_btnSave) w += S(10);
            if (t.h == g_btnTheme || t.h == g_btnAbout || t.h == g_btnSave || t.h == g_btnSaveAs || t.h == g_btnTts) w = S(32);  // 아이콘만
            if (t.h == g_btnRecent || t.h == g_btnTtsSet) w = S(22);
            if (t.h == g_btnOpen) w -= S(4);  // ▾와 붙여 한 덩어리로 보이게
            bx -= w;
            put(t.h, bx, by, w, bh);
            g_toolBtnLeft = bx;
            bx -= t.gap;
        }
        {   // [정리 | 읽기] 모드 전환: 프로그램 이름 옆. 창이 아주 좁을 때만 이름을 숨김
            int w1 = MeasureW(g_btnBold, L"정리") + S(14) + S(6) + S(24);
            int w2 = MeasureW(g_btnBold, L"읽기") + S(14) + S(6) + S(24);
            int segW = w1 + w2 + S(6), sh = S(32), sy = (toolH - sh) / 2;
            int sx = S(42) + MeasureW(g_titleFont, kAppName) + S(14);
            g_showTitle = true;
            if (g_toolBtnLeft - (sx + segW) < S(24)) { g_showTitle = false; sx = S(42); }
            g_rcModeSeg = {sx, sy, sx + segW, sy + sh};
            put(g_btnTidy, sx + S(3), sy + S(3), w1, sh - S(6));
            put(g_btnRead, sx + S(3) + w1, sy + S(3), w2, sh - S(6));
        }
    }

    // 옵션 패널: 도구줄과 같은 바탕에 그룹을 고르게 펼침. 창이 좁으면 다음 줄로 내려감 (읽기 모드에서는 숨김)
    const bool hideOpts = g_fold || g_reading || g_fullscreen;
    g_items.clear();
    g_cards.clear();
    int x0 = S(14), avail = W - S(14) - x0, sepGap = S(11);  // 상자 안쪽 여백 8 · 상자 사이 7
    int lwA = 0, cwA = 0, lwB = 0, cwB = 0, lwC = 0, cwC = 0, lwE = 0, cwE = 0, chkW1 = 0;
    auto combosW = [&](std::initializer_list<HWND> hs) {
        int mx = 0;
        for (HWND h : hs) {
            int cnt = (int)SendMessageW(h, CB_GETCOUNT, 0, 0);
            for (int i = 0; i < cnt; ++i) {
                wchar_t buf[128]; int n = (int)SendMessageW(h, CB_GETLBTEXT, i, (LPARAM)buf);
                mx = std::max(mx, MeasureW(g_uiFont, wstring(buf, n > 0 ? n : 0)));
            }
        }
        return mx + S(34);
    };
    auto labelsW = [&](std::initializer_list<const wchar_t*> ls) {
        int mx = 0;
        for (auto l : ls) mx = std::max(mx, MeasureW(g_uiFont, l));
        return mx + S(9);
    };
    auto checkW = [&](HWND h) { return MeasureW(g_uiFont, WinText(h)) + S(26); };
    // 펼친 목록은 늘 가장 긴 항목이 다 보이게 (닫힌 칸보다 좁아지지는 않음: Windows가 칸 폭을 최소로 씀)
    auto dropW = [&](HWND h) {  // 목록이 길어 스크롤 막대가 생기면 그 폭만큼 더
        int sb = SendMessageW(h, CB_GETCOUNT, 0, 0) > 8 ? GetSystemMetrics(SM_CXVSCROLL) : 0;
        SendMessageW(h, CB_SETDROPPEDWIDTH, combosW({h}) + S(4) + sb, 0);
    };
    static bool dropDone = false;  // 목록 항목은 바뀌지 않으므로 한 번만 잼 (창 크기를 바꿀 때 느려지지 않게)
    if (!dropDone) {
        for (HWND h : {g_cbBlank, g_cbJoin, g_cbSpace, g_cbSplit, g_cbScene, g_cbParaSep, g_cbIndent, g_cbQuote, g_cbEll, g_cbReadEnc, g_cbEnc, g_cbTitle,
                       g_cbVFont, g_cbVSize, g_cbVColor, g_cbVLine, g_cbVMargin}) dropW(h);
        dropDone = true;
    }
    lwA = labelsW({L"빈 줄", L"끊긴 줄", L"띄어쓰기"}); cwA = combosW({g_cbBlank, g_cbJoin, g_cbSpace});
    lwB = labelsW({L"나누기", L"장면 전환", L"문단 사이"}); cwB = combosW({g_cbSplit, g_cbScene, g_cbParaSep});
    lwC = labelsW({L"들여쓰기", L"따옴표", L"말줄임표"}); cwC = combosW({g_cbIndent, g_cbQuote, g_cbEll});
    chkW1 = std::max({checkW(g_chkCollapse), checkW(g_chkJunk), checkW(g_chkHanja)});
    lwE = labelsW({L"읽기", L"저장", L"제목"});
    cwE = combosW({g_cbReadEnc, g_cbEnc, g_cbTitle});  // 어떤 항목을 골라도 닫힌 칸에서 잘리지 않게
    int miniFold = MeasureW(g_smallFont, L"접기") + S(13) + S(4) + S(14);
    int miniReset = MeasureW(g_smallFont, L"초기화") + S(13) + S(4) + S(14);
    int miniSet = MeasureW(g_smallFont, L"설정") + S(13) + S(4) + S(14);
    // 파일 묶음 제목 줄: "파일" ··· [설정] [초기화] [접기]. 제목과 단추 사이를 넉넉히 두어 좁아 보이지 않게 (v2.6.0)
    int titleE = MeasureW(g_sectFont, L"파일") + S(20) + S(16) + miniSet + S(2) + miniReset + S(2) + miniFold;
    // 그룹의 기본 폭 (내용에 꼭 맞는 폭)
    int nat[5] = {lwA + cwA, lwB + cwB, lwC + cwC, chkW1,
                  std::max(lwE + cwE, titleE)};
    // 늘 한 줄: 남는 폭은 선택목록을 넓혀 고르게 채우고(너무 넓어지지는 않게), 모자라면 선택목록만 줄임 (메뉴 자리는 그대로)
    int rowOf[5] = {0, 0, 0, 0, 0}, rows = 1, extra[5] = {0, 0, 0, 0, 0}, gapAdd = 0;
    {
        int used = 0;
        for (int i = 0; i < 5; ++i) used += nat[i];
        used += 4 * (sepGap * 2 + 1);
        g_panelNeedW = x0 + used + S(14);  // 옵션이 한 줄에 다 들어가는 창 안쪽 폭 (창 최소 폭으로 씀)
        int spare = avail - used;
        if (spare > 0) {
            // 남는 폭 (v2.6.0): 다섯 묶음의 폭을 같게 맞춤 (좁은 묶음부터 채움). 선택목록 묶음은 목록이 넓어지고,
            // 체크 칸 묶음([다듬기])은 오른쪽에 여유가 생겨 좁고 빽빽해 보이지 않음. 원래 더 넓은 묶음은 그 폭 그대로.
            // 아주 넓은 화면에서는 묶음이 너무 넓어지지 않게 하고, 남는 폭은 묶음 사이로.
            int room = spare;
            for (int i = 0; i < 5; ++i) room += nat[i];  // 묶음들이 나눠 쓸 수 있는 폭
            int mx = 0;
            for (int i = 0; i < 5; ++i) mx = std::max(mx, nat[i]);
            int cap = std::max(mx + S(60), S(460));
            auto total = [&](int T) { int t = 0; for (int i = 0; i < 5; ++i) t += std::max(nat[i], T); return t; };
            int lo = 0, hi = cap;  // total(T) <= room 인 가장 큰 T
            while (lo < hi) { int mid = (lo + hi + 1) / 2; if (total(mid) <= room) lo = mid; else hi = mid - 1; }
            for (int i = 0; i < 5; ++i) extra[i] = std::max(0, lo - nat[i]);
            int left = room - total(lo);
            gapAdd = std::min(left / 4, S(48));  // 묶음 사이 4곳
        } else if (spare < 0) {  // 화면이 좁아 최소 폭보다 작을 때만: 선택목록을 조금씩 줄임 (끝은 …로)
            int need = -spare;
            int room[5] = {cwA - S(64), cwB - S(64), cwC - S(64), 0, std::max(cwE, nat[4] - lwE) - std::max(S(64), titleE - lwE)};  // 파일 묶음은 제목 줄([초기화][접기]) 폭은 남김
            int total = 0;
            for (int r : room) total += std::max(0, r);
            for (int i = 0; i < 5 && total > 0; ++i) extra[i] = -std::min(std::max(0, room[i]), (int)((long long)need * std::max(0, room[i]) / total + 1));
        }
    }
    int gx[5], mid[5] = {};  // mid: 앞 묶음과의 가운데
    {
        int x = x0;
        for (int i = 0; i < 5; ++i) {
            if (i > 0) {
                x += sepGap + gapAdd / 2;
                mid[i] = x;
                x += 1 + sepGap + (gapAdd - gapAdd / 2);
            }
            gx[i] = x;
            x += nat[i] + extra[i];
        }
    }
    if (!hideOpts)  // 상자: 바깥 끝은 아래 글 칸과 나란히, 상자 사이는 같은 간격
        for (int i = 0; i < 5; ++i)
            g_cards.push_back({{i ? mid[i] + S(3) + 1 : S(6), toolH + padT, i < 4 ? mid[i + 1] - S(3) : W - S(6), toolH + padT + blockH + S(4)}, titleH - 1});
    auto gyOf = [&](int i) { return toolH + padT + rowOf[i] * (blockH + S(6)); };
    auto title = [&](int i, const wchar_t* t) {
        int gy = gyOf(i);
        g_items.push_back({{gx[i], gy, gx[i] + nat[i] + extra[i], gy + titleH}, t, 0});
    };
    auto label = [&](int i, int row, const wchar_t* t, int lw) {
        int ry = gyOf(i) + titleH + row * rowH;
        g_items.push_back({{gx[i], ry, gx[i] + lw, ry + rowH}, t, 1});
    };
    auto ctrl = [&](int i, HWND h, int row, int cx, int w, bool combo) {
        int y = gyOf(i) + titleH + row * rowH + (rowH - (combo ? cbH : ch)) / 2;
        put(h, cx, y, w, combo ? S(280) : ch, !hideOpts);
    };
    {   // 줄 합치기
        int cw = cwA + extra[0];
        title(0, L"줄 합치기");
        label(0, 0, L"빈 줄", lwA); ctrl(0, g_cbBlank, 0, gx[0] + lwA, cw, true);
        label(0, 1, L"끊긴 줄", lwA); ctrl(0, g_cbJoin, 1, gx[0] + lwA, cw, true);
        label(0, 2, L"띄어쓰기", lwA); ctrl(0, g_cbSpace, 2, gx[0] + lwA, cw, true);
    }
    {   // 문단: 나누기 / 장면 전환 / 문단 사이 (다른 묶음처럼 세 목록의 폭을 같게)
        int cw = cwB + extra[1];
        title(1, L"문단");
        label(1, 0, L"나누기", lwB); ctrl(1, g_cbSplit, 0, gx[1] + lwB, cw, true);
        label(1, 1, L"장면 전환", lwB); ctrl(1, g_cbScene, 1, gx[1] + lwB, cw, true);
        label(1, 2, L"문단 사이", lwB); ctrl(1, g_cbParaSep, 2, gx[1] + lwB, cw, true);
    }
    {   // 모양
        int cw = cwC + extra[2];
        title(2, L"모양");
        label(2, 0, L"들여쓰기", lwC); ctrl(2, g_cbIndent, 0, gx[2] + lwC, cw, true);
        label(2, 1, L"따옴표", lwC); ctrl(2, g_cbQuote, 1, gx[2] + lwC, cw, true);
        label(2, 2, L"말줄임표", lwC); ctrl(2, g_cbEll, 2, gx[2] + lwC, cw, true);
    }
    {   // 다듬기: 체크 칸은 글자 폭 그대로 (넓혀도 의미 없음)
        title(3, L"다듬기");
        ctrl(3, g_chkCollapse, 0, gx[3], chkW1, false);
        ctrl(3, g_chkJunk, 1, gx[3], chkW1, false);
        ctrl(3, g_chkHanja, 2, gx[3], chkW1, false);
    }
    {   // 파일 (제목 줄 오른쪽에 [설정] [초기화] [접기])
        int cw = std::max(cwE, nat[4] - lwE) + extra[4];
        title(4, L"파일");
        label(4, 0, L"읽기", lwE); ctrl(4, g_cbReadEnc, 0, gx[4] + lwE, cw, true);
        label(4, 1, L"저장", lwE); ctrl(4, g_cbEnc, 1, gx[4] + lwE, cw, true);
        label(4, 2, L"제목", lwE); ctrl(4, g_cbTitle, 2, gx[4] + lwE, cw, true);  // 회차 제목 (v2.5.8)
        int right = gx[4] + lwE + cw, my = gyOf(4) + (titleH - S(22)) / 2;
        if (!g_reading && !g_fullscreen && !g_fold) {
            setText(g_btnFold, L"접기");
            put(g_btnFold, right - miniFold, my, miniFold, S(22));
            put(g_btnReset, right - miniFold - S(2) - miniReset, my, miniReset, S(22));
            put(g_btnSet, right - miniFold - S(2) - miniReset - S(2) - miniSet, my, miniSet, S(22));
        }
    }
    int panelH = 0;
    if (!hideOpts) panelH = padT + rows * blockH + (rows - 1) * S(6) + padB;
    else if (g_fold && !g_reading && !g_fullscreen) {  // 접힌 상태: 얇은 줄에 [옵션 펼치기]만
        panelH = S(32);
        setText(g_btnFold, L"옵션 펼치기");
        int fw = MeasureW(g_smallFont, L"옵션 펼치기") + S(13) + S(4) + S(16);
        put(g_btnFold, x0 - S(4), toolH + (panelH - S(24)) / 2 - S(2), fw, S(24));
        put(g_btnReset, 0, 0, 0, 0, false);
        put(g_btnSet, 0, 0, 0, 0, false);
    }
    if (g_reading || g_fullscreen) for (HWND hb : {g_btnFold, g_btnReset, g_btnSet}) put(hb, 0, 0, 0, 0, false);

    // 읽기 모드: 보기 설정 줄 하나에 읽기 도구까지 (글 칸 머리 줄을 따로 두지 않음)
    // [목차 찾기 책갈피] | 글꼴 [글꼴][크기][B] | [배색][글자색][바탕색] | 줄 간격 [ ] 여백 [ ] [↺] ........ [전체 화면]
    // 전체 화면에서는 이 줄이 숨고, 읽기 도구는 글 칸 머리에 둠
    g_readItems.clear();
    {
        HWND vc[] = {g_cbVFont, g_cbVSize, g_btnVBold, g_cbVColor, g_btnVFg, g_btnVBg, g_cbVLine, g_cbVMargin, g_btnVReset};
        static int fontW = 0;  // 닫힌 글꼴 칸은 좁게 (펼친 목록은 전체 이름). 한 번만 잼
        if (!fontW) fontW = std::min(combosW({g_cbVFont}), S(150));
        auto labW = [&](const wchar_t* t) { return MeasureW(g_uiFont, t) + S(8); };  // 이름표 글 + 간격
        const int sqW = S(30);             // 아이콘 단추 폭
        const int toolGap = S(2);          // 읽기 도구 단추 사이
        const int arrowW = S(16);          // 자동 스크롤 옆 ▾
        const int sepW = S(10) + 1 + S(10);  // 묶음 사이 (구분선 양옆 같은 간격)
        int sizeW = combosW({g_cbVSize}), colorW = combosW({g_cbVColor}) + S(10), lineW = combosW({g_cbVLine}), marginW = combosW({g_cbVMargin});
        // 보기 설정 줄이 한 줄에 들어가는 폭 (정리 모드에서도 미리 재 둠: 읽기로 바꿨을 때 두 줄이 되지 않게)
        const int fontMin = std::min(fontW, S(100));  // 창이 좁으면 글꼴 칸만 이만큼까지 줄임
        g_viewNeedW = S(12) + sqW * 6 + arrowW + toolGap * 5 + sepW + labW(L"글꼴") + fontMin + S(6) + sizeW + S(6) + sqW + S(4) + sqW + sepW + colorW + S(6) + sqW + S(4) + sqW +
                      sepW + labW(L"줄 간격") + lineW + S(14) + labW(L"여백") + marginW + S(8) + sqW + S(16) + sqW + S(10);
        if (!g_reading || g_fullscreen) {
            for (HWND hv : vc) put(hv, 0, 0, 0, 0, false);
            put(g_btnVIndent, 0, 0, 0, 0, false);
        } else {
            int rx = S(12), rowR = S(40), ry0 = toolH;
            int cy = ry0 + (rowR - cbH) / 2;  // 단추도 선택목록과 같은 높이
            auto label = [&](const wchar_t* t) {
                int lw = labW(t);
                g_readItems.push_back({{rx, cy, rx + lw, cy + cbH}, t, 1});
                rx += lw;
            };
            auto item = [&](HWND hv, int w, bool combo, int gapAfter) {
                put(hv, rx, cy, w, combo ? S(300) : cbH, true);
                rx += w + gapAfter;
            };
            int cardL = S(6);  // 묶음마다 상자 하나 (바깥 끝은 글 칸과 나란히)
            auto cardTo = [&](int right) { g_cards.push_back({{cardL, ry0 + S(1), right, ry0 + rowR - S(1)}, 0}); };
            auto sep = [&]() {
                rx += S(10);
                cardTo(rx - S(3));
                rx += 1;
                cardL = rx + S(3);
                rx += S(10);
            };
            item(g_btnToc, sqW, false, toolGap);
            item(g_btnFind, sqW, false, toolGap);
            item(g_btnMark, sqW, false, toolGap);
            item(g_btnAuto, sqW, false, toolGap);
            item(g_btnScroll, sqW, false, 0);
            item(g_btnScrSet, arrowW, false, toolGap);
            item(g_btnEdit, sqW, false, 0);
            sep();
            label(L"글꼴");
            item(g_cbVFont, std::max(fontMin, std::min(fontW, fontMin + W - g_viewNeedW)), true, S(6));
            item(g_cbVSize, sizeW, true, S(6));
            item(g_btnVBold, sqW, false, S(4));
            item(g_btnVIndent, sqW, false, 0);
            sep();
            item(g_cbVColor, colorW, true, S(6));
            item(g_btnVFg, sqW, false, S(4));
            item(g_btnVBg, sqW, false, 0);
            sep();
            label(L"줄 간격");
            item(g_cbVLine, lineW, true, S(14));
            label(L"여백");
            item(g_cbVMargin, marginW, true, S(8));
            item(g_btnVReset, sqW, false, 0);
            cardTo(rx + S(7));
            put(g_btnFull, W - S(10) - sqW, cy, sqW, cbH, true);  // 전체 화면: 오른쪽 끝
            cardL = W - S(14) - sqW;
            cardTo(W - S(6));
            panelH = rowR;
        }
    }
    g_rcPanel = {0, toolH, W, toolH + panelH};

    // 텍스트 칸: 둘레·칸 사이 여백을 좁게 (종이 두 장)
    int m = S(6), gap = S(6), headH = S(32);
    int top = toolH + panelH + (g_fullscreen ? 0 : m), bottom = H - statusH - m;
    int half = (W - m * 2 - gap) / 2;
    int bh = S(26), by = top + (headH - bh) / 2;
    auto headBtnW = [&](HWND hb) { return MeasureW(g_uiFont, WinText(hb)) + S(14) + S(5) + S(16); };  // 아이콘 + 글
    int edBottomInset = S(4);  // 둥근 아래 모서리가 보이게 편집 칸을 조금 올림 (그 틈은 칸 바탕색으로 칠함)
    g_rcSrcHead = {m, top, m + half, top + headH};
    g_rcDstHead = {m + half + gap, top, W - m, top + headH};
    if (g_reading && !g_fullscreen) {  // 읽기 모드: 결과 창을 왼쪽 끝까지 넓히고, 칸 머리 없이 종이만 (읽기 도구는 보기 설정 줄에)
        g_rcSrcHead = {0, 0, 0, 0};
        g_rcDstHead = {m, top, W - m, top};  // 높이 0: 둥근 종이의 위 끝
        for (HWND hh : {g_btnPaste, g_btnClear, g_chkSync, g_chkRestore, g_chkChg, g_btnCopyAll, g_btnReplace}) put(hh, 0, 0, 0, 0, false);
        put(g_src, 0, 0, 0, 0, false);
        int topInset = S(4);  // 둥근 위 모서리가 보이게 (아래 모서리와 같게)
        put(g_dst, m + 1, top + topInset, W - m * 2 - 2, bottom - top - topInset - 1 - edBottomInset);
    } else if (g_reading) {  // 전체 화면: 보기 설정 줄이 없으므로 칸 머리에 읽기 도구
        g_rcSrcHead = {0, 0, 0, 0};
        g_rcDstHead = {m, top, W - m, top + headH};
        int rx = g_rcDstHead.left + S(12) + MeasureW(g_cardFont, L"읽기") + S(10);
        for (HWND hb : {g_btnToc, g_btnFind, g_btnMark, g_btnAuto, g_btnScroll, g_btnScrSet, g_btnTts, g_btnTtsSet, g_btnEdit, g_btnFull}) {  // 목차 · 찾기 · 책갈피 · 자동 넘김 · 자동 스크롤(▾) · 수정 · 전체 화면 (아이콘만)
            int bw = hb == g_btnScrSet || hb == g_btnTtsSet ? S(16) : S(30);
            put(hb, rx, by, bw, bh);
            rx += bw + (hb == g_btnScroll || hb == g_btnTts ? 0 : S(2));
        }
        g_dstMetaLeft = rx + S(8);
        for (HWND hh : {g_btnPaste, g_btnClear, g_chkSync, g_chkRestore, g_chkChg, g_btnCopyAll, g_btnReplace}) put(hh, 0, 0, 0, 0, false);
        put(g_src, 0, 0, 0, 0, false);
        put(g_dst, m + 1, top + headH, W - m * 2 - 2, bottom - top - headH - 1 - edBottomInset);
    } else {
        for (HWND hb : {g_btnToc, g_btnFind, g_btnMark, g_btnAuto, g_btnScroll, g_btnScrSet, g_btnEdit, g_btnFull}) put(hb, 0, 0, 0, 0, false);
        int cx = g_rcSrcHead.left + S(12) + MeasureW(g_cardFont, L"원본") + S(10);
        int w1 = headBtnW(g_btnPaste), w2 = headBtnW(g_btnClear);
        put(g_btnPaste, cx, by, w1, bh); cx += w1 + S(2);
        put(g_btnClear, cx, by, w2, bh); cx += w2 + S(10);
        {   // 복구 조작을 먼저 확보하고, 원본 정보는 남는 폭에 표시
            int avail=g_rcSrcHead.right-S(10)-cx;
            int syncFull=MeasureW(g_uiFont,L"클릭 연동")+S(26);
            int restoreFull=MeasureW(g_uiFont,L"파괴된 문단 복구")+S(26);
            int restoreShort=MeasureW(g_uiFont,L"문단 복구")+S(26);
            int sw=syncFull,rw=restoreFull;
            if(avail<sw+rw+S(12))rw=restoreShort;
            if(avail<sw+rw+S(12))sw=S(22);
            if(avail<sw+rw+S(12))rw=S(22);
            setText(g_chkSync,sw==syncFull?L"클릭 연동":L"");
            setText(g_chkRestore,rw==restoreFull?L"파괴된 문단 복구":rw==restoreShort?L"문단 복구":L"");
            put(g_chkSync,cx,top+(headH-S(22))/2,sw,S(22));cx+=sw+S(5);
            put(g_chkRestore,cx,top+(headH-S(22))/2,rw,S(22));cx+=rw+S(5);
            g_srcMetaLeft=cx+S(8);
        }
        int dx = g_rcDstHead.left + S(12) + MeasureW(g_cardFont, L"정리 결과") + S(10);
        int w3 = headBtnW(g_btnCopyAll), w4 = headBtnW(g_btnReplace);
        put(g_btnCopyAll, dx, by, w3, bh);
        put(g_btnReplace, dx + w3 + S(2), by, w4, bh);
        {   // [바뀐 곳 표시]: 결과 칸 머리. 칸 머리 오른쪽 정보 글(문단 수 등)이 잘리게 되면 이름을 숨기고 네모 칸만 둠 (이름은 풍선 도움말)
            int cx2 = dx + w3 + S(2) + w4 + S(10);
            const wstring metaD = g_metaDst.empty() ? wstring(L"직접 고친 내용도 그대로 저장됩니다") : g_metaDst;
            int metaW = MeasureW(g_smallFont, metaD) + S(8);
            int full = MeasureW(g_uiFont, L"바뀐 곳 표시") + S(26), box = S(22);
            bool roomy = cx2 + full + S(8) + metaW <= g_rcDstHead.right - S(12);
            setText(g_chkChg, roomy ? L"바뀐 곳 표시" : L"");
            int cw = roomy ? full : box;
            put(g_chkChg, cx2, top + (headH - S(22)) / 2, cw, S(22));
            g_dstMetaLeft = cx2 + cw + S(8);
        }
        put(g_src, m + 1, top + headH, half - 2, bottom - top - headH - 1 - edBottomInset);
        put(g_dst, m + half + gap + 1, top + headH, W - m - (m + half + gap) - 2, bottom - top - headH - 1 - edBottomInset);
    }
    g_rcStatus = {0, H - statusH, W, H};
    g_rcHeader = g_rcTool;
    EndDeferWindowPos(dw);

    for (HWND e : {g_src, g_dst}) {
        RECT r; GetClientRect(e, &r);
        int ml = S(12), mr = S(10), mt = S(8);
        if (g_reading && e == g_dst) {  // 읽기 모드 여백: 좁게 / 보통 / 넓게
            int ew = r.right - r.left;
            if (g_vMargin == 1) ml = mr = std::max(S(18), ew * 3 / 100), mt = S(12);       // 보통: 양옆 약 3%
            else if (g_vMargin == 2) ml = mr = std::max(S(24), ew * 6 / 100), mt = S(16);  // 넓게: 양옆 약 6%
        }
        r.left += ml; r.right -= mr; r.top += mt;
        RECT old; SendMessageW(e, EM_GETRECT, 0, (LPARAM)&old);
        if (r.right > r.left && r.bottom > r.top) SendMessageW(e, EM_SETRECT, 0, (LPARAM)&r);
        if (memcmp(&old, &r, sizeof(r)) != 0) InvalidateRect(e, nullptr, TRUE);  // 여백이 바뀌면 칸 전체를 다시 그림 (예전 글자 자국 방지)
    }
}

static void RoundPathSel(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r, bool tl, bool tr, bool br, bool bl);
static void DrawToolIcon(Graphics& g, int id, REAL ox, REAL oy, REAL u, COLORREF c, COLORREF bg);
static COLORREF Tint(int k) {  // 묶음 이름 앞 아이콘 색: 파랑 · 초록 · 보라 · 주황 · 청록 · 황토(폴더). 어두운 색에서는 밝게
    static const COLORREF t[] = {RGB(63, 116, 216), RGB(46, 154, 107), RGB(122, 90, 200), RGB(199, 122, 30), RGB(42, 143, 163), RGB(185, 138, 18)};
    COLORREF c = t[k];
    if (!g_dark) return c;
    auto up = [](int v) { return v + (255 - v) * 35 / 100; };
    return RGB(up(GetRValue(c)), up(GetGValue(c)), up(GetBValue(c)));
}
static void DrawGroupIcon(Graphics& g, int k, REAL ox, REAL oy, REAL u) {  // 옵션 묶음: 줄 합치기 · 문단 · 모양 · 다듬기 · 파일
    COLORREF c = Tint(k);
    if (k == 4) { DrawToolIcon(g, ID_OPEN, ox, oy, u, c, col::cardHead[4]); return; }
    Pen pen(GC(c), 1.6f * u);
    pen.SetLineJoin(LineJoinRound); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
    auto P = [&](REAL x, REAL y) { return PointF(ox + x * u, oy + y * u); };
    auto L = [&](REAL a, REAL b, REAL x, REAL y) { g.DrawLine(&pen, P(a, b), P(x, y)); };
    if (k == 0) {  // 끊긴 줄을 이음
        L(1.5f, 3, 14.5f, 3); L(1.5f, 8, 6.5f, 8); L(1.5f, 13, 14.5f, 13);
        PointF a[] = {P(14.5f, 5.5f), P(14.5f, 8), P(9.8f, 8)}; g.DrawLines(&pen, a, 3);
        PointF h[] = {P(11.6f, 6.2f), P(9.8f, 8), P(11.6f, 9.8f)}; g.DrawLines(&pen, h, 3);
    } else if (k == 1) {  // 문단 두 개
        L(1.5f, 2.5f, 14.5f, 2.5f); L(1.5f, 5.7f, 10, 5.7f); L(1.5f, 10.5f, 14.5f, 10.5f); L(1.5f, 13.7f, 10, 13.7f);
    } else if (k == 2) {  // 글자 모양
        PointF a[] = {P(2.5f, 13.5f), P(7.2f, 2.5f), P(8.8f, 2.5f), P(13.5f, 13.5f)}; g.DrawLines(&pen, a, 4);
        L(4.7f, 9.3f, 11.3f, 9.3f);
    } else {  // 빗자루
        L(10.2f, 1.5f, 8.2f, 7.2f);
        PointF a[] = {P(4.8f, 7.2f), P(11.2f, 7.2f), P(12.8f, 14), P(2.8f, 14)}; g.DrawPolygon(&pen, a, 4);
        L(6.2f, 14, 6.8f, 11); L(9.6f, 14, 9.2f, 11);
    }
}
static void Paint(HDC hdc) {
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int W = rc.right, H = rc.bottom;
    HDC dc = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W > 0 ? W : 1, H > 0 ? H : 1);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);

    // 머리(도구줄 + 옵션 패널 / 보기 설정 줄)는 한 바탕, 그 아래 글 칸 둘레는 옅은 회색
    FillRect2(dc, rc, col::head);
    int headBottom = g_rcPanel.bottom;
    {
        RECT body = {0, headBottom, W, g_rcStatus.top};
        FillRect2(dc, body, col::body);
    }
    for (auto& c : g_cards) {  // 옵션 묶음 · 보기 설정 상자
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        FillRound(g, c.rc, S(6), c.strip ? col::cardHead[std::min<size_t>(&c - g_cards.data(), 4)] : col::card, col::panelLine);
        if (!c.strip) continue;
        g.SetClip(Rect(c.rc.left, c.rc.top + c.strip, c.rc.right - c.rc.left, c.rc.bottom - c.rc.top - c.strip));  // 제목 줄 아래만 상자색
        FillRound(g, c.rc, S(6), col::card, col::panelLine);
        g.Flush();
        RECT l = {c.rc.left + 1, c.rc.top + c.strip, c.rc.right - 1, c.rc.top + c.strip + 1};
        FillRect2(dc, l, col::panelLine);
    }

    // 글 칸: 둥근 종이 (머리 + 편집 칸 + 아래 둥근 모서리)
    auto paneFrame = [&](const RECT& head, HWND ed, COLORREF edBg, COLORREF headBg) {
        RECT er; GetWindowRect(ed, &er);
        MapWindowPoints(nullptr, g_hwnd, (POINT*)&er, 2);
        RECT frame = {head.left, head.top, head.right, er.bottom + 1 + S(4)};
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        const bool hasHead = head.bottom > head.top;  // 읽기 모드에서는 칸 머리 없는 종이
        FillRound(g, frame, S(6), hasHead ? headBg : edBg, col::panelLine);
        if (!hasHead) return;
        g.SetClip(Rect(frame.left, head.bottom - 1, frame.right - frame.left, frame.bottom - head.bottom + 1));  // 칸 머리 아래만 종이색
        FillRound(g, frame, S(6), edBg, col::panelLine);
        g.Flush();
        RECT hl = {head.left + 1, head.bottom - 1, head.right - 1, head.bottom};
        FillRect2(dc, hl, col::panelLine);
    };
    COLORREF dstBg = col::editBg;
    if (g_reading) { COLORREF fg; ViewColors(fg, dstBg); }
    if (!g_reading) paneFrame(g_rcSrcHead, g_src, col::editBg, col::headSrc);
    paneFrame(g_rcDstHead, g_dst, dstBg, g_reading ? col::paneHead : col::headDst);
    FillRect2(dc, g_rcStatus, col::status);

    // 상태줄 칩 위치 계산 (오른쪽 정렬)
    g_chipRc.clear();
    g_chipIdx.clear();
    {
        int cx = W - S(12), ch = S(19), cy = g_rcStatus.top + (g_rcStatus.bottom - g_rcStatus.top - ch) / 2 + 1;
        int limit = W / 2;
        for (int i = (int)g_chips.size() - 1; i >= 0; --i) {
            int w = MeasureW(g_smallFont, g_chips[i]) + S(16);
            if (cx - w < limit) break;
            g_chipRc.insert(g_chipRc.begin(), RECT{cx - w, cy, cx, cy + ch});
            g_chipIdx.insert(g_chipIdx.begin(), i);
            cx -= w + S(5);
        }
    }
    if (g_fullscreen || g_reading) { g_chipRc.clear(); g_chipIdx.clear(); }  // 정리 결과 칩은 정리 모드에서만
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        for (auto& r : g_chipRc) FillRound(g, r, S(9), col::chipBg);
    }

    // 도구줄
    if (!g_fullscreen) {
    HICON ico = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, S(24), S(24), 0);
    if (ico) { DrawIconEx(dc, S(12), (g_rcTool.bottom - S(24)) / 2, ico, S(24), S(24), 0, nullptr, DI_NORMAL); DestroyIcon(ico); }
    if (g_showTitle) {
        RECT tr = {S(42), 0, S(42) + S(200), g_rcTool.bottom};
        DrawTxt(dc, kAppName, tr, g_titleFont, col::text);
    }
    {   // 모드 전환 묶음 바탕
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        FillRound(g, g_rcModeSeg, S(8), col::segBg, col::segLine);
    }
    RECT fr = {g_rcModeSeg.right + S(14), 0, g_toolBtnLeft - S(12), g_rcTool.bottom};
    if (g_path.empty()) {  // 안내 글은 다 들어갈 때만 (잘린 글자가 남지 않게)
        const wchar_t* hint = g_text.empty() ? L"파일을 끌어다 놓거나 [열기]" : L"붙여넣은 글";
        if (MeasureW(g_uiFont, hint) <= fr.right - fr.left)
            DrawTxt(dc, hint, fr, g_uiFont, col::faint, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else if (fr.right - fr.left > S(48)) {  // 파일 이름 + 그 아래 폴더 위치
        int mid = g_rcTool.bottom / 2;
        RECT r1 = {fr.left, mid - S(18), fr.right, mid + S(1)}, r2 = {fr.left, mid + S(1), fr.right, mid + S(17)};
        wstring name = FileName(g_path), dir = g_path.substr(0, g_path.size() - name.size());
        if (!g_mergeFiles.empty()) name += L"  (" + std::to_wstring(g_mergeFiles.size()) + L"개 파일 합침)";
        DrawTxt(dc, name, r1, g_uiFont, col::text, DT_LEFT | DT_BOTTOM | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        DrawTxt(dc, dir, r2, g_smallFont, col::faint, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_PATH_ELLIPSIS | DT_NOPREFIX);
    }
    }  // !g_fullscreen

    // 옵션 글자
    if (g_reading) {
        for (auto& it : g_readItems) DrawTxt(dc, it.text, it.rc, g_uiFont, col::label);  // 이름표 (누르는 단추와 구별되게 글자로)
    } else if (!g_fold && !g_fullscreen) {
        int gi = 0;
        for (auto& it : g_items) {
            if (it.kind == 0) {
                {
                    Graphics g(dc);
                    g.SetSmoothingMode(SmoothingModeAntiAlias);
                    int iw = S(14);
                    DrawGroupIcon(g, gi++, (REAL)it.rc.left, (REAL)(it.rc.top + (it.rc.bottom - 1 - it.rc.top - iw) / 2), (REAL)iw / 16.0f);
                }
                RECT tr = {it.rc.left + S(20), it.rc.top, it.rc.right, it.rc.bottom - 1};
                DrawTxt(dc, it.text, tr, g_sectFont, col::text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            else DrawTxt(dc, it.text, it.rc, g_uiFont, it.kind == 1 ? col::label : col::faint);
        }
    }

    // 칸 머리
    auto head = [&](const RECT& r, const wchar_t* title, const wstring& meta, int metaLeft) {
        RECT t = {r.left + S(12), r.top, r.right - S(12), r.bottom};
        DrawTxt(dc, title, t, g_cardFont, col::text);
        RECT mr = {std::max<int>(metaLeft, t.left), r.top, t.right, r.bottom};
        DrawTxt(dc, meta, mr, g_smallFont, col::faint, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    };
    // 읽기 모드 안내·파일 크기·읽은 %: 전체 화면은 칸 머리에, 아니면 상태줄 오른쪽에 옅게
    wstring readMeta;
    if (g_reading) {
        if (g_ttsDl >= 0 && g_fullscreen) readMeta = L"AI 음성 내려받는 중 " + std::to_wstring(g_ttsDl) + L"%";
        else if (g_ttsSv >= 0 && g_fullscreen) readMeta = L"음성 파일 저장 중 " + std::to_wstring(g_ttsSv) + L"%";
        else if (g_ttsOn) readMeta = L"문장 클릭: 거기부터   ·   Space: 잠시 멈춤/계속   ·   ←·→: 앞·뒤 문장   ·   Esc: 읽기 끝";
        else if (g_scrMs > 0) readMeta = L"클릭·Space: 잠시 멈춤/계속   ·   Esc: 자동 스크롤 끝";
        else readMeta = L"클릭·Space: 쪽 넘김   ·   Esc: " + wstring(g_fullscreen ? L"전체 화면 끝" : L"정리 모드");
        if (!g_sizeText.empty()) readMeta += L"   ·   " + g_sizeText;  // 파일 크기 (읽은 %는 맨 오른쪽)
        if (g_readPct >= 0) readMeta += L"   ·   " + std::to_wstring(g_readPct) + L"%";
    }
    if (g_reading) {
        if (g_fullscreen) head(g_rcDstHead, L"읽기", readMeta, g_dstMetaLeft);
    } else {
        head(g_rcSrcHead, L"원본", g_metaSrc, g_srcMetaLeft);
        head(g_rcDstHead, L"정리 결과", g_metaDst.empty() ? wstring(L"직접 고친 내용도 그대로 저장됩니다") : g_metaDst, g_dstMetaLeft);
    }

    // 상태줄
    int msgRight = g_chipRc.empty() ? W - S(14) : g_chipRc.front().left - S(10);
    if (g_reading && !g_fullscreen) {  // 오른쪽: 읽기 안내·크기·% (정리 결과 칩은 정리 모드에서만)
        int mw = MeasureW(g_smallFont, readMeta);
        RECT mr = {std::max<int>(W / 2, W - S(14) - mw), g_rcStatus.top, W - S(14), g_rcStatus.bottom};
        DrawTxt(dc, readMeta, mr, g_smallFont, col::faint, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        msgRight = mr.left - S(16);
    }
    RECT st = {S(14), g_rcStatus.top, msgRight, g_rcStatus.bottom};
    DrawTxt(dc, g_statusMsg, st, g_statusOk ? g_sectFont : g_smallFont, g_statusOk ? col::okText : col::sub);
    for (size_t k = 0; k < g_chipRc.size(); ++k)
        DrawTxt(dc, g_chips[g_chipIdx[k]], g_chipRc[k], g_smallFont, col::chipText, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    BitBlt(hdc, 0, 0, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
}

// 모서리를 골라서 둥글게: tl, tr, br, bl
static void RoundPathSel(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r, bool tl, bool tr, bool br, bool bl) {
    REAL d = r * 2;
    if (tl) p.AddArc(x, y, d, d, 180, 90); else p.AddLine(x, y, x, y);
    if (tr) p.AddArc(x + w - d, y, d, d, 270, 90); else p.AddLine(x + w, y, x + w, y);
    if (br) p.AddArc(x + w - d, y + h - d, d, d, 0, 90); else p.AddLine(x + w, y + h, x + w, y + h);
    if (bl) p.AddArc(x, y + h - d, d, d, 90, 90); else p.AddLine(x, y + h, x, y + h);
    p.CloseFigure();
}
// 도구줄 아이콘 (16x16 기준 좌표를 box에 맞춰 그림)
static void DrawToolIcon(Graphics& g, int id, REAL ox, REAL oy, REAL u, COLORREF c, COLORREF bg) {
    Pen pen(GC(c), 1.6f * u);
    pen.SetLineJoin(LineJoinRound);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    SolidBrush bgb(GC(bg)), fg(GC(c));
    auto P = [&](REAL x, REAL y) { return PointF(ox + x * u, oy + y * u); };
    // 읽기 도구: 윤곽은 다른 아이콘과 같은 색, 한 군데만 묶음 아이콘 색(테마에 맞춘 Tint)으로. 켜진 단추(강조색)는 한 가지 색
    auto tip = [&](int k) { return c == col::tbIcon ? Tint(k) : c; };
    auto wash = [&](int k) { COLORREF t = tip(k); return Color(g_dark ? 90 : 70, GetRValue(t), GetGValue(t), GetBValue(t)); };  // 안쪽을 옅게 채움
    switch (id) {
    case ID_OPEN: {  // 폴더
        PointF pts[] = {P(1.5f, 4), P(6, 4), P(7.5f, 5.5f), P(14.5f, 5.5f), P(14.5f, 13), P(1.5f, 13)};
        g.DrawPolygon(&pen, pts, 6);
        break;
    }
    case ID_BATCH: {  // 겹친 문서
        g.DrawRectangle(&pen, ox + 5.5f * u, oy + 1.5f * u, 8.5f * u, 10 * u);
        g.FillRectangle(&bgb, ox + 2 * u, oy + 4.5f * u, 8.5f * u, 10 * u);
        g.DrawRectangle(&pen, ox + 2 * u, oy + 4.5f * u, 8.5f * u, 10 * u);
        break;
    }
    case ID_FOLD: {  // 접기 ▲ / 펼치기 ▼
        if (!g_fold) { PointF pts[] = {P(3, 10.5f), P(8, 5.5f), P(13, 10.5f)}; g.DrawLines(&pen, pts, 3); }
        else { PointF pts[] = {P(3, 5.5f), P(8, 10.5f), P(13, 5.5f)}; g.DrawLines(&pen, pts, 3); }
        break;
    }
    case ID_SETTINGS: {  // 톱니바퀴 (고급 설정)
        const REAL cx = 8, cy = 8;
        for (int k = 0; k < 8; ++k) {  // 톱니 8개
            REAL a = (REAL)(k * 3.14159265 / 4);
            REAL c = (REAL)cos(a), sn = (REAL)sin(a);
            g.DrawLine(&pen, P(cx + c * 4.6f, cy + sn * 4.6f), P(cx + c * 6.6f, cy + sn * 6.6f));
        }
        g.DrawEllipse(&pen, ox + 3.6f * u, oy + 3.6f * u, 8.8f * u, 8.8f * u);
        g.DrawEllipse(&pen, ox + 6.2f * u, oy + 6.2f * u, 3.6f * u, 3.6f * u);
        break;
    }
    case ID_RESET: case ID_VRESET: {  // 되돌리기 화살표
        g.DrawArc(&pen, ox + 2.5f * u, oy + 2.5f * u, 11 * u, 11 * u, 40, 290);
        PointF pts[] = {P(9.8f, 1.8f), P(12.9f, 3.6f), P(11.2f, 6.8f)};
        g.DrawLines(&pen, pts, 3);
        break;
    }
    case ID_RECENT: {  // ▾
        PointF pts[] = {P(4.5f, 6.5f), P(8, 10), P(11.5f, 6.5f)};
        g.DrawLines(&pen, pts, 3);
        break;
    }
    case ID_THEME: {  // 초승달
        g.FillEllipse(&fg, ox + 2 * u, oy + 2 * u, 12 * u, 12 * u);
        g.FillEllipse(&bgb, ox + 5.6f * u, oy + 0.2f * u, 10.5f * u, 10.5f * u);
        break;
    }
    case ID_ABOUT: {  // (i)
        g.DrawEllipse(&pen, ox + 1.5f * u, oy + 1.5f * u, 13 * u, 13 * u);
        g.FillEllipse(&fg, ox + 7.05f * u, oy + 4.1f * u, 1.9f * u, 1.9f * u);
        g.DrawLine(&pen, P(8, 7.6f), P(8, 11.6f));
        break;
    }
    case ID_PASTE: {  // 클립보드
        GraphicsPath p; RoundPath(p, ox + 3 * u, oy + 2.8f * u, 10 * u, 11.7f * u, 1.4f * u); g.DrawPath(&pen, &p);
        g.FillRectangle(&bgb, ox + 5.5f * u, oy + 1.2f * u, 5 * u, 3.2f * u);
        g.DrawRectangle(&pen, ox + 5.5f * u, oy + 1.2f * u, 5 * u, 3.2f * u);
        break;
    }
    case ID_CLEAR: {  // 휴지통
        g.DrawLine(&pen, P(2.5f, 4), P(13.5f, 4));
        PointF lid[] = {P(6, 4), P(6, 2.2f), P(10, 2.2f), P(10, 4)}; g.DrawLines(&pen, lid, 4);
        PointF cup[] = {P(4, 4), P(4.8f, 14), P(11.2f, 14), P(12, 4)}; g.DrawLines(&pen, cup, 4);
        break;
    }
    case ID_COPYALL: {  // 겹친 네모
        GraphicsPath p1; RoundPath(p1, ox + 5.5f * u, oy + 5.5f * u, 8.5f * u, 8.5f * u, 1.3f * u); g.DrawPath(&pen, &p1);
        PointF bk[] = {P(10.5f, 5.5f), P(10.5f, 2), P(2, 2), P(2, 10.5f), P(5.5f, 10.5f)}; g.DrawLines(&pen, bk, 5);
        break;
    }
    case ID_REPLACE: case ID_RFIND: {  // 돋보기
        if (id == ID_RFIND) { SolidBrush in(wash(4)); g.FillEllipse(&in, ox + 2 * u, oy + 2 * u, 8.5f * u, 8.5f * u); }
        g.DrawEllipse(&pen, ox + 2 * u, oy + 2 * u, 8.5f * u, 8.5f * u);
        g.DrawLine(&pen, P(9.6f, 9.6f), P(14, 14));
        break;
    }
    case ID_RTOC: {  // 목록
        SolidBrush dot(GC(tip(0)));
        for (int i = 0; i < 3; ++i) {
            REAL y = 3.5f + i * 4.5f;
            g.FillEllipse(&dot, ox + 1.1f * u, oy + (y - 1.1f) * u, 2.2f * u, 2.2f * u);
            g.DrawLine(&pen, P(5.5f, y), P(14.5f, y));
        }
        break;
    }
    case ID_REDIT: {  // 연필
        PointF pc[] = {P(10.6f, 2.2f), P(13.8f, 5.4f), P(5.6f, 13.6f), P(2.2f, 13.8f), P(2.4f, 10.4f)};
        SolidBrush in(wash(3)); g.FillPolygon(&in, pc, 5);
        g.DrawPolygon(&pen, pc, 5);
        g.DrawLine(&pen, P(9, 3.8f), P(12.2f, 7));
        break;
    }
    case ID_RMARK: {  // 책갈피
        PointF bm[] = {P(4, 1.8f), P(12, 1.8f), P(12, 14.2f), P(8, 11), P(4, 14.2f)};
        SolidBrush in(wash(2)); g.FillPolygon(&in, bm, 5);
        g.DrawPolygon(&pen, bm, 5);
        break;
    }
    case ID_RAUTO: {  // 자동 넘김: 꺼져 있으면 쪽 + 재생 삼각형, 켜져 있으면 쪽 + 멈춤 두 줄
        GraphicsPath pg; RoundPath(pg, ox + 1.6f * u, oy + 1.6f * u, 8.6f * u, 12.8f * u, 1.2f * u); g.DrawPath(&pen, &pg);
        g.DrawLine(&pen, P(4, 5.5f), P(7.8f, 5.5f));
        g.DrawLine(&pen, P(4, 8.5f), P(6.8f, 8.5f));
        if (g_autoSec > 0) {
            g.FillRectangle(&fg, ox + 11.2f * u, oy + 7 * u, 1.6f * u, 6.6f * u);
            g.FillRectangle(&fg, ox + 13.8f * u, oy + 7 * u, 1.6f * u, 6.6f * u);
        } else {
            PointF tri[] = {P(11.2f, 6.6f), P(15.4f, 10.3f), P(11.2f, 14)};
            SolidBrush play(GC(tip(1))); g.FillPolygon(&play, tri, 3);
        }
        break;
    }
    case ID_RSCROLL: {  // 자동 스크롤: 글 줄 + 위쪽 화살표 (켜져 있으면 글 줄 + 멈춤 두 줄)
        g.DrawLine(&pen, P(1.5f, 3), P(8, 3));
        g.DrawLine(&pen, P(1.5f, 6.4f), P(6.5f, 6.4f));
        g.DrawLine(&pen, P(1.5f, 9.8f), P(8, 9.8f));
        g.DrawLine(&pen, P(1.5f, 13.2f), P(6.5f, 13.2f));
        if (g_scrMs > 0) {
            g.FillRectangle(&fg, ox + 10.4f * u, oy + 4 * u, 1.9f * u, 8.2f * u);
            g.FillRectangle(&fg, ox + 13.4f * u, oy + 4 * u, 1.9f * u, 8.2f * u);
        } else {
            Pen up(GC(tip(0)), 1.8f * u);
            up.SetLineJoin(LineJoinRound); up.SetStartCap(LineCapRound); up.SetEndCap(LineCapRound);
            PointF head[] = {P(9.8f, 5.6f), P(12.4f, 2.8f), P(15, 5.6f)};
            g.DrawLine(&up, P(12.4f, 3.2f), P(12.4f, 13.2f));
            g.DrawLines(&up, head, 3);
        }
        break;
    }
    case ID_TTS: {  // 스피커: 꺼짐 = 소리 물결, 읽는 중 = 멈춤 두 줄, 잠시 멈춤 = 재생 삼각형, 내려받는 중 = 아래쪽 막대
        PointF sp[] = {P(1.5f, 5.8f), P(4, 5.8f), P(7.6f, 2.6f), P(7.6f, 13.4f), P(4, 10.2f), P(1.5f, 10.2f)};
        const int job = g_ttsDl >= 0 ? g_ttsDl : g_ttsSv;  // 내려받는 중 · 음성 파일 저장 중
        if (job >= 0) for (auto& q : sp) q.Y -= 1.6f * u;
        g.DrawPolygon(&pen, sp, 6);
        if (job >= 0) {
            SolidBrush back(GC(col::border));
            g.FillRectangle(&back, ox + 1 * u, oy + 14 * u, 14 * u, 2 * u);
            SolidBrush bar(GC(col::accent));
            g.FillRectangle(&bar, ox + 1 * u, oy + 14 * u, 14 * u * job / 100, 2 * u);
        } else if (g_ttsOn == 1 || g_ttsOn == 3) {
            g.FillRectangle(&fg, ox + 10.2f * u, oy + 4 * u, 1.9f * u, 8 * u);
            g.FillRectangle(&fg, ox + 13.4f * u, oy + 4 * u, 1.9f * u, 8 * u);
        } else if (g_ttsOn == 2) {
            PointF tri[] = {P(10.4f, 4), P(15.4f, 8), P(10.4f, 12)};
            g.FillPolygon(&fg, tri, 3);
        } else {
            Pen wv(GC(tip(4)), 1.5f * u); wv.SetStartCap(LineCapRound); wv.SetEndCap(LineCapRound);
            g.DrawArc(&wv, ox + 6.6f * u, oy + 5.2f * u, 5.6f * u, 5.6f * u, -50, 100);
            g.DrawArc(&wv, ox + 4.6f * u, oy + 2.4f * u, 11 * u, 11.2f * u, -50, 100);
        }
        break;
    }
    case ID_RSCRSET: case ID_TTSSET: {  // ▾ (작게)
        PointF pts[] = {P(5, 6.8f), P(8, 9.8f), P(11, 6.8f)};
        g.DrawLines(&pen, pts, 3);
        break;
    }
    case ID_VINDENT: {  // 들여쓰기: 첫 줄만 안으로 들어간 문단
        g.DrawLine(&pen, P(6.5f, 3), P(14.5f, 3));
        g.DrawLine(&pen, P(1.5f, 6.5f), P(14.5f, 6.5f));
        g.DrawLine(&pen, P(1.5f, 10), P(14.5f, 10));
        g.DrawLine(&pen, P(1.5f, 13.5f), P(10, 13.5f));
        PointF ar[] = {P(1.5f, 1.4f), P(3.9f, 3), P(1.5f, 4.6f)};
        g.FillPolygon(&fg, ar, 3);
        break;
    }
    case ID_RFULL: {  // 네 귀퉁이
        PointF a1[] = {P(2, 6), P(2, 2), P(6, 2)}, a2[] = {P(10, 2), P(14, 2), P(14, 6)}, a3[] = {P(14, 10), P(14, 14), P(10, 14)}, a4[] = {P(6, 14), P(2, 14), P(2, 10)};
        if (g_fullscreen) {  // 끝내기: 안쪽으로 모인 귀퉁이
            PointF b1[] = {P(2, 6), P(6, 6), P(6, 2)}, b2[] = {P(10, 2), P(10, 6), P(14, 6)}, b3[] = {P(14, 10), P(10, 10), P(10, 14)}, b4[] = {P(6, 14), P(6, 10), P(2, 10)};
            g.DrawLines(&pen, b1, 3); g.DrawLines(&pen, b2, 3); g.DrawLines(&pen, b3, 3); g.DrawLines(&pen, b4, 3);
        } else { g.DrawLines(&pen, a1, 3); g.DrawLines(&pen, a2, 3); g.DrawLines(&pen, a3, 3); g.DrawLines(&pen, a4, 3); }
        break;
    }
    case ID_SAVE: {  // 디스켓
        GraphicsPath path;
        RoundPath(path, ox + 2 * u, oy + 2 * u, 12 * u, 12 * u, 1.6f * u);
        g.DrawPath(&pen, &path);
        g.DrawRectangle(&pen, ox + 5 * u, oy + 2 * u, 5.5f * u, 3.8f * u);
        g.DrawRectangle(&pen, ox + 4.5f * u, oy + 9 * u, 7 * u, 5 * u);
        break;
    }
    case ID_SAVEAS: {  // 겹친 디스켓 두 장 (뒤 장은 오른쪽 위)
        GraphicsPath back;
        RoundPath(back, ox + 5.5f * u, oy + 0.8f * u, 9.7f * u, 9.7f * u, 1.4f * u);
        g.DrawPath(&pen, &back);
        GraphicsPath front;
        RoundPath(front, ox + 0.8f * u, oy + 5.5f * u, 9.7f * u, 9.7f * u, 1.4f * u);
        g.FillPath(&bgb, &front);
        g.DrawPath(&pen, &front);
        g.DrawRectangle(&pen, ox + 3.3f * u, oy + 5.5f * u, 4.4f * u, 2.8f * u);
        g.DrawRectangle(&pen, ox + 3 * u, oy + 11 * u, 5.2f * u, 4.2f * u);
        break;
    }
    case ID_VBG: {  // 바탕색: 페인트 통
        PointF bucket[] = {P(2, 7.5f), P(7, 2.5f), P(12, 7.5f), P(7, 12.5f)};
        g.DrawPolygon(&pen, bucket, 4);
        g.DrawLine(&pen, P(4.5f, 5), P(9.5f, 10));
        g.FillEllipse(&fg, ox + 12.2f * u, oy + 9.5f * u, 2.8f * u, 3.6f * u);
        break;
    }
    }
}

// 체크 표시
static void DrawCheckMark(Graphics& g, const RECT& b, COLORREF c) {
    Pen pen(GC(c), (REAL)S(2));
    pen.SetLineJoin(LineJoinRound);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    REAL w = (REAL)(b.right - b.left);
    PointF pts[3] = {PointF(b.left + w * 0.24f, b.top + w * 0.52f), PointF(b.left + w * 0.43f, b.top + w * 0.70f),
                     PointF(b.left + w * 0.77f, b.top + w * 0.32f)};
    g.DrawLines(&pen, pts, 3);
}

static void DrawButton(const DRAWITEMSTRUCT* d) {
    HWND h = d->hwndItem;
    RECT rc = d->rcItem;
    int w = rc.right - rc.left, hh = rc.bottom - rc.top;
    HDC dc = CreateCompatibleDC(d->hDC);
    HBITMAP bmp = CreateCompatibleBitmap(d->hDC, w, hh);
    HGDIOBJ ob = SelectObject(dc, bmp);
    RECT r = {0, 0, w, hh};
    int id = (int)d->CtlID;
    bool inPanel = (id >= ID_RP_FIND && id < ID_REPLACE);  // 찾기·바꾸기 창, 목록 창 (옅은 바탕)
    const bool ttsBtn = id == ID_TTS || id == ID_TTSSET;  // 도구줄에서는 테두리 있는 단추, 전체 화면에서는 읽기 도구와 같은 모양
    bool headBtn = (ttsBtn && g_fullscreen) || id == ID_RTOC || id == ID_RFIND || id == ID_RMARK || id == ID_RAUTO || id == ID_RSCROLL || id == ID_RSCRSET || id == ID_REDIT || id == ID_RFULL;
    bool headGhost = (ttsBtn && g_fullscreen) || id == ID_PASTE || id == ID_CLEAR || id == ID_COPYALL || id == ID_REPLACE || id == ID_RTOC || id == ID_RFIND || id == ID_RMARK || id == ID_RAUTO || id == ID_RSCROLL || id == ID_RSCRSET || id == ID_REDIT || id == ID_RFULL;
    bool mini = id == ID_FOLD || id == ID_RESET || id == ID_SETTINGS || id == ID_VRESET;  // 옵션·보기 줄의 작은 글자 단추
    bool topBar = (ttsBtn && !g_fullscreen) || id == ID_OPEN || id == ID_RECENT || id == ID_BATCH || id == ID_SAVEAS || id == ID_SAVE || id == ID_THEME || id == ID_ABOUT;  // 도구줄: 테두리 있는 단추
    // 단추가 놓인 자리의 바탕색
    COLORREF bg = topBar || id == ID_MODE_TIDY || id == ID_READ ? col::head
                : id == ID_FOLD || id == ID_RESET || id == ID_SETTINGS ? (g_fold ? col::head : col::cardHead[4])
                : id == ID_COLLAPSE || id == ID_JUNK || id == ID_HANJA || id == ID_VFG || id == ID_VBG || id == ID_VBOLD || id == ID_VINDENT || id == ID_VRESET ? col::card
                : headBtn ? (g_fullscreen ? col::paneHead : col::card)
                : id == ID_PASTE || id == ID_CLEAR || id == ID_SYNC || id == ID_RESTORE ? col::headSrc
                : id == ID_COPYALL || id == ID_REPLACE || id == ID_CHG ? col::headDst
                : inPanel ? col::panel : col::win;
    FillRect2(dc, r, bg);
    bool hover = (GetWindowLongPtrW(h, GWLP_USERDATA) & 1) != 0;
    bool down = (d->itemState & ODS_SELECTED) != 0;
    bool disabled = (d->itemState & ODS_DISABLED) != 0;
    wstring text = WinText(h);
    if (IsCheck(id)) {
        bool on = Checked(h);
        int bs = S(15);
        RECT box = {S(1), (hh - bs) / 2, S(1) + bs, (hh - bs) / 2 + bs};
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            if (on) {
                FillRound(g, box, S(3), disabled ? col::accentDis : hover ? col::accentHover : col::accent);
                DrawCheckMark(g, box, disabled ? col::accentDisText : col::onAccent);
            } else {
                FillRound(g, box, S(3), col::field, hover && !disabled ? col::accent : col::boxBorder);
            }
        }
        RECT tr = {box.right + S(7), 0, w, hh};
        DrawTxt(dc, text, tr, g_uiFont, disabled ? col::faint : col::text);
    } else if (id == ID_READ || id == ID_MODE_TIDY) {  // [정리 | 읽기] 묶음의 한 칸
        bool active = (id == ID_READ) == g_reading;
        FillRect2(dc, r, col::segBg);
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        if (active) FillRound(g, r, S(6), col::segActive, col::segActiveEdge);
        else if (hover) FillRound(g, r, S(6), col::segHover);
        COLORREF ic = Tint(id == ID_MODE_TIDY ? 0 : 4);
        COLORREF tc = active ? col::segActiveText : hover ? col::text : col::sub;
        HFONT f = active ? g_btnBold : g_btnFont;
        REAL u = (REAL)g_dpi / 96.0f;
        int tw = MeasureW(f, text), iw = S(14), gap = S(6);
        int x0 = (w - (iw + gap + tw)) / 2;
        REAL ox = (REAL)x0, oy = (REAL)(hh - iw) / 2;
        Pen pen(GC(ic), 1.5f * u);
        pen.SetLineJoin(LineJoinRound); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
        if (id == ID_MODE_TIDY) {  // 정리: 고른 줄
            g.DrawLine(&pen, PointF(ox + 1 * u, oy + 3 * u), PointF(ox + 13 * u, oy + 3 * u));
            g.DrawLine(&pen, PointF(ox + 1 * u, oy + 7 * u), PointF(ox + 13 * u, oy + 7 * u));
            g.DrawLine(&pen, PointF(ox + 1 * u, oy + 11 * u), PointF(ox + 8.5f * u, oy + 11 * u));
        } else {                   // 읽기: 펼친 책
            PointF lp[4] = {PointF(ox + 7 * u, oy + 3.5f * u), PointF(ox + 4 * u, oy + 2 * u), PointF(ox + 0.8f * u, oy + 2.5f * u), PointF(ox + 0.8f * u, oy + 11.5f * u)};
            g.DrawLines(&pen, lp, 4);
            PointF lb[3] = {PointF(ox + 0.8f * u, oy + 11.5f * u), PointF(ox + 4 * u, oy + 11 * u), PointF(ox + 7 * u, oy + 12.5f * u)};
            g.DrawLines(&pen, lb, 3);
            PointF rp[4] = {PointF(ox + 7 * u, oy + 3.5f * u), PointF(ox + 10 * u, oy + 2 * u), PointF(ox + 13.2f * u, oy + 2.5f * u), PointF(ox + 13.2f * u, oy + 11.5f * u)};
            g.DrawLines(&pen, rp, 4);
            PointF rb[3] = {PointF(ox + 13.2f * u, oy + 11.5f * u), PointF(ox + 10 * u, oy + 11 * u), PointF(ox + 7 * u, oy + 12.5f * u)};
            g.DrawLines(&pen, rb, 3);
            g.DrawLine(&pen, PointF(ox + 7 * u, oy + 3.5f * u), PointF(ox + 7 * u, oy + 12.5f * u));
        }
        g.Flush();
        HDC gdc = g.GetHDC();
        RECT tr = {x0 + iw + gap, 0, w, hh};
        DrawTxt(gdc, text, tr, f, tc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        g.ReleaseHDC(gdc);
    } else if (id == ID_VFG || id == ID_VBG) {  // 글자색("가") / 바탕색(페인트 통) 아이콘 + 아래에 지금 색 막대
        COLORREF fg, bgc;
        ViewColors(fg, bgc);
        COLORREF fill = down ? col::tbDown : hover ? col::tbHover : col::field;
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            FillRound(g, r, S(5), fill, hover ? col::hoverBorder : col::border);
            RECT bar = {S(7), hh - S(8), w - S(7), hh - S(4)};
            FillRound(g, bar, S(1), id == ID_VFG ? fg : bgc, col::swatchEdge);
            if (id == ID_VBG) {
                int iw = S(13);
                DrawToolIcon(g, ID_VBG, (REAL)(w - iw) / 2, (REAL)(hh - S(8) - iw) / 2 + S(1), (REAL)iw / 16.0f, col::tbIcon, fill);
            }
        }
        if (id == ID_VFG) {
            RECT tr = {0, 0, w, hh - S(7)};
            DrawTxt(dc, L"가", tr, g_btnBold, col::text, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    } else if (id == ID_VBOLD) {  // 굵게: 켜지면 모드 전환 단추처럼 강조
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            if (g_vBold) FillRound(g, r, S(5), col::segActive, col::accent);
            else FillRound(g, r, S(5), down ? col::tbDown : hover ? col::tbHover : col::field, hover ? col::hoverBorder : col::border);
        }
        DrawTxt(dc, L"B", r, g_titleFont, g_vBold ? col::accent : col::text, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else if (id == ID_VINDENT) {  // 들여쓰기: 굵게와 같은 켜짐 표시
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        COLORREF fill = g_vIndent ? col::segActive : down ? col::tbDown : hover ? col::tbHover : col::field;
        if (g_vIndent) FillRound(g, r, S(5), fill, col::accent);
        else FillRound(g, r, S(5), fill, hover ? col::hoverBorder : col::border);
        int iw = S(15);
        DrawToolIcon(g, ID_VINDENT, (REAL)(w - iw) / 2, (REAL)(hh - iw) / 2, (REAL)iw / 16.0f, g_vIndent ? col::accent : col::tbIcon, fill);
    } else if (id == ID_OPEN || id == ID_BATCH || id == ID_ABOUT || id == ID_SAVEAS || id == ID_SAVE || id == ID_THEME || id == ID_RECENT || ttsBtn || mini || headGhost) {
        // 도구줄은 테두리 있는 단추([저장]만 색 채움), 칸 머리·작은 글자 단추는 테두리 없이 아이콘 + 글 (마우스를 올리면 옅은 바탕)
        bool primary = id == ID_SAVE && (!g_reading || g_savedFlash);  // 파란 강조는 정리 모드에서만 (읽기 모드는 다른 아이콘과 같게)
        bool iconOnly = ttsBtn || id == ID_THEME || id == ID_ABOUT || id == ID_RECENT || id == ID_SAVE || id == ID_SAVEAS || id == ID_VRESET ||
                        id == ID_RTOC || id == ID_RFIND || id == ID_RMARK || id == ID_RAUTO || id == ID_RSCROLL || id == ID_RSCRSET || id == ID_REDIT || id == ID_RFULL;
        bool L = id != ID_RECENT && id != ID_RSCRSET && id != ID_TTSSET, R = id != ID_OPEN && id != ID_RSCROLL && id != ID_TTS;  // [열기][▾], [자동 스크롤][▾]는 붙은 한 덩어리
        COLORREF fill, tc, ic;
        if (primary && g_savedFlash) {
            fill = col::savedFill;   // 저장 완료: 초록
            tc = ic = RGB(255, 255, 255);
        } else if (primary) {
            fill = disabled ? col::accentDis : down ? col::accentDown : hover ? col::accentHover : col::accent;
            tc = ic = disabled ? col::accentDisText : col::onAccent;
        } else {
            fill = down ? col::tbDown : hover ? col::tbHover : topBar ? col::field : bg;
            tc = disabled ? col::faint : mini ? col::sub : col::text;
            ic = disabled ? col::faint : (mini && !hover) ? col::sub : col::tbIcon;
            if (id == ID_OPEN && !disabled) ic = Tint(5);
            if ((id == ID_RAUTO && g_autoSec > 0) || (id == ID_RSCROLL && g_scrMs > 0) || (id == ID_TTS && g_ttsOn)) ic = col::accent;  // 자동 넘김·자동 스크롤 중
            if (id == ID_REDIT && g_readEdit) { fill = col::segActive; ic = col::accent; }  // 수정 모드 중: 눌린 모양
        }
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            if (topBar) {  // [열기][▾]는 맞닿은 쪽 테두리를 그리지 않음 (한 덩어리)
                GraphicsPath path;
                REAL x0f = L ? 0.0f : -2.0f, x1f = R ? (REAL)w - 1 : (REAL)w + 1;
                RoundPathSel(path, x0f, 0, x1f - x0f, (REAL)hh - 1, (REAL)S(6), L, R, R, L);
                SolidBrush b(GC(fill));
                g.FillPath(&b, &path);
                Pen pen(GC(primary ? fill : disabled ? col::panelLine : hover ? col::hoverBorder : col::border), 1.0f);
                g.DrawPath(&pen, &path);
            } else if (fill != bg) {
                GraphicsPath path;
                RoundPathSel(path, 0, 0, (REAL)w, (REAL)hh, (REAL)S(6), L, R, R, L);
                SolidBrush b(GC(fill));
                g.FillPath(&b, &path);
            }
            HFONT f = primary ? g_btnBold : mini ? g_smallFont : headGhost ? g_uiFont : g_btnFont;
            if (primary && g_savedFlash) text = L"저장됨";
            if (iconOnly) text.clear();
            int iw = iconOnly ? S(16) : mini ? S(13) : headGhost ? S(14) : S(16);
            int tw = text.empty() ? 0 : MeasureW(f, text), gap = text.empty() ? 0 : (mini || headGhost) ? S(5) : S(7);
            int total = iw + gap + tw, x0 = (w - total) / 2;
            REAL u = (REAL)iw / 16.0f;  // 16 칸 기준 아이콘을 iw 크기로
            if (primary && g_savedFlash) {  // 체크 표시
                REAL oy = (REAL)(hh - iw) / 2;
                Pen pen(GC(ic), 2.0f * u);
                pen.SetLineJoin(LineJoinRound); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
                PointF pts[3] = {PointF(x0 + 2.5f * u, oy + 8.5f * u), PointF(x0 + 6.5f * u, oy + 12.5f * u), PointF(x0 + 13.5f * u, oy + 4 * u)};
                g.DrawLines(&pen, pts, 3);
            } else
                DrawToolIcon(g, id, (REAL)x0, (REAL)(hh - iw) / 2, u, ic, fill);
            if (!text.empty()) {
                RECT tr = {x0 + iw + gap, 0, w, hh};
                g.Flush();
                HDC gdc = g.GetHDC();
                DrawTxt(gdc, text, tr, f, tc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                g.ReleaseHDC(gdc);
            }
        }
    } else {
        bool primary = id == ID_SAVE || id == ID_ABOUT_OK || id == ID_BW_START || id == ID_RL_OK;
        bool defBtn = id == ID_RP_NEXT;  // 찾기 창의 기본 단추(Enter): 색 채움 없이 조금 두꺼운 테두리로만 표시
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            if (defBtn) {
                COLORREF c = down ? col::btnDown : hover ? col::hover : col::btnFill;
                FillRound(g, r, S(6), c);
                REAL t = 1.8f * (REAL)g_dpi / 96.0f, hft = t / 2;
                GraphicsPath path;
                RoundPath(path, hft, hft, (REAL)w - t, (REAL)hh - t, (REAL)S(6) - hft);
                auto mid = [](COLORREF x, COLORREF y) { return RGB((GetRValue(x) + GetRValue(y)) / 2, (GetGValue(x) + GetGValue(y)) / 2, (GetBValue(x) + GetBValue(y)) / 2); };
                Pen pen(GC(disabled ? col::border : hover ? col::sub : mid(col::border, col::sub)), t);
                g.DrawPath(&pen, &path);
            } else if (primary) {
                COLORREF c = disabled ? col::accentDis : down ? col::accentDown : hover ? col::accentHover : col::accent;
                FillRound(g, r, S(6), c);
            } else {
                COLORREF c = down ? col::btnDown : hover ? col::hover : col::btnFill;
                FillRound(g, r, S(6), c, hover ? col::hoverBorder : col::border);
            }
        }
        COLORREF tc = primary ? (disabled ? col::accentDisText : col::onAccent) : disabled ? col::faint : col::text;
        HFONT f = (id == ID_READ || headBtn) ? g_uiFont : (primary ? g_btnBold : g_btnFont);
        DrawTxt(dc, text, r, f, tc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    BitBlt(d->hDC, rc.left, rc.top, w, hh, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob);
    DeleteObject(bmp);
    DeleteDC(dc);
}

// 다듬은 선택목록 항목
static void DrawComboItem(const DRAWITEMSTRUCT* d) {
    if (d->itemID == (UINT)-1) { FillRect2(d->hDC, d->rcItem, col::field); return; }
    wchar_t buf[128];
    int n = (int)SendMessageW(d->hwndItem, CB_GETLBTEXT, d->itemID, (LPARAM)buf);
    bool editPart = (d->itemState & ODS_COMBOBOXEDIT) != 0;
    bool sel = (d->itemState & ODS_SELECTED) != 0 && !editPart;
    if (d->hwndItem == g_cbVColor) {  // 배색: 색 견본 (고른 항목은 강조 테두리)
        FillRect2(d->hDC, d->rcItem, sel ? col::selBg : col::field);
        RECT cr = {d->rcItem.left + S(4), d->rcItem.top + S(2), d->rcItem.right - S(4), d->rcItem.bottom - S(2)};
        DrawColorChip(d->hDC, cr, (int)d->itemID, sel ? col::accent : col::swatchEdge);
        return;
    }
    FillRect2(d->hDC, d->rcItem, sel ? col::selBg : col::field);
    RECT r = d->rcItem;
    r.left += S(8);
    DrawTxt(d->hDC, wstring(buf, n > 0 ? n : 0), r, g_uiFont, sel ? col::segActiveText : col::text);
}


// ---------------------------------------------------------------------------
// 여러 파일 창: 목록·순서 정하기 → 파일마다 정리해 저장 / 순서대로 합쳐서 열기
#define WM_BW_STEP (WM_APP + 30)
#define WM_BW_DONE (WM_APP + 31)
struct BwItem { wstring path; long long size = 0; wstring status; };
static std::vector<BwItem> g_bw;
static HWND g_bwWnd, g_bwList, g_bwMode, g_bwDest, g_bwProg;
static wstring g_bwDir;          // 다른 폴더에 저장할 때 그 폴더
static wstring g_bwMsg;          // 창 아래 안내·진행 글
static wstring g_bwLastDir;      // 마지막으로 저장한 폴더 (폴더 열기)
static bool g_bwRunning = false;
static bool g_bwPicking = false;  // 폴더 고르는 중 (알림이 두 번 와도 한 번만)
static volatile LONG g_bwCancel = 0;

static wstring SizeText(long long b) {
    wchar_t buf[32];
    if (b >= 1024 * 1024) swprintf(buf, 32, L"%.1f MB", b / 1048576.0);
    else if (b >= 1024) swprintf(buf, 32, L"%lld KB", (b + 1023) / 1024);
    else swprintf(buf, 32, L"%lld B", b);
    return buf;
}
static wstring DirOf(const wstring& p) {
    size_t s = p.find_last_of(L"\\/");
    return s == wstring::npos ? L"" : p.substr(0, s);
}
// 저장 위치: 0 원본과 같은 폴더(파일명_정리.txt) · 1 다른 폴더(파일명_정리.txt) · 2 다른 폴더에 원래 이름 그대로(파일명.txt, v2.5.7)
static wstring BwOutPath(const wstring& f) {
    const int dest = CbSel(g_bwDest);
    if (dest == 2 && !g_bwDir.empty()) {  // 확장자만 .txt로 (책.txt → 책.txt, 책.epub → 책.txt)
        wstring n = FileName(f);
        size_t dot = n.find_last_of(L'.');
        if (dot != wstring::npos && dot > 0) n.resize(dot);
        return g_bwDir + L"\\" + n + L".txt";
    }
    wstring o = OutPath(f);
    if (dest == 1 && !g_bwDir.empty()) o = g_bwDir + L"\\" + FileName(o);
    return o;
}
// 두 폴더가 같은가 (끝의 \ 유무·대소문자·상대 경로와 상관없이)
static bool SameDir(wstring a, wstring b) {
    if (a.empty() || b.empty()) return false;
    if (a.back() != L'\\' && a.back() != L'/') a += L'\\';
    if (b.back() != L'\\' && b.back() != L'/') b += L'\\';
    return SamePath(a, b);
}
static std::vector<int> BwSelected() {
    std::vector<int> v;
    int i = -1;
    while ((i = (int)SendMessageW(g_bwList, LVM_GETNEXTITEM, i, LVNI_SELECTED)) >= 0) v.push_back(i);
    return v;
}
static void BwRefresh(const std::vector<int>& sel = {}) {
    SendMessageW(g_bwList, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_bwList, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < g_bw.size(); ++i) {
        wstring num = std::to_wstring(i + 1), name = FileName(g_bw[i].path), sz = SizeText(g_bw[i].size), dir = DirOf(g_bw[i].path);
        LVITEMW it = {};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        it.pszText = (LPWSTR)num.c_str();
        SendMessageW(g_bwList, LVM_INSERTITEMW, 0, (LPARAM)&it);
        auto setSub = [&](int sub, const wstring& t) {
            LVITEMW s2 = {}; s2.iSubItem = sub; s2.pszText = (LPWSTR)t.c_str();
            SendMessageW(g_bwList, LVM_SETITEMTEXTW, i, (LPARAM)&s2);
        };
        setSub(1, name); setSub(2, sz); setSub(3, g_bw[i].status); setSub(4, dir);
    }
    for (int i : sel) {
        LVITEMW it = {}; it.stateMask = LVIS_SELECTED | LVIS_FOCUSED; it.state = LVIS_SELECTED | LVIS_FOCUSED;
        SendMessageW(g_bwList, LVM_SETITEMSTATE, i, (LPARAM)&it);
    }
    if (!sel.empty()) SendMessageW(g_bwList, LVM_ENSUREVISIBLE, sel.front(), FALSE);
    SendMessageW(g_bwList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_bwList, nullptr, TRUE);
}
static void BwSetMsg(const wstring& m) { g_bwMsg = m; if (g_bwWnd) InvalidateRect(g_bwWnd, nullptr, FALSE); }
static void BwUpdateButtons() {
    bool any = !g_bw.empty(), run = g_bwRunning;
    bool merge = CbSel(g_bwMode) == 1;
    for (int id : {ID_BW_ADD, ID_BW_UP, ID_BW_DOWN, ID_BW_REMOVE, ID_BW_CLEAR, ID_BW_SORT}) EnableWindow(GetDlgItem(g_bwWnd, id), !run);
    EnableWindow(g_bwMode, !run);
    EnableWindow(g_bwDest, !run);
    ShowWindow(g_bwDest, merge ? SW_HIDE : SW_SHOW);
    HWND st = GetDlgItem(g_bwWnd, ID_BW_START);
    SetWindowTextW(st, run ? L"중지" : merge ? L"합쳐서 열기" : L"정리해서 저장");
    EnableWindow(st, run || any);
    SetWindowTextW(GetDlgItem(g_bwWnd, ID_BW_CLOSE), L"닫기");
    EnableWindow(GetDlgItem(g_bwWnd, ID_BW_CLOSE), !run);
    ShowWindow(GetDlgItem(g_bwWnd, ID_BW_OPENDIR), (!run && !g_bwLastDir.empty()) ? SW_SHOW : SW_HIDE);
    InvalidateRect(g_bwWnd, nullptr, FALSE);
}
// 이 프로그램이 앞서 만든 결과 파일인가 (v2.5.3): 합쳐 연 글의 저장본(…_합본_정리.txt, …_합본.txt)이나,
// 원본이 함께 골라진 …_정리.txt. 폴더의 파일을 모두 골라 다시 합치면 지난 결과가 끼어 들어가 파일이 계속 커지므로 뺌
static bool EndsWithI(const wstring& s, const wchar_t* t) {
    size_t n = wcslen(t);
    return s.size() >= n && _wcsicmp(s.c_str() + s.size() - n, t) == 0;
}
static wstring StemOf(const wstring& f) {
    size_t sl = f.find_last_of(L"\\/"), d = f.find_last_of(L'.');
    return (d == wstring::npos || (sl != wstring::npos && d < sl)) ? f : f.substr(0, d);
}
static bool IsOwnOutput(const wstring& f, const std::vector<wstring>& all) {
    if (EndsWithI(f, L"_합본_정리.txt") || EndsWithI(f, L"_합본.txt")) return true;
    if (!EndsWithI(f, L"_정리.txt")) return false;
    wstring base = f.substr(0, f.size() - wcslen(L"_정리.txt"));
    for (auto& g : all) if (_wcsicmp(g.c_str(), f.c_str()) != 0 && _wcsicmp(StemOf(g).c_str(), base.c_str()) == 0) return true;
    return false;
}
static void BwAddFiles(const std::vector<wstring>& files0) {
    int added = 0;
    std::vector<wstring> all;
    for (auto& b : g_bw) all.push_back(b.path);
    for (auto& f : files0) all.push_back(f);
    std::vector<wstring> files, own;
    for (auto& f : files0) (IsOwnOutput(f, all) ? own : files).push_back(f);
    if (files.empty()) { files.swap(own); }  // 결과 파일만 골랐으면 일부러 고른 것: 그대로 넣음
    for (auto& f : files) {
        bool dup = false;
        for (auto& b : g_bw) if (_wcsicmp(b.path.c_str(), f.c_str()) == 0) { dup = true; break; }
        if (dup) continue;
        BwItem it; it.path = f;
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &fa)) it.size = ((long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        wstring why = CheckTextFile(f, kMaxBatchBytes);
        it.status = why.empty() ? L"대기" : L"지원 안 함: " + why;
        g_bw.push_back(it);
        added++;
    }
    BwRefresh();
    wstring msg = std::to_wstring(g_bw.size()) + L"개 파일. 순서는 [위로]·[아래로]로 바꿀 수 있습니다.";
    if (!own.empty()) msg = L"앞서 정리해 저장한 결과 파일 " + std::to_wstring(own.size()) + L"개(…_정리.txt, …_합본_정리.txt)는 빼고 넣었습니다. " + msg;
    BwSetMsg(msg);
    BwUpdateButtons();
}
static std::vector<wstring> PickFiles(HWND owner, const wchar_t* title) {
    std::vector<wchar_t> buf(1 << 17, 0);
    OPENFILENAMEW of = {};
    of.lStructSize = sizeof(of);
    of.hwndOwner = owner;
    of.lpstrFilter = kOpenFilter;
    of.lpstrFile = buf.data();
    of.nMaxFile = (DWORD)buf.size();
    of.lpstrTitle = title;
    of.Flags = OFN_FILEMUSTEXIST | OFN_EXPLORER | OFN_ALLOWMULTISELECT;
    std::vector<wstring> files;
    if (!GetOpenFileNameW(&of)) return files;
    wstring first = buf.data();
    const wchar_t* p = buf.data() + first.size() + 1;
    if (!*p) files.push_back(first);
    else {
        wstring dir = first;
        if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
        while (*p) { files.push_back(dir + p); p += wcslen(p) + 1; }
        // 대화상자가 돌려주는 순서는 제각각이므로 이름순(1권, 2권, 10권 순서)으로
        std::sort(files.begin(), files.end(), [](const wstring& a, const wstring& b) { return StrCmpLogicalW(FileName(a).c_str(), FileName(b).c_str()) < 0; });
    }
    return files;
}

struct BwJob {
    std::vector<wstring> files;
    std::vector<wstring> outs;
    std::vector<wstring> notes;  // 저장 이름을 바꾼 까닭 (같은 이름의 결과가 겹칠 때)
    std::vector<char> skip;
    TidyOptions o;
    paragraph_restore::Mode restore=paragraph_restore::Mode::Off;
};
// v2.4.6: 한 번에 정리하는 파일들의 결과 이름이 겹치면(한 폴더에 모은 A\1.txt와 B\1.txt, 같은 폴더의
// 책.txt와 책.epub) 뒤 파일이 앞 파일의 결과를 덮어쓰지 않게 이름을 달리함:
// 먼저 원래 확장자를 붙이고(책_epub_정리.txt), 그래도 겹치면 (2), (3)…
static void BwUniqueOuts(BwJob* j) {
    std::vector<wstring> seen;
    auto taken = [&](const wstring& o) { for (auto& x : seen) if (_wcsicmp(x.c_str(), o.c_str()) == 0) return true; return false; };
    j->notes.assign(j->outs.size(), wstring());
    for (size_t i = 0; i < j->outs.size(); ++i) {
        wstring o = j->outs[i];
        if (taken(o)) {
            const wstring& f = j->files[i];
            wstring ext = ExtOf(f);
            const wstring tail = CbSel(g_bwDest) == 2 ? L".txt" : L"_정리.txt";
            wstring stem = o.size() > tail.size() ? o.substr(0, o.size() - tail.size()) : o;
            if (!ext.empty() && ext != L"txt") o = stem + L"_" + ext + tail;
            for (int k = 2; taken(o) && k < 1000; ++k) o = stem + L" (" + std::to_wstring(k) + L")" + tail;
            j->notes[i] = L"같은 이름이 겹쳐 " + FileName(o) + L"로 저장";
        }
        j->outs[i] = o;
        seen.push_back(o);
    }
}
struct BwStep { int idx; wstring status; };
static DWORD WINAPI BwThread(LPVOID p) {
    BwJob* j = (BwJob*)p;
    for (size_t i = 0; i < j->files.size(); ++i) {
        if (g_bwCancel) break;
        const wstring& f = j->files[i];
        wstring st;
        PostMessageW(g_bwWnd, WM_BW_STEP, 0, (LPARAM) new BwStep{(int)i, L"정리하는 중…"});
        if (j->skip[i]) st = L"건너뜀 (이미 있음)";
        else {
            wstring why = CheckTextFile(f, kMaxBatchBytes);
            std::string bytes;
            int enc = 0;
            U32 t;
            if (!why.empty()) st = L"지원 안 함: " + why;
            else if (!ReadAll(f, bytes)) st = L"실패: 읽을 수 없음";
            else if (IsEpubPath(f)) {  // EPUB: 본문 글을 꺼내 정리
                wstring w;
                if (!EpubExtract(bytes, t, w, DecodeEpubDoc)) st = L"지원 안 함: " + w;
                else { enc = E_UTF8BOM; t = NormalizeNL(t); }
                std::string().swap(bytes);
            } else {
                t = NormalizeNL(Decode(bytes, enc));  // 파일 하나를 열 때와 같게: 줄바꿈 종류(CRLF·CR)를 하나로 맞춘 뒤 정리
                std::string().swap(bytes);
                if (LooksBinary(t)) st = L"지원 안 함: 텍스트 파일이 아님";
            }
            if (st.empty()) {
                paragraph_restore::Stats rs;
                U32 r = j->restore==paragraph_restore::Mode::Off ? TidyProcess(t,j->o,nullptr)
                    : RestoreDocument(t,{},j->restore,nullptr,nullptr,&rs);
                U32().swap(t);
                wstring rw = U32ToW(r, true);
                U32().swap(r);
                int senc = SaveEncoding(enc);
                if (EncCp(senc) && HasInvisible(rw)) senc = E_UTF8BOM;
                int lossy = 0;
                std::string ob = Encode(rw, senc, &lossy);
                // v2.4.6: 고른 인코딩으로 못 쓰는 글자가 있으면 '?'로 바꾸지 않고 UTF-8로 저장 (글자를 잃지 않음)
                if (lossy) ob = Encode(rw, E_UTF8BOM, nullptr);
                if (!WriteAll(j->outs[i], ob)) st = L"실패: 저장할 수 없음";
                else st = lossy ? L"완료 (UTF-8로 저장: " + wstring(kEncName[senc]) + L"로 못 쓰는 글자 " + std::to_wstring(lossy) + L"개)" : L"완료";
                if(rs.unsupported)st+=L" · 지원되지 않는 원문 보존";
                if(rs.rejected)st+=L" · 복구 검증 실패 원문 보존";
                if (!j->notes[i].empty()) st += L" · " + j->notes[i];
            }
        }
        PostMessageW(g_bwWnd, WM_BW_STEP, 1, (LPARAM) new BwStep{(int)i, st});
    }
    PostMessageW(g_bwWnd, WM_BW_DONE, 0, (LPARAM)j);
    return 0;
}
static void BwStart() {
    if (g_bw.empty()) return;
    if (CbSel(g_bwMode) == 1) {  // 합쳐서 열기
        std::vector<wstring> files;
        for (auto& b : g_bw) files.push_back(b.path);
        if (!ConfirmLeave(L"합친 글을 엶")) return;
        if (LoadMerged(files, g_bwWnd)) { AfterTextChange(); DestroyWindow(g_bwWnd); }
        return;
    }
    if (CbSel(g_bwDest) >= 1 && g_bwDir.empty()) { SendMessageW(g_bwWnd, WM_COMMAND, MAKEWPARAM(ID_BW_DEST, CBN_SELCHANGE), (LPARAM)g_bwDest); if (g_bwDir.empty()) return; }
    if (CbSel(g_bwDest) == 2) {  // 원래 이름 그대로: 원본이 있는 폴더에 저장하면 원본을 덮어쓰므로 막음
        for (auto& b : g_bw) {
            if (!SameDir(DirOf(b.path), g_bwDir)) continue;
            MessageBoxW(g_bwWnd, (L"원래 이름 그대로 저장할 때는 원본 파일이 있는 폴더를 저장 위치로 고를 수 없습니다.\n"
                                  L"(원본 파일을 덮어쓰게 됩니다)\n\n원본 폴더: " + DirOf(b.path) + L"\n\n다른 폴더를 골라 주세요.").c_str(),
                        L"여러 파일 정리", MB_OK | MB_ICONWARNING);
            return;
        }
    }
    BwJob* j = new BwJob;
    int exist = 0;
    for (auto& b : g_bw) { j->files.push_back(b.path); j->outs.push_back(BwOutPath(b.path)); }
    BwUniqueOuts(j);
    for (auto& o : j->outs) if (FileExists(o)) exist++;
    bool overwrite = true;
    if (exist) {
        wstring m = (CbSel(g_bwDest) == 2 ? L"저장할 폴더에 같은 이름의 파일이 이미 " : L"정리된 파일(_정리)이 이미 ") + std::to_wstring(exist) +
                    L"개 있습니다.\n\n예: 덮어쓰기\n아니요: 이미 있는 파일은 건너뛰기";
        int r = MessageBoxW(g_bwWnd, m.c_str(), L"여러 파일 정리", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (r == IDCANCEL) { delete j; return; }
        overwrite = r == IDYES;
    }
    for (auto& o : j->outs) j->skip.push_back(!overwrite && FileExists(o));
    j->restore=ReadRestoreMode();
    if(j->restore==paragraph_restore::Mode::Off)j->o = ReadOptions();
    for (auto& b : g_bw) if (b.status.compare(0, 5, L"지원 안 함") != 0) b.status = L"대기";
    BwRefresh();
    g_bwLastDir = CbSel(g_bwDest) >= 1 ? g_bwDir : DirOf(g_bw[0].path);
    g_bwCancel = 0;
    g_bwRunning = true;
    SendMessageW(g_bwProg, PBM_SETRANGE32, 0, (LPARAM)g_bw.size());
    SendMessageW(g_bwProg, PBM_SETPOS, 0, 0);
    BwSetMsg(L"정리하는 중…");
    BwUpdateButtons();
    HANDLE th = CreateThread(nullptr, 8 << 20, BwThread, j, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (th) CloseHandle(th); else BwThread(j);
}
static RECT g_bwListFrame;  // 목록 둥근 테두리
static LRESULT CALLBACK BwListProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_PAINT && SendMessageW(h, LVM_GETITEMCOUNT, 0, 0) == 0) {  // 빈 목록: 가운데 안내
        LRESULT r = DefSubclassProc(h, msg, wp, lp);
        HDC dc = GetDC(h);
        RECT rc; GetClientRect(h, &rc);
        RECT hr = {};
        HWND hd = (HWND)SendMessageW(h, LVM_GETHEADER, 0, 0);
        if (hd) GetWindowRect(hd, &hr);
        rc.top += hr.bottom - hr.top;
        DrawTxt(dc, L"정리할 파일을 여기에 끌어다 놓으세요  (여러 개를 한꺼번에 놓아도 됩니다)", rc, g_uiFont, col::faint,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        ReleaseDC(h, dc);
        return r;
    }
    if (msg == WM_SIZE) InvalidateRect(h, nullptr, TRUE);  // 안내 글이 가운데에 남게
    return DefSubclassProc(h, msg, wp, lp);
}
static void BwLayout(HWND h) {
    RECT rc; GetClientRect(h, &rc);
    int W = rc.right, H = rc.bottom;
    int bw = S(132), bh = S(30), gap = S(6), pad = S(16);
    int listR = W - pad - bw - S(14);
    int top = S(44), bottomArea = S(196);
    g_bwListFrame = {pad, top, listR, H - bottomArea};
    MoveWindow(g_bwList, pad + 1, top + 1, listR - pad - 2, H - top - bottomArea - 2, TRUE);
    {   // 마지막 칸(폴더)을 남은 폭에 맞춰 가로 스크롤 막대가 생기지 않게
        RECT lr; GetClientRect(g_bwList, &lr);
        int used = 0;
        for (int i = 0; i < 4; ++i) used += (int)SendMessageW(g_bwList, LVM_GETCOLUMNWIDTH, i, 0);
        int rest = lr.right - used;
        SendMessageW(g_bwList, LVM_SETCOLUMNWIDTH, 4, std::max<int>(S(80), rest));
    }
    int y = top;
    for (int id : {ID_BW_ADD, ID_BW_UP, ID_BW_DOWN, ID_BW_SORT, ID_BW_REMOVE, ID_BW_CLEAR}) {  // [추가] / [위로·아래로·정렬] / [빼기·모두 빼기]
        MoveWindow(GetDlgItem(h, id), W - pad - bw, y, bw, bh, TRUE);
        y += bh + gap;
        if (id == ID_BW_ADD || id == ID_BW_SORT) y += S(12);
    }
    int oy = H - bottomArea + S(14);
    int lw = S(80), cw = S(300);
    MoveWindow(g_bwMode, pad + lw, oy, cw, S(300), TRUE);
    MoveWindow(g_bwDest, pad + lw, oy + S(36), cw, S(300), TRUE);
    MoveWindow(g_bwProg, pad, H - S(80), W - pad * 2, S(6), TRUE);
    int by = H - S(48);
    MoveWindow(GetDlgItem(h, ID_BW_CLOSE), W - pad - S(90), by, S(90), S(34), TRUE);
    MoveWindow(GetDlgItem(h, ID_BW_START), W - pad - S(90) - S(8) - S(150), by, S(150), S(34), TRUE);
    MoveWindow(GetDlgItem(h, ID_BW_OPENDIR), pad, by, S(140), S(34), TRUE);
}
static LRESULT CALLBACK BwProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ACTIVATE) ApplyDialogTitle(wp, lp);
    switch (msg) {
    case WM_CREATE: {
        g_bwWnd = h;
        auto btn = [&](int id, const wchar_t* t) {
            HWND b = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)(INT_PTR)id, g_hInst, nullptr);
            SetWindowSubclass(b, BtnProc, 0, 0);
            return b;
        };
        g_bwList = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS,
                                   0, 0, 10, 10, h, (HMENU)(INT_PTR)ID_BW_LIST, g_hInst, nullptr);  // 테두리는 창에서 둥글게 그림
        SetWindowSubclass(g_bwList, BwListProc, 0, 0);
        SendMessageW(g_bwList, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        SendMessageW(g_bwList, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
        ListView_SetBkColor(g_bwList, col::field); ListView_SetTextBkColor(g_bwList, col::field); ListView_SetTextColor(g_bwList, col::text);
        ApplyScrollTheme(g_bwList);
        ApplyCtlTheme((HWND)SendMessageW(g_bwList, LVM_GETHEADER, 0, 0), L"DarkMode_ItemsView");  // 목록 머리줄도 어둡게
        struct { const wchar_t* t; int w; int fmt; } cols[] = {{L"순서", 44, LVCFMT_RIGHT}, {L"파일 이름", 250, LVCFMT_LEFT}, {L"크기", 76, LVCFMT_RIGHT},
                                                               {L"상태", 150, LVCFMT_LEFT}, {L"폴더", 200, LVCFMT_LEFT}};
        for (int i = 0; i < 5; ++i) {
            LVCOLUMNW c = {}; c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT; c.pszText = (LPWSTR)cols[i].t; c.cx = S(cols[i].w); c.fmt = cols[i].fmt;
            SendMessageW(g_bwList, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
        }
        btn(ID_BW_ADD, L"+  파일 추가…"); btn(ID_BW_UP, L"▲ 위로"); btn(ID_BW_DOWN, L"▼ 아래로");
        btn(ID_BW_SORT, L"이름순 정렬"); btn(ID_BW_REMOVE, L"목록에서 빼기"); btn(ID_BW_CLEAR, L"모두 빼기");
        btn(ID_BW_START, L"정리해서 저장"); btn(ID_BW_CLOSE, L"닫기"); btn(ID_BW_OPENDIR, L"저장한 폴더 열기");
        auto combo = [&](int id, std::initializer_list<const wchar_t*> items) {
            HWND c = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                                     0, 0, 10, 10, h, (HMENU)(INT_PTR)id, g_hInst, nullptr);
            SendMessageW(c, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
            for (auto s : items) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)s);
            SendMessageW(c, CB_SETCURSEL, 0, 0);
            SetWindowSubclass(c, ComboProc, 0, 1);  // 주 창과 같은 모양 (모서리 바깥은 이 창의 바탕색)
            return c;
        };
        g_bwMode = combo(ID_BW_MODE, {L"파일마다 따로 정리해서 저장", L"순서대로 하나로 합쳐서 열기"});
        g_bwDest = combo(ID_BW_DEST, {L"원본과 같은 폴더에 저장", L"다른 폴더에 저장…", L"다른 폴더에 원래 이름으로 저장…"});
        g_bwProg = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 0, 0, 10, 10, h, (HMENU)(INT_PTR)ID_BW_PROG, g_hInst, nullptr);
        DragAcceptFiles(h, TRUE);
        return 0;
    }
    case WM_SIZE: BwLayout(h); InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_GETMINMAXINFO: { MINMAXINFO* mm = (MINMAXINFO*)lp; mm->ptMinTrackSize.x = S(640); mm->ptMinTrackSize.y = S(420); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HDC dc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ ob = SelectObject(dc, bmp);
        FillRect2(dc, rc, col::panel);
        int pad = S(16), H = rc.bottom;
        RECT t = {pad, S(12), rc.right - pad, S(38)};
        DrawTxt(dc, L"파일을 이 창에 끌어다 놓거나 [파일 추가…]를 누르세요. 합칠 때는 목록 순서대로 이어 붙입니다.", t, g_uiFont, col::sub);
        int oy = H - S(196) + S(14);
        RECT l1 = {pad, oy, pad + S(80), oy + S(26)}, l2 = {pad, oy + S(36), pad + S(80), oy + S(62)};
        DrawTxt(dc, L"작업", l1, g_uiFont, col::label);
        DrawTxt(dc, CbSel(g_bwMode) == 1 ? L"" : L"저장 위치", l2, g_uiFont, col::label);
        if (CbSel(g_bwMode) == 0) {
            RECT d = {pad + S(80) + S(312), oy + S(36), rc.right - pad, oy + S(62)};
            const int dest = CbSel(g_bwDest);
            wstring dm = dest == 0 ? wstring(L"이름은 '파일명_정리.txt'") : dest == 1 ? g_bwDir + L"  ('파일명_정리.txt')" : g_bwDir + L"  (원래 이름 그대로)";
            DrawTxt(dc, dm, d, g_smallFont, col::faint, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS | DT_NOPREFIX);
        } else {
            RECT d = {pad + S(80), oy + S(36), rc.right - pad, oy + S(62)};
            DrawTxt(dc, L"합친 글을 화면에 열어 확인한 뒤 [저장]하면 '첫 파일명_합본_정리.txt'로 저장됩니다.", d, g_smallFont, col::faint);
        }
        RECT m = {pad, H - S(108), rc.right - pad, H - S(84)};
        DrawTxt(dc, g_bwMsg, m, g_uiFont, col::text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        {   // 목록 둥근 테두리 + 아래 단추 줄 구분선
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            FillRound(g, g_bwListFrame, S(6), col::field, col::border);
        }
        RECT fl = {0, H - S(62), rc.right, H - S(61)};
        FillRect2(dc, fl, col::panelLine);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, ob); DeleteObject(bmp); DeleteDC(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        SetBkColor((HDC)wp, col::panel);
        SetTextColor((HDC)wp, col::text);
        return (LRESULT)g_brPanel;
    }
    case WM_CTLCOLORLISTBOX: {  // 펼친 선택목록 바탕 (어둡게 테마)
        SetBkColor((HDC)wp, col::field);
        SetTextColor((HDC)wp, col::text);
        return (LRESULT)g_brField;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* m = (MEASUREITEMSTRUCT*)lp;
        if (m->CtlType == ODT_COMBOBOX) { m->itemHeight = (m->itemID == (UINT)-1) ? S(20) : S(24); return TRUE; }  // 닫힌 칸 20 + 테두리 = 26
        break;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT* d = (const DRAWITEMSTRUCT*)lp;
        if (d->CtlType == ODT_COMBOBOX) DrawComboItem(d); else DrawButton(d);
        return TRUE;
    }
    case WM_DROPFILES: {
        HDROP hd = (HDROP)wp;
        std::vector<wstring> files;
        UINT cnt = DragQueryFileW(hd, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < cnt; ++i) {
            UINT len = DragQueryFileW(hd, i, nullptr, 0);
            wstring f(len + 1, 0); DragQueryFileW(hd, i, &f[0], len + 1); f.resize(len);
            if (FileExists(f)) files.push_back(f);
        }
        DragFinish(hd);
        std::sort(files.begin(), files.end(), [](const wstring& a, const wstring& b) { return StrCmpLogicalW(FileName(a).c_str(), FileName(b).c_str()) < 0; });
        if (!g_bwRunning) BwAddFiles(files);
        return 0;
    }
    case WM_BW_STEP: {
        BwStep* st = (BwStep*)lp;
        if (st->idx >= 0 && st->idx < (int)g_bw.size()) {
            g_bw[st->idx].status = st->status;
            wstring t = st->status;
            LVITEMW s2 = {}; s2.iSubItem = 3; s2.pszText = (LPWSTR)t.c_str();
            SendMessageW(g_bwList, LVM_SETITEMTEXTW, st->idx, (LPARAM)&s2);
            SendMessageW(g_bwList, LVM_ENSUREVISIBLE, st->idx, FALSE);
            if (wp == 1) SendMessageW(g_bwProg, PBM_SETPOS, st->idx + 1, 0);
            else BwSetMsg(L"정리하는 중 (" + std::to_wstring(st->idx + 1) + L"/" + std::to_wstring(g_bw.size()) + L"): " + FileName(g_bw[st->idx].path));
        }
        delete st;
        return 0;
    }
    case WM_BW_DONE: {
        delete (BwJob*)lp;
        g_bwRunning = false;
        int ok = 0, bad = 0, skip = 0;
        for (auto& b : g_bw) {
            if (b.status.compare(0, 2, L"완료") == 0) ok++;
            else if (b.status.compare(0, 3, L"건너뜀") == 0) skip++;
            else if (b.status != L"대기") bad++;
        }
        wstring m = (g_bwCancel ? L"중지했습니다. " : L"끝났습니다. ") + std::to_wstring(ok) + L"개 저장";
        if (skip) m += L", " + std::to_wstring(skip) + L"개 건너뜀";
        if (bad) m += L", " + std::to_wstring(bad) + L"개 못 함 (상태 칸 참고)";
        m += L"  ·  저장 폴더: " + g_bwLastDir;
        BwSetMsg(m);
        BwUpdateButtons();
        SetStatus(L"여러 파일 정리: " + std::to_wstring(ok) + L"개 저장");
        return 0;
    }
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lp;
        if (nh->idFrom == ID_BW_LIST && nh->code == LVN_KEYDOWN) {
            NMLVKEYDOWN* k = (NMLVKEYDOWN*)lp;
            if (k->wVKey == VK_DELETE && !g_bwRunning) SendMessageW(h, WM_COMMAND, ID_BW_REMOVE, 0);
        }
        break;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        switch (id) {
        case ID_BW_ADD: BwAddFiles(PickFiles(h, L"추가할 파일을 고르세요 (여러 개 선택 가능)")); return 0;
        case ID_BW_UP: case ID_BW_DOWN: {
            std::vector<int> sel = BwSelected();
            if (sel.empty()) return 0;
            std::vector<char> on(g_bw.size(), 0);
            for (int i : sel) on[i] = 1;
            if (id == ID_BW_UP) {
                for (size_t i = 1; i < g_bw.size(); ++i)
                    if (on[i] && !on[i - 1]) { std::swap(g_bw[i], g_bw[i - 1]); std::swap(on[i], on[i - 1]); }
            } else {
                for (size_t i = g_bw.size() - 1; i-- > 0;)
                    if (on[i] && !on[i + 1]) { std::swap(g_bw[i], g_bw[i + 1]); std::swap(on[i], on[i + 1]); }
            }
            std::vector<int> ns;
            for (size_t i = 0; i < on.size(); ++i) if (on[i]) ns.push_back((int)i);
            BwRefresh(ns);
            SetFocus(g_bwList);
            return 0;
        }
        case ID_BW_REMOVE: {
            std::vector<int> sel = BwSelected();
            for (size_t k = sel.size(); k-- > 0;) g_bw.erase(g_bw.begin() + sel[k]);
            int next = sel.empty() ? -1 : std::min(sel.front(), (int)g_bw.size() - 1);
            BwRefresh(next >= 0 ? std::vector<int>{next} : std::vector<int>{});
            BwSetMsg(std::to_wstring(g_bw.size()) + L"개 파일");
            BwUpdateButtons();
            return 0;
        }
        case ID_BW_CLEAR: g_bw.clear(); BwRefresh(); BwSetMsg(L""); BwUpdateButtons(); return 0;
        case ID_BW_SORT:
            std::stable_sort(g_bw.begin(), g_bw.end(), [](const BwItem& a, const BwItem& b) { return StrCmpLogicalW(FileName(a.path).c_str(), FileName(b.path).c_str()) < 0; });
            BwRefresh();
            return 0;
        case ID_BW_MODE:
            if (code == CBN_SELCHANGE) BwUpdateButtons();
            return 0;
        case ID_BW_DEST:
            if ((code == CBN_SELENDOK || code == CBN_SELCHANGE) && CbSel(g_bwDest) >= 1 && !g_bwPicking) {
                g_bwPicking = true;
                BROWSEINFOW bi = {};
                bi.hwndOwner = h;
                bi.lpszTitle = L"정리한 파일을 저장할 폴더를 고르세요";
                bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
                PIDLIST_ABSOLUTE pl = SHBrowseForFolderW(&bi);
                wchar_t path[MAX_PATH * 2] = {};
                if (pl && SHGetPathFromIDListW(pl, path)) g_bwDir = path;
                if (pl) CoTaskMemFree(pl);
                if (g_bwDir.empty()) SendMessageW(g_bwDest, CB_SETCURSEL, 0, 0);
                g_bwPicking = false;
            }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case ID_BW_START:
            if (g_bwRunning) { InterlockedExchange(&g_bwCancel, 1); BwSetMsg(L"지금 파일까지만 하고 멈춥니다…"); }
            else BwStart();
            return 0;
        case ID_BW_OPENDIR:
            if (!g_bwLastDir.empty()) ShellExecuteW(h, L"open", g_bwLastDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        case ID_BW_CLOSE: case IDCANCEL:
            if (!g_bwRunning) DestroyWindow(h);
            return 0;
        }
        break;
    }
    case WM_CLOSE:
        if (!g_bwRunning) DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        EnableWindow(g_hwnd, TRUE);
        SetForegroundWindow(g_hwnd);
        RedrawWindow(g_hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        g_bwWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void OpenBatchWindow(const std::vector<wstring>& files) {
    if (g_bwWnd) { BwAddFiles(files); SetForegroundWindow(g_bwWnd); return; }
    static bool reg = false;
    if (!reg) {
        INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS};
        InitCommonControlsEx(&icc);
        WNDCLASSEXW wc = {sizeof(wc)};
        wc.lpfnWndProc = BwProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"TextTidyBatch";
        wc.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        reg = true;
    }
    g_bw.clear();
    g_bwLastDir.clear();
    g_bwMsg.clear();
    RECT mr; GetWindowRect(g_hwnd, &mr);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int w = std::min<int>(S(820), wa.right - wa.left), hh = std::min<int>(S(560), wa.bottom - wa.top);
    int x = (mr.left + mr.right - w) / 2, y = (mr.top + mr.bottom - hh) / 2;
    x = std::max<int>(wa.left, std::min<int>(x, wa.right - w)); y = std::max<int>(wa.top, std::min<int>(y, wa.bottom - hh));
    HWND bw = CreateWindowExW(WS_EX_DLGMODALFRAME, L"TextTidyBatch", L"여러 파일 정리·합치기", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
                              x, y, w, hh, g_hwnd, nullptr, g_hInst, nullptr);
    if (!bw) return;
    ApplyTitleBar(bw);
    EnableWindow(g_hwnd, FALSE);
    BwAddFiles(files);
    if (files.empty()) BwSetMsg(L"파일을 추가하세요.");
    BwUpdateButtons();
    ShowWindow(bw, SW_SHOW);
}
static void DoBatchDialog() { OpenBatchWindow({}); }

static void HandleDrop(HDROP hd) {
    UINT cnt = DragQueryFileW(hd, 0xFFFFFFFF, nullptr, 0);
    std::vector<wstring> files;
    for (UINT i = 0; i < cnt; ++i) {
        UINT len = DragQueryFileW(hd, i, nullptr, 0);
        wstring s(len + 1, 0);
        DragQueryFileW(hd, i, &s[0], len + 1);
        s.resize(len);
        DWORD a = GetFileAttributesW(s.c_str());
        if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(s);
    }
    std::sort(files.begin(), files.end(), [](const wstring& a, const wstring& b) { return StrCmpLogicalW(FileName(a).c_str(), FileName(b).c_str()) < 0; });
    if (files.size() == 1) { if (ConfirmLeave(L"다른 파일을 엶")) LoadFile(files[0]); }
    else if (files.size() > 1) OpenBatchWindow(files);
}

// ini 정수 (음수도 읽음 — GetPrivateProfileInt는 음수를 0으로 돌려줌). 값이 없으면 false
static bool IniGetSigned(const wchar_t* k, int& out) {
    wchar_t b[32] = {};
    GetPrivateProfileStringW(L"opt", k, L"", b, 32, g_ini.c_str());
    if (!b[0]) return false;
    wchar_t* end = nullptr;
    long v = wcstol(b, &end, 10);
    if (end == b) return false;
    out = (int)v;
    return true;
}
// 지난번 닫을 때의 창 위치로 (창 보이기 전에 호출). 놓아둔 자리 그대로 열되,
// 제목 줄이 어느 화면에도 보이지 않으면(모니터를 뺐거나 해상도가 바뀌었을 때) 기본 위치에 엶
static void RestoreWindowPos(HWND hwnd) {
    int x = 0, y = 0;
    if (g_ini.empty() || !IniGetSigned(L"x", x) || !IniGetSigned(L"y", y)) return;
    WINDOWPLACEMENT wp = {sizeof(wp)};
    if (!GetWindowPlacement(hwnd, &wp)) return;
    int w = wp.rcNormalPosition.right - wp.rcNormalPosition.left, h = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
    // rcNormalPosition은 작업 영역 좌표 — 화면 좌표로 바꿔 모니터와 비교 (주 모니터 작업표시줄이 위·왼쪽일 때만 차이)
    int ox = 0, oy = 0;
    MONITORINFO pmi = {sizeof(pmi)};
    POINT zero = {0, 0};
    if (GetMonitorInfoW(MonitorFromPoint(zero, MONITOR_DEFAULTTOPRIMARY), &pmi)) { ox = pmi.rcWork.left - pmi.rcMonitor.left; oy = pmi.rcWork.top - pmi.rcMonitor.top; }
    int sx = x + ox, sy = y + oy;
    // 제목 줄(위쪽 가운데 부분)이 어느 모니터 작업 영역에 걸쳐 있어야 창을 잡아 옮길 수 있음
    RECT probe = {sx + w / 4, sy, sx + w - w / 4, sy + 24};
    HMONITOR mon = MonitorFromRect(&probe, MONITOR_DEFAULTTONULL);
    if (!mon) return;
    MONITORINFO mi = {sizeof(mi)};
    RECT inter;
    if (!GetMonitorInfoW(mon, &mi) || !IntersectRect(&inter, &probe, &mi.rcWork) || inter.right - inter.left < 40 || sy < mi.rcWork.top) return;
    wp.rcNormalPosition = {x, y, x + w, y + h};
    wp.showCmd = SW_HIDE;  // 위치만 정하고 보이기는 뒤의 ShowWindow가 함 (최대화 기억도 그대로)
    wp.flags = 0;
    SetWindowPlacement(hwnd, &wp);
}

static void SaveSettings() {
    IniSet(L"blank", CbSel(g_cbBlank));
    IniSet(L"join", CbSel(g_cbJoin));
    IniSet(L"space", CbSel(g_cbSpace));
    IniSet(L"optver", 2);
    IniSet(L"split", SplitMode());
    IniSet(L"sync", Checked(g_chkSync));
    IniSet(L"chgmark", Checked(g_chkChg));
    IniSet(L"parasep", CbSel(g_cbParaSep));
    IniSet(L"scene", CbSel(g_cbScene));
    IniSet(L"indent", CbSel(g_cbIndent));
    IniSet(L"quote", CbSel(g_cbQuote));
    IniSet(L"ellipsis", CbSel(g_cbEll));
    IniSet(L"collapse", Checked(g_chkCollapse));
    IniSet(L"junk", Checked(g_chkJunk));
    IniSet(L"hanja", Checked(g_chkHanja));
    IniSet(L"readenc2", ReadEncForceOf(CbSel(g_cbReadEnc)));
    IniSet(L"enc", CbSel(g_cbEnc));
    IniSet(L"title", CbSel(g_cbTitle));
    IniSet(L"fold", g_fold);
    WINDOWPLACEMENT wp = {sizeof(wp)};
    if (g_fullscreen) wp = g_wpBeforeFull;  // 전체 화면 중(Windows 종료 등)이면 전체 화면 전의 창 위치
    if (g_fullscreen || GetWindowPlacement(g_hwnd, &wp)) {
        IniSet(L"maximized", wp.showCmd == SW_SHOWMAXIMIZED);
        IniSet(L"w", MulDiv(wp.rcNormalPosition.right - wp.rcNormalPosition.left, 96, g_dpi));
        IniSet(L"h", MulDiv(wp.rcNormalPosition.bottom - wp.rcNormalPosition.top, 96, g_dpi));
        IniSet(L"x", wp.rcNormalPosition.left);  // 창 위치 (작업 영역 좌표, 픽셀 — 왼쪽 보조 모니터는 음수)
        IniSet(L"y", wp.rcNormalPosition.top);
    }
}

static void AfterTextChange() {
    bool has = !g_text.empty() && !g_busy;
    EnableWindow(g_btnSave, has);
    EnableWindow(g_btnSaveAs, has);
    InvalidateRect(g_hwnd, &g_rcTool, FALSE);
}

// 모든 옵션을 처음 상태로 (초기값은 CreateUI의 IniGet 기본값과 같게 유지)
static void ResetOptions() {
    auto sel = [](HWND h, int i) { SendMessageW(h, CB_SETCURSEL, i, 0); };
    sel(g_cbBlank, 0); sel(g_cbJoin, 0); sel(g_cbSpace, 0);
    sel(g_cbSplit, 0); sel(g_cbScene, 0); sel(g_cbParaSep, 0);
    sel(g_cbIndent, 0); sel(g_cbQuote, 0); sel(g_cbEll, 0);
    sel(g_cbEnc, 0); sel(g_cbTitle, 0);
    SetToggle(g_chkCollapse, true);
    SetToggle(g_chkJunk, false);
    SetToggle(g_chkHanja, false);
    SetToggle(g_chkSync, true);
    SetToggle(g_chkRestore,false);UpdateRestoreControls();
    bool encChanged = CbSel(g_cbReadEnc) != 0;
    sel(g_cbReadEnc, 0);
    g_forceEnc = 0;
    for (HWND h : {g_cbBlank, g_cbJoin, g_cbSpace, g_cbSplit, g_cbScene, g_cbParaSep, g_cbIndent, g_cbQuote, g_cbEll, g_cbEnc, g_cbReadEnc, g_cbTitle}) CbRemember(h);
    if (encChanged && !g_path.empty()) Reload();  // 읽기 인코딩을 되돌렸으면 다시 읽음
    else if (!g_text.empty()) Reprocess();
    SetStatus(L"옵션을 처음 상태로 되돌렸습니다.");
}

static void OptionChanged() {
    if (g_text.empty()) return;
    Reprocess();
}

// [설정]: 고급 설정 파일을 메모장 등(.ini를 여는 프로그램)으로 엶. 파일이 지워졌으면 지금 쓰는 값으로 다시 만듦
static void OpenAdvSettings() {
    if(ReadRestoreMode()!=paragraph_restore::Mode::Off)return; // recovery mode owns its independent pipeline
    if (g_advPath.empty()) return;
    if (GetFileAttributesW(g_advPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::vector<std::pair<wstring, wstring>> cur;
        for (auto& it : kAdvItems) cur.push_back({it.key, AdvValueOf(g_adv, it.key)});
        if (!AdvWriteFile(g_advPath, cur)) {
            MessageBoxW(g_hwnd, (L"고급 설정 파일을 만들 수 없습니다.\n\n" + g_advPath + L"\n\n프로그램 폴더에 쓸 수 있는지 확인해 주세요.").c_str(),
                        L"고급 설정", MB_OK | MB_ICONWARNING);
            return;
        }
    }
    HINSTANCE r = ShellExecuteW(g_hwnd, L"open", g_advPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) r = ShellExecuteW(g_hwnd, L"open", L"notepad.exe", (L"\"" + g_advPath + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) { SetStatus(L"고급 설정 파일을 열 수 없습니다: " + g_advPath); return; }
    SetStatus(L"고급 설정 파일을 열었습니다. 값을 고쳐 저장한 뒤 프로그램을 다시 켜면 적용됩니다.");
}
// 장면 전환 목록의 "… 넣기" 이름을 지금 고급 설정 글자로 (고른 항목은 그대로)
static void UpdateSceneLabel() {
    int sel = CbSel(g_cbScene);
    SendMessageW(g_cbScene, CB_DELETESTRING, 1, 0);
    SendMessageW(g_cbScene, CB_INSERTSTRING, 1, (LPARAM)(g_adv.sceneMark + L" 넣기").c_str());
    SendMessageW(g_cbScene, CB_SETCURSEL, sel, 0);
}
// [옵션 초기화]: 고급 설정이 모두 기본값이면 예전처럼 한 번만 묻고,
// 바꾼 고급 설정이 있으면 [옵션만 초기화] / [고급 설정까지 초기화] / [취소] 중에서 고름 (기본 단추: 옵션만)
// 돌려줌: 0 취소, 1 옵션만, 2 고급 설정까지
static int AskResetScope(HWND owner) {
    std::vector<wstring> changed = AdvChanged(true);
    if (changed.empty()) {
        return MessageBoxW(owner, L"모든 옵션을 처음 설치했을 때의 상태로 되돌릴까요?\n(바꾸기·지우기 목록은 그대로 둡니다)",
                           L"옵션 초기화", MB_OKCANCEL | MB_ICONQUESTION) == IDOK ? 1 : 0;
    }
    wstring body = L"고급 설정 파일에서 바꾼 값이 있습니다.\n";
    for (auto& c : changed) body += L"\n  · " + c;
    body += L"\n\n[옵션만 초기화]는 화면의 옵션만 처음 상태로 되돌리고, 고급 설정은 그대로 둡니다."
            L"\n[고급 설정까지 초기화]는 고급 설정 파일도 모두 기본값으로 되돌립니다.";
    if (g_adv.recentMax > AdvSettings().recentMax || g_adv.posMax > AdvSettings().posMax)
        body += L"\n(기본 개수보다 많이 쌓인 최근 파일·읽던 곳 기록은 다음에 쓸 때 기본 개수만 남습니다)";
    body += L"\n\n바꾸기·지우기 목록은 어느 쪽이든 그대로 둡니다.";
    TASKDIALOG_BUTTON btns[] = {{1001, L"옵션만 초기화"}, {1002, L"고급 설정까지 초기화"}, {IDCANCEL, L"취소"}};
    TASKDIALOGCONFIG tc = {};
    tc.cbSize = sizeof(tc);
    tc.hwndParent = owner;
    tc.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
    tc.pszWindowTitle = L"옵션 초기화";
    tc.pszMainIcon = TD_INFORMATION_ICON;
    tc.pszMainInstruction = L"모든 옵션을 처음 설치했을 때의 상태로 되돌릴까요?";
    tc.pszContent = body.c_str();
    tc.cButtons = 3;
    tc.pButtons = btns;
    tc.nDefaultButton = 1001;  // Enter로 고급 설정까지 지우는 실수를 막음
    int pressed = 0;
    // 정적으로 가져오지 않고 찾아 씀: 혹시 없는 환경에서도 프로그램이 뜨지 못하는 일이 없게 (없으면 두 번 물음)
    typedef HRESULT(WINAPI * TaskDlgFn)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    HMODULE cc = GetModuleHandleW(L"comctl32.dll");
    TaskDlgFn td = cc ? (TaskDlgFn)(void*)GetProcAddress(cc, "TaskDialogIndirect") : nullptr;
    if (!td || FAILED(td(&tc, &pressed, nullptr, nullptr))) {
        if (MessageBoxW(owner, (L"모든 옵션을 처음 설치했을 때의 상태로 되돌릴까요?\n\n" + body).c_str(), L"옵션 초기화",
                        MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return 0;
        return MessageBoxW(owner, L"고급 설정 파일도 모두 기본값으로 되돌릴까요?\n\n[예] 고급 설정까지 초기화   [아니요] 옵션만 초기화",
                           L"옵션 초기화", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES ? 2 : 1;
    }
    return pressed == 1001 ? 1 : pressed == 1002 ? 2 : 0;
}
// 고급 설정을 모두 기본값으로 (파일도 기본값으로 다시 씀). 바로 적용 — 다시 정리는 이어지는 ResetOptions가 함
static void ResetAdvSettings() {
    g_adv = AdvSettings();
    if (!AdvWriteFile(g_advPath, {})) SetStatus(L"고급 설정 파일에 쓸 수 없어 이번 실행에서만 기본값을 씁니다.");
    UpdateSceneLabel();
}

// ---------------------------------------------------------------------------
// 바꾸기·지우기 목록 창 (규칙 = 정리할 때마다 자동으로 적용)
static HWND g_rulesWnd, g_rlList, g_rlFind, g_rlRepl, g_rlRegex, g_rlLine, g_rlInfo;
static std::vector<RuleItem> g_rlItems;
static std::vector<wstring> g_rlComments;  // 목록 파일의 설명 줄 (저장할 때 그대로 남김)
static bool g_rlFilling = false;
static const wchar_t* RuleKindName(const RuleItem& r) {
    switch (r.kind) {
    case 1: return L"줄 지우기";
    case 2: return r.t.empty() ? L"지우기 (정규식)" : L"바꾸기 (정규식)";
    case 3: return L"줄 지우기 (정규식)";
    default: return r.t.empty() ? L"지우기" : L"바꾸기";
    }
}
static void RlFill(int sel) {
    g_rlFilling = true;
    SendMessageW(g_rlList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_rlList);
    for (size_t i = 0; i < g_rlItems.size(); ++i) {
        const RuleItem& r = g_rlItems[i];
        LVITEMW it = {};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        it.pszText = (LPWSTR)RuleKindName(r);
        int at = (int)SendMessageW(g_rlList, LVM_INSERTITEMW, 0, (LPARAM)&it);
        wstring t = (r.kind == 1 || r.kind == 3) ? L"(줄 전체)" : r.t.empty() ? L"(지움)" : r.t;
        ListView_SetItemText(g_rlList, at, 1, (LPWSTR)r.f.c_str());
        ListView_SetItemText(g_rlList, at, 2, (LPWSTR)t.c_str());
        ListView_SetCheckState(g_rlList, at, r.on);
    }
    if (sel >= 0 && sel < (int)g_rlItems.size()) {
        ListView_SetItemState(g_rlList, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(g_rlList, sel, FALSE);
    }
    SendMessageW(g_rlList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_rlList, nullptr, TRUE);
    g_rlFilling = false;
}
static int RlSel() { return (int)SendMessageW(g_rlList, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED); }
static bool RlFormRule(HWND owner, RuleItem& r) {
    wchar_t buf[2048];
    GetWindowTextW(g_rlFind, buf, 2048); r.f = buf;
    GetWindowTextW(g_rlRepl, buf, 2048); r.t = buf;
    bool rx = Checked(g_rlRegex), line = Checked(g_rlLine);
    r.kind = line ? (rx ? 3 : 1) : (rx ? 2 : 0);
    if (line) r.t.clear();
    while (!r.f.empty() && r.f.back() == L' ' && !rx) r.f.pop_back();
    if (r.f.empty()) { MessageBoxW(owner, L"찾을 말을 적어 주세요.", L"바꾸기·지우기 목록", MB_ICONINFORMATION); SetFocus(g_rlFind); return false; }
    if (!RuleStorable(r)) {
        MessageBoxW(owner, L"이 말은 규칙으로 저장할 수 없습니다.\n찾을 말·바꿀 말의 앞뒤 공백, #로 시작하는 말, => 가 든 말은 쓸 수 없습니다.", L"바꾸기·지우기 목록", MB_ICONINFORMATION);
        return false;
    }
    if (rx) {
        try { std::wregex re(r.f, std::regex::ECMAScript); }
        catch (...) { MessageBoxW(owner, L"정규식 문법이 맞지 않습니다. 다시 확인해 주세요.", L"바꾸기·지우기 목록", MB_ICONWARNING); SetFocus(g_rlFind); return false; }
    }
    r.on = true;
    return true;
}
static void RlFormFrom(const RuleItem& r) {
    SetWindowTextW(g_rlFind, r.f.c_str());
    SetWindowTextW(g_rlRepl, r.t.c_str());
    SetToggle(g_rlRegex, r.kind == 2 || r.kind == 3);
    SetToggle(g_rlLine, r.kind == 1 || r.kind == 3);
    EnableWindow(g_rlRepl, !(r.kind == 1 || r.kind == 3));
}
static void RlReadChecks() {
    for (size_t i = 0; i < g_rlItems.size(); ++i) g_rlItems[i].on = ListView_GetCheckState(g_rlList, (int)i) != 0;
}
static bool SaveRuleItems(const std::vector<RuleItem>& v, const std::vector<wstring>& comments, HWND owner) {
    wstring w = L"# 야문 클린리더 바꾸기·지우기 목록 (프로그램의 [바꾸기·지우기 목록]에서 고칠 수 있습니다)\r\n";
    for (auto& c : comments) w += c + L"\r\n";
    for (auto& r : v) w += RuleLine(r) + L"\r\n";
    std::string bytes = Encode(w, E_UTF8BOM, nullptr);
    if (!WriteAll(g_rulesPath, bytes)) {
        MessageBoxW(owner, (L"목록을 저장하지 못했습니다:\n" + g_rulesPath).c_str(), L"야문 클린리더", MB_ICONERROR);
        return false;
    }
    ParseRules(w);
    return true;
}
static void RlPresetMenu(HWND h, HWND anchor) {
    struct P { const wchar_t* name; int kind; const wchar_t* f; const wchar_t* t; };
    static const P ps[] = {
        {L"느낌표·물음표 여러 개를 하나로   (!!!! → !)", 2, L"([!?])\\1+", L"$1"},
        {L"ㅋㅋㅋ 길게 쓴 것 줄이기   (ㅋㅋㅋㅋㅋ → ㅋㅋ)", 2, L"ㅋ{3,}", L"ㅋㅋ"},
        {L"ㅎㅎㅎ 길게 쓴 것 줄이기   (ㅎㅎㅎㅎ → ㅎㅎ)", 2, L"ㅎ{3,}", L"ㅎㅎ"},
        {L"물결표 여러 개 줄이기   (~~~~ → ~~)", 2, L"~{3,}", L"~~"},
        {L"쪽 번호 줄 지우기   (- 12 -)", 3, L"^\\s*-\\s*\\d+\\s*-\\s*$", L""},
        {L"숫자만 있는 회차 줄을 제목으로   (12 화 → 제12화)", 2, L"^\\s*(\\d+)\\s*화\\s*$", L"제$1화"},
    };
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < (int)(sizeof(ps) / sizeof(ps[0])); ++i) AppendMenuW(m, MF_STRING, 1 + i, ps[i].name);
    RECT r; GetWindowRect(anchor, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom, 0, h, nullptr);
    DestroyMenu(m);
    if (cmd < 1) return;
    const P& p = ps[cmd - 1];
    RuleItem it; it.kind = p.kind; it.f = p.f; it.t = p.t; it.on = true;
    RlReadChecks();
    for (auto& x : g_rlItems) if (x.kind == it.kind && x.f == it.f && x.t == it.t) { SetWindowTextW(g_rlInfo, L"이미 목록에 있는 규칙입니다."); return; }
    g_rlItems.push_back(it);
    RlFill((int)g_rlItems.size() - 1);
    SetWindowTextW(g_rlInfo, L"규칙을 추가했습니다. [저장하고 적용]을 누르면 쓰입니다.");
}
static LRESULT CALLBACK RulesProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ACTIVATE) ApplyDialogTitle(wp, lp);
    switch (msg) {
    case WM_CREATE: {
        auto btn = [&](int id, const wchar_t* t) {
            HWND b = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)(INT_PTR)id, g_hInst, nullptr);
            SetWindowSubclass(b, BtnProc, 0, 0);
            return b;
        };
        auto lab = [&](int id, const wchar_t* t, HFONT f) {
            HWND s = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE, 0, 0, 10, 10, h, (HMENU)(INT_PTR)id, g_hInst, nullptr);
            SendMessageW(s, WM_SETFONT, (WPARAM)f, TRUE);
            return s;
        };
        auto edit = [&](int id) {
            HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, h, (HMENU)(INT_PTR)id, g_hInst, nullptr);
            SendMessageW(e, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
            return e;
        };
        lab(ID_RL_L1, L"찾을 말", g_uiFont);
        g_rlFind = edit(ID_RL_FIND);
        lab(ID_RL_L2, L"바꿀 말", g_uiFont);
        g_rlRepl = edit(ID_RL_REPL);
        g_rlRegex = btn(ID_RL_REGEX, L"정규식");
        g_rlLine = btn(ID_RL_LINE, L"이 말이 든 줄을 통째로 지우기");
        btn(ID_RL_ADD, L"목록에 추가");
        btn(ID_RL_EDIT, L"고른 규칙 고치기");
        btn(ID_RL_PRESET, L"자주 쓰는 규칙 ▼");
        g_rlList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL,
                                   0, 0, 10, 10, h, (HMENU)(INT_PTR)ID_RL_LIST, g_hInst, nullptr);
        SendMessageW(g_rlList, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES);
        SendMessageW(g_rlList, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
        ListView_SetBkColor(g_rlList, col::field); ListView_SetTextBkColor(g_rlList, col::field); ListView_SetTextColor(g_rlList, col::text);
        struct { const wchar_t* t; int w; } cols[] = {{L"하는 일", 150}, {L"찾을 말", 260}, {L"바꿀 말", 240}};
        for (int i = 0; i < 3; ++i) {
            LVCOLUMNW c = {}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)cols[i].t; c.cx = S(cols[i].w);
            SendMessageW(g_rlList, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
        }
        btn(ID_RL_UP, L"▲ 위로"); btn(ID_RL_DOWN, L"▼ 아래로"); btn(ID_RL_DEL, L"목록에서 빼기");
        btn(ID_RL_OK, L"저장하고 적용"); btn(ID_RL_CANCEL, L"취소");
        g_rlInfo = lab(ID_RL_INFO, L"", g_smallFont);
        lab(ID_RL_HELP, L"규칙은 정리할 때마다 위에서부터 차례로 자동 적용됩니다 (다른 파일에도).  체크를 끄면 쓰지 않고 남겨 둡니다.  바꿀 말을 비우면 찾은 말을 지웁니다.", g_smallFont);
        g_rlComments.clear();
        g_rlItems = RulesFromText(LoadRulesText(), &g_rlComments);
        RlFill(-1);
        return 0;
    }
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), p = S(14), lw = S(56), rh = S(28);
        int fw = (W - p * 2 - lw * 2 - S(16)) / 2;
        MoveWindow(GetDlgItem(h, ID_RL_L1), p, S(12), lw, rh, TRUE);
        MoveWindow(g_rlFind, p + lw, S(12), fw, rh, TRUE);
        MoveWindow(GetDlgItem(h, ID_RL_L2), p + lw + fw + S(16), S(12), lw, rh, TRUE);
        MoveWindow(g_rlRepl, p + lw * 2 + fw + S(16), S(12), W - p - (p + lw * 2 + fw + S(16)), rh, TRUE);
        int y = S(48), x = p + lw;
        auto place = [&](int id, int w) { MoveWindow(GetDlgItem(h, id), x, y, w, rh, TRUE); x += w + S(8); };
        place(ID_RL_REGEX, MeasureW(g_uiFont, L"정규식") + S(30));
        place(ID_RL_LINE, MeasureW(g_uiFont, L"이 말이 든 줄을 통째로 지우기") + S(30));
        x += S(8);
        place(ID_RL_ADD, MeasureW(g_btnFont, L"목록에 추가") + S(28));
        place(ID_RL_EDIT, MeasureW(g_btnFont, L"고른 규칙 고치기") + S(28));
        int pw = MeasureW(g_btnFont, L"자주 쓰는 규칙 ▼") + S(28);
        MoveWindow(GetDlgItem(h, ID_RL_PRESET), W - p - pw, y, pw, rh, TRUE);
        int ly = S(90), by = H - S(46);
        MoveWindow(GetDlgItem(h, ID_RL_HELP), p, ly, W - p * 2, S(20), TRUE);
        MoveWindow(g_rlList, p, ly + S(24), W - p * 2, by - S(10) - (ly + S(24)), TRUE);
        x = p;
        y = by;
        place(ID_RL_UP, S(84)); place(ID_RL_DOWN, S(90)); place(ID_RL_DEL, S(116));
        MoveWindow(g_rlInfo, x + S(4), by, W - p - S(244) - (x + S(4)), rh, TRUE);
        MoveWindow(GetDlgItem(h, ID_RL_OK), W - p - S(80) - S(8) - S(140), by, S(140), S(32), TRUE);
        MoveWindow(GetDlgItem(h, ID_RL_CANCEL), W - p - S(80), by, S(80), S(32), TRUE);
        return 0;
    }
    case WM_GETMINMAXINFO: { MINMAXINFO* mm = (MINMAXINFO*)lp; mm->ptMinTrackSize.x = S(820); mm->ptMinTrackSize.y = S(420); return 0; }
    case WM_DRAWITEM: DrawButton((const DRAWITEMSTRUCT*)lp); return TRUE;
    case WM_CTLCOLORSTATIC: {
        SetBkColor((HDC)wp, col::panel);
        int id = GetDlgCtrlID((HWND)lp);
        SetTextColor((HDC)wp, id == ID_RL_INFO ? col::okText : id == ID_RL_HELP ? col::sub : col::text);
        return (LRESULT)g_brPanel;
    }
    case WM_CTLCOLOREDIT: {
        SetBkColor((HDC)wp, col::field);
        SetTextColor((HDC)wp, col::text);
        return (LRESULT)g_brField;
    }
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lp;
        if (nh->idFrom == ID_RL_LIST && nh->code == LVN_ITEMCHANGED && !g_rlFilling) {
            NMLISTVIEW* nv = (NMLISTVIEW*)lp;
            if ((nv->uNewState & LVIS_SELECTED) && !(nv->uOldState & LVIS_SELECTED) && nv->iItem >= 0 && nv->iItem < (int)g_rlItems.size())
                RlFormFrom(g_rlItems[nv->iItem]);
        }
        break;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDCANCEL) { DestroyWindow(h); return 0; }
        if (id == IDOK) id = ID_RL_ADD;  // 입력 칸에서 Enter: 목록에 추가
        if (HIWORD(wp) != BN_CLICKED && id != ID_RL_ADD) break;
        switch (id) {
        case ID_RL_REGEX: SetToggle(g_rlRegex, !Checked(g_rlRegex)); return 0;
        case ID_RL_LINE: SetToggle(g_rlLine, !Checked(g_rlLine)); EnableWindow(g_rlRepl, !Checked(g_rlLine)); return 0;
        case ID_RL_ADD: {
            RuleItem r;
            if (!RlFormRule(h, r)) return 0;
            RlReadChecks();
            g_rlItems.push_back(r);
            RlFill((int)g_rlItems.size() - 1);
            SetWindowTextW(g_rlFind, L""); SetWindowTextW(g_rlRepl, L"");
            SetFocus(g_rlFind);
            SetWindowTextW(g_rlInfo, L"추가했습니다. [저장하고 적용]을 누르면 쓰입니다.");
            return 0;
        }
        case ID_RL_EDIT: {
            int s = RlSel();
            if (s < 0) { SetWindowTextW(g_rlInfo, L"목록에서 고칠 규칙을 먼저 고르세요."); return 0; }
            RuleItem r;
            if (!RlFormRule(h, r)) return 0;
            RlReadChecks();
            r.on = g_rlItems[s].on;
            g_rlItems[s] = r;
            RlFill(s);
            SetWindowTextW(g_rlInfo, L"고쳤습니다.");
            return 0;
        }
        case ID_RL_UP: case ID_RL_DOWN: {
            int s = RlSel();
            int t = s + (id == ID_RL_UP ? -1 : 1);
            if (s < 0 || t < 0 || t >= (int)g_rlItems.size()) return 0;
            RlReadChecks();
            std::swap(g_rlItems[s], g_rlItems[t]);
            RlFill(t);
            return 0;
        }
        case ID_RL_DEL: {
            int s = RlSel();
            if (s < 0) return 0;
            RlReadChecks();
            g_rlItems.erase(g_rlItems.begin() + s);
            RlFill(std::min(s, (int)g_rlItems.size() - 1));
            return 0;
        }
        case ID_RL_PRESET: RlPresetMenu(h, GetDlgItem(h, ID_RL_PRESET)); return 0;
        case ID_RL_OK: {
            RlReadChecks();
            if (!g_text.empty() && ResultOnlyEdits() &&
                MessageBoxW(h, L"저장하면 글을 다시 정리합니다.\n결과 칸에서 직접 고친 내용(바꾸기 포함)은 없어집니다. 계속할까요?", L"바꾸기·지우기 목록", MB_ICONQUESTION | MB_OKCANCEL) != IDOK)
                return 0;
            if (!SaveRuleItems(g_rlItems, g_rlComments, h)) return 0;
            if (!g_ruleErrors.empty())
                MessageBoxW(h, (L"다음 정규식은 문법이 맞지 않아 쓰지 않습니다:" + g_ruleErrors).c_str(), L"바꾸기·지우기 목록", MB_ICONWARNING);
            DestroyWindow(h);
            OptionChanged();
            InvalidateRect(g_hwnd, nullptr, FALSE);
            return 0;
        }
        case ID_RL_CANCEL: DestroyWindow(h); return 0;
        }
        break;
    }
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        EnableWindow(g_hwnd, TRUE);
        if (g_rpWnd) EnableWindow(g_rpWnd, TRUE);
        SetForegroundWindow(g_hwnd);
        g_rulesWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void OpenRules(const wstring& prefill = L"") {
    if (g_rulesWnd) { SetForegroundWindow(g_rulesWnd); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {sizeof(wc)};
        wc.lpfnWndProc = RulesProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(col::panel);
        wc.lpszClassName = L"TextTidyRules";
        wc.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        reg = true;
    }
    RECT mr; GetWindowRect(g_hwnd, &mr);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int w = std::min<int>(S(860), wa.right - wa.left), hh = std::min<int>(S(560), wa.bottom - wa.top);
    int x = (mr.left + mr.right - w) / 2, y = (mr.top + mr.bottom - hh) / 2;
    g_rulesWnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"TextTidyRules", L"바꾸기·지우기 목록", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
                                 x, y, w, hh, g_hwnd, nullptr, g_hInst, nullptr);
    if (!g_rulesWnd) {
        DWORD err = GetLastError();
        MessageBoxW(g_hwnd, (L"목록 창을 열지 못했습니다 (오류 " + std::to_wstring(err) + L")").c_str(), L"야문 클린리더", MB_ICONERROR);
        return;
    }
    SetClassLongPtrW(g_rulesWnd, GCLP_HBRBACKGROUND, (LONG_PTR)g_brPanel);
    ApplyTitleBar(g_rulesWnd);
    ApplyScrollTheme(g_rlList);
    if (!prefill.empty()) SetWindowTextW(g_rlFind, prefill.c_str());
    EnableWindow(g_hwnd, FALSE);
    if (g_rpWnd) EnableWindow(g_rpWnd, FALSE);  // 찾기·바꾸기 창에서 같은 목록을 따로 고치지 않도록
    ShowWindow(g_rulesWnd, SW_SHOW);
    SetFocus(g_rlFind);
}

// Search/replace is kept in the same C++ translation unit to preserve the
// existing Win32 state and callback linkage without changing behavior.
#include "search_replace.inc"
#include "tts.inc"  // 소리 내어 읽기 (v2.11.0)

// ---------------------------------------------------------------------------
// 정리 모드: 바뀐 곳 표시 (원본 칸 머리의 [바뀐 곳 표시])
//  - 원본 칸: 정리하며 지운 글자(쪽 번호·광고 줄·HTML 찌꺼기·괄호 한자 등)를 분홍 바탕으로
//  - 결과 칸: 원문과 달라진 글자(따옴표·말줄임표·전각 바꿈, 새로 넣은 * * * 등)를 연두 바탕으로
//  - 공백·줄바꿈은 셈하지 않음 (줄 합치기·나누기는 어디서나 일어나므로)
// 찾은 곳 표시와 같은 방식: 화면에 보이는 부분(앞뒤 한 화면 여유)만 칠하고, 저장하는 글·되돌리기 기록에는 남지 않음.
// 찾기 창이 열려 있는 동안 결과 칸은 찾은 곳 표시에 양보함.
struct ChgPane { HWND w = nullptr; long lo = -1, hi = -1; unsigned long long look = ~0ULL, res = ~0ULL; COLORREF col = 0; };
static ChgPane g_chgPane[2];
static std::vector<char> g_chgCov;               // 원문 글자마다 결과에 남았는지
static unsigned long long g_chgCovGen = ~0ULL;
static bool ChgOn() { return g_chkChg && Checked(g_chkChg) && !g_reading; }
static void ChgColors(COLORREF& del, COLORREF& chg) {
    COLORREF bg = col::editBg;
    double lum = (0.299 * GetRValue(bg) + 0.587 * GetGValue(bg) + 0.114 * GetBValue(bg)) / 255.0;
    if (lum < 0.45) { del = RGB(96, 44, 52); chg = RGB(30, 82, 58); }   // 어두운 테마
    else { del = RGB(255, 210, 214); chg = RGB(196, 236, 206); }       // 밝은 테마
}
static bool ChgReady(int k) {
    if (!ChgOn() || g_busy || g_loading || g_out.empty() || g_srcPending || g_srcStale) return false;
    if (g_srcToOut.size() != g_text.size() + 1 || g_outToSrc.size() != g_out.size()) return false;
    if (k == 1 && (g_dstDirty || g_rpWnd)) return false;  // 결과 칸을 직접 고쳤거나 찾기 창이 열려 있음
    return true;
}
static void ChgPaintPane(int k) {
    ChgPane& P = g_chgPane[k];
    HWND w = k ? g_dst : g_src;
    if (!w) return;
    if (P.w != w) { P.w = w; P.lo = P.hi = -1; }  // 글 칸을 새로 만듦: 칠한 것도 함께 없어짐
    const bool show = ChgReady(k);
    COLORREF del, chg; ChgColors(del, chg);
    const COLORREF c = k ? chg : del;
    long first = 0, last = 0;
    if (show) {
        RECT rc; GetClientRect(w, &rc);
        POINTL p0 = {0, 0}, p1 = {rc.right > 1 ? rc.right - 1 : 0, rc.bottom > 1 ? rc.bottom - 1 : 0};
        first = (long)SendMessageW(w, EM_CHARFROMPOS, 0, (LPARAM)&p0);
        last = (long)SendMessageW(w, EM_CHARFROMPOS, 0, (LPARAM)&p1);
        if (last < first) std::swap(first, last);
        if (P.lo >= 0 && first >= P.lo && last <= P.hi && P.look == g_lookGen && P.res == g_chgResGen && P.col == c) return;  // 그대로
    } else if (P.lo < 0) return;  // 칠한 것이 없음
    ITextDocument* doc = TomDocOf(w);
    if (!doc) return;
    bool ol = g_loading, os = g_syncing;
    g_loading = true; g_syncing = true;  // 바뀜·선택 알림 무시 (글은 그대로)
    {
        RoUnlock unlock(w);
        doc->Undo(tomSuspend, nullptr);
        if (P.lo >= 0) RpSetBack(doc, P.lo, P.hi, tomAutoColor);
        P.lo = P.hi = -1;
        if (show) {
            long span = std::max(800L, last - first);
            long lo = std::max(0L, first - span), hi = last + span;
            const CpConv& cv = k ? g_cvOut : g_cvSrc;
            size_t a = (size_t)cv.toIdx((int)lo), b = (size_t)cv.toIdx((int)hi);
            size_t shown = k ? (g_preview ? g_prevOutEnd : g_out.size()) : (g_preview ? g_prevSrcEnd : g_text.size());  // 큰 글은 앞부분만 보임
            if (b > shown) b = shown;
            rt::Runs runs;
            if (a < b) {
                if (k) rt::ChangedRuns(g_text, g_out, g_outToSrc, a, b, runs, 3000);
                else {
                    if (g_chgCovGen != g_chgResGen) { rt::CoveredMap(g_text.size(), g_outToSrc, g_chgCov); g_chgCovGen = g_chgResGen; }
                    rt::DeletedRuns(g_text, g_chgCov, a, b, runs, 3000);
                }
            }
            for (auto& r : runs) RpSetBack(doc, cv.toCp((int)r.first), cv.toCp((int)r.second), (long)c);
            P.lo = lo; P.hi = hi; P.look = g_lookGen; P.res = g_chgResGen; P.col = c;
        }
        doc->Undo(tomResume, nullptr);
    }
    doc->Release();
    g_loading = ol; g_syncing = os;
    if (k == 1 && g_rpWnd) g_rpMarkSerial = ~0ULL;  // 결과 칸 바탕을 지웠으면 찾은 곳 표시를 다시 칠하게 함
}
static void ChgTick() {
    if (!ChgOn()) { KillTimer(g_hwnd, TIMER_CHG); }
    ChgPaintPane(0);
    ChgPaintPane(1);
}
static void ChgClearAll() {  // 표시를 모두 지움 (끌 때, 읽기 모드로 갈 때)
    for (int k = 0; k < 2; ++k) {
        ChgPane& P = g_chgPane[k];
        HWND w = k ? g_dst : g_src;
        if (!w || P.w != w || P.lo < 0) { P.lo = P.hi = -1; continue; }
        ITextDocument* doc = TomDocOf(w);
        if (!doc) { P.lo = P.hi = -1; continue; }
        bool ol = g_loading, os = g_syncing;
        g_loading = true; g_syncing = true;
        { RoUnlock unlock(w); doc->Undo(tomSuspend, nullptr); RpSetBack(doc, P.lo, P.hi, tomAutoColor); doc->Undo(tomResume, nullptr); }
        doc->Release();
        g_loading = ol; g_syncing = os;
        P.lo = P.hi = -1;
    }
}
static void ChgModeSwitch(bool reading) {
    if (reading) { ChgClearAll(); KillTimer(g_hwnd, TIMER_CHG); }
    else if (g_chkChg && Checked(g_chkChg)) SetTimer(g_hwnd, TIMER_CHG, 120, nullptr);
}
static void ChgToggle() {
    bool on = !Checked(g_chkChg);
    SetToggle(g_chkChg, on);
    IniSet(L"chgmark", on ? 1 : 0);
    if (on) {
        if (!g_reading) SetTimer(g_hwnd, TIMER_CHG, 120, nullptr);
        SetStatus(L"바뀐 곳 표시: 원본 칸의 분홍 = 정리하며 지운 글자,  결과 칸의 연두 = 원문과 달라진 글자  (공백·줄바꿈은 표시하지 않음)");
    } else {
        KillTimer(g_hwnd, TIMER_CHG);
        ChgClearAll();
        SetStatus(L"바뀐 곳 표시를 껐습니다.");
    }
}

// ---------------------------------------------------------------------------
// 프로그램 정보 창
static HWND g_aboutWnd;
static void RethemeSubWindows() {  // 열려 있는 보조 창도 새 테마로
    if (g_rulesWnd && IsWindow(g_rulesWnd)) {
        SetClassLongPtrW(g_rulesWnd, GCLP_HBRBACKGROUND, (LONG_PTR)g_brPanel);
        ApplyTitleBar(g_rulesWnd);
        ListView_SetBkColor(g_rlList, col::field); ListView_SetTextBkColor(g_rlList, col::field); ListView_SetTextColor(g_rlList, col::text);
        ApplyScrollTheme(g_rlList);
        RedrawWindow(g_rulesWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    }
    if (g_bwWnd && IsWindow(g_bwWnd)) {
        ListView_SetBkColor(g_bwList, col::field); ListView_SetTextBkColor(g_bwList, col::field); ListView_SetTextColor(g_bwList, col::text);
        ApplyScrollTheme(g_bwList);
        ApplyCtlTheme((HWND)SendMessageW(g_bwList, LVM_GETHEADER, 0, 0), L"DarkMode_ItemsView");  // 목록 머리줄도 어둡게
        ApplyTitleBar(g_bwWnd);
        RedrawWindow(g_bwWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    }
    if (g_rpWnd && IsWindow(g_rpWnd)) {
        SetClassLongPtrW(g_rpWnd, GCLP_HBRBACKGROUND, (LONG_PTR)g_brPanel);
        ApplyTitleBar(g_rpWnd, true);
        for (HWND c : {g_rpFind, g_rpRepl}) ApplyCtlTheme(c, L"DarkMode_CFD");
        for (HWND c : {g_rpFindX, g_rpReplX}) ApplyScrollTheme(c);
        RpListTheme();
        RedrawWindow(g_rpWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    }
    if (g_aboutWnd && IsWindow(g_aboutWnd)) { ApplyTitleBar(g_aboutWnd); RedrawWindow(g_aboutWnd, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN); }
}
static LRESULT CALLBACK AboutProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ACTIVATE) ApplyDialogTitle(wp, lp);
    switch (msg) {
    case WM_CREATE: {
        HWND ok = CreateWindowExW(0, L"BUTTON", L"확인", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP, 0, 0, 10, 10, h,
                                  (HMENU)(INT_PTR)ID_ABOUT_OK, g_hInst, nullptr);
        SetWindowSubclass(ok, BtnProc, 0, 0);
        RECT rc; GetClientRect(h, &rc);
        MoveWindow(ok, rc.right - S(24) - S(96), rc.bottom - S(20) - S(34), S(96), S(34), FALSE);
        // 새 버전 확인: 공개 배포 페이지를 웹 브라우저로 엶 (프로그램이 직접 인터넷에 접속하지 않음)
        HWND up = CreateWindowExW(0, L"BUTTON", L"새 버전 확인", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP, 0, 0, 10, 10, h,
                                  (HMENU)(INT_PTR)ID_ABOUT_UPDATE, g_hInst, nullptr);
        SetWindowSubclass(up, BtnProc, 0, 0);
        MoveWindow(up, S(24), rc.bottom - S(20) - S(34), S(132), S(34), FALSE);
        SetFocus(ok);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        int W = rc.right, H = rc.bottom;
        HDC dc = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
        HGDIOBJ ob = SelectObject(dc, bmp);
        FillRect2(dc, rc, col::win);
        // 위쪽 옅은 띠
        RECT band = {0, 0, W, S(118)};
        FillRect2(dc, band, col::paneHead);
        RECT bl = {0, S(118), W, S(119)};
        FillRect2(dc, bl, col::panelLine);
        HICON ico = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, S(64), S(64), 0);
        if (ico) { DrawIconEx(dc, S(28), S(27), ico, S(64), S(64), 0, nullptr, DI_NORMAL); DestroyIcon(ico); }
        int x = S(110);
        RECT r1 = {x, S(30), W - S(20), S(62)};
        DrawTxt(dc, kAppName, r1, g_aboutTitle, col::text);
        RECT r2 = {x, S(64), W - S(20), S(86)};
        DrawTxt(dc, wstring(L"버전 ") + kVersion + L"   ·   " + kDate, r2, g_uiFont, col::sub);
        RECT r2b = {x, S(84), W - S(20), S(104)};
        DrawTxt(dc, L"Windows 7 이상  ·  설치 없이 실행", r2b, g_uiFont, col::sub);

        int y = S(138), lx = S(28), rw = W - S(56);
        auto para = [&](const wstring& t, HFONT f, COLORREF c, int gapAfter) {
            RECT m = {lx, y, lx + rw, y};
            HGDIOBJ o = SelectObject(dc, f);
            DrawTextW(dc, t.c_str(), (int)t.size(), &m, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
            SelectObject(dc, o);
            RECT d = {lx, y, lx + rw, m.bottom};
            DrawTxt(dc, t, d, f, c, DT_WORDBREAK | DT_NOPREFIX);
            y = m.bottom + gapAfter;
        };
        para(L"흐트러진 텍스트 파일(EPUB 전자책 포함)의 문단을 읽기 좋게 정리하는 프로그램입니다. "
             L"옛 모바일용 고정폭 글, 한 줄로 이어진 글, 쓸데없이 많은 줄바꿈, "
             L"공백·문장부호·특수문자 문제를 자동으로 찾아 정리하고, 정리한 글은 읽기 모드에서 편하게 읽거나 AI 음성으로 듣고, mp3로 저장할 수 있습니다.", g_uiFont, col::text, S(16));
        // 제작 정보 (라벨 / 값)
        auto kv = [&](const wchar_t* k, const wstring& v) {
            RECT kr = {lx, y, lx + S(72), y + S(22)};
            DrawTxt(dc, k, kr, g_uiFont, col::sub);
            RECT vr = {lx + S(72), y, lx + rw, y + S(22)};
            DrawTxt(dc, v, vr, g_uiFont, col::text);
            y += S(22);
        };
        kv(L"제작", L"야문 짱  &  Claude  (협동작)");
        kv(L"버전", wstring(kVersion) + L"  (" + kDate + L")");
        kv(L"빌드", BuildDisplay());
        kv(L"라이선스", L"MIT License (무료)");
        {   // 고급 설정: 바꾼 것이 있으면 이름을 보여 줌 (결과가 다르게 나올 때 원인을 바로 알 수 있게)
            std::vector<wstring> ch = AdvChanged(false);
            wstring v = L"기본값";
            if (!ch.empty()) { v = L"바꿈 — "; for (size_t i = 0; i < ch.size(); ++i) v += (i ? L", " : L"") + ch[i]; }
            kv(L"고급 설정", v);
        }
        y += S(14);
        RECT sep = {lx, y, lx + rw, y + 1};
        FillRect2(dc, sep, col::panelLine);
        y += S(12);
        para(L"이 프로그램은 누구나 무료로 사용할 수 있습니다. "
             L"원본 파일은 수정하지 않고 '_정리.txt'로 따로 저장하지만, 중요한 파일은 미리 백업해 두시기 바랍니다. "
             L"이 프로그램은 있는 그대로 제공되며, 사용으로 인해 생긴 문제에 대해 제작자는 책임지지 않습니다.",
             g_smallFont, col::sub, S(10));
        para(L"Copyright © 2026 야문 짱. MIT License.", g_smallFont, col::sub, 0);

        BitBlt(hdc, 0, 0, W, H, dc, 0, 0, SRCCOPY);
        SelectObject(dc, ob);
        DeleteObject(bmp);
        DeleteDC(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DRAWITEM:
        DrawButton((const DRAWITEMSTRUCT*)lp);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_ABOUT_OK) { DestroyWindow(h); return 0; }
        if (LOWORD(wp) == ID_ABOUT_UPDATE) {
            ShellExecuteW(h, L"open", kReleasesUrl, nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        EnableWindow(g_hwnd, TRUE);
        SetForegroundWindow(g_hwnd);
        g_aboutWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void OpenAbout() {
    if (g_aboutWnd) { SetForegroundWindow(g_aboutWnd); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {sizeof(wc)};
        wc.lpfnWndProc = AboutProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"YamoonAbout";
        wc.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        reg = true;
    }
    RECT cr = {0, 0, S(480), S(490)};  // v2.6.0: 고급 설정 줄만큼 높임
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectEx(&cr, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = cr.right - cr.left, hh = cr.bottom - cr.top;
    RECT mr; GetWindowRect(g_hwnd, &mr);
    int x = (mr.left + mr.right - w) / 2, y = (mr.top + mr.bottom - hh) / 2;
    g_aboutWnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"YamoonAbout", (wstring(kAppName) + L" 정보").c_str(), style,
                                 x, y, w, hh, g_hwnd, nullptr, g_hInst, nullptr);
    if (!g_aboutWnd) return;
    ApplyTitleBar(g_aboutWnd);
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(g_aboutWnd, SW_SHOW);
}

static void ClearAll();
static void CopyResult();
// [붙여넣기]·[지우기]로 바꾸거나 비운 글을 바로 뒤 Ctrl+Z로 한 번 되돌리기 (v2.5.6)
// 파일이었으면 그 파일(합친 글이면 그 파일들)을 다시 열고(읽던 곳·인코딩 그대로), 붙여넣은 글이었으면 그 글을 다시 정리.
// 그 뒤 다른 글을 열거나 원본·결과 칸을 고치면 되돌리지 않음
static void DocUndoSnap() {
    g_docUndo = DocUndo();
    if (g_text.empty()) return;
    g_docUndo.path = g_path;
    g_docUndo.files = g_mergeFiles;
    g_docUndo.enc = g_enc;
    if (g_mergeFiles.empty() && g_path.empty()) g_docUndo.text = g_text;  // 붙여넣은 글: 원문을 들고 있음
}
static bool DocUndoRestore() {
    if (!g_docUndo.armed || g_busy) return false;
    DocUndo d = g_docUndo;
    g_docUndo = DocUndo();
    if (!d.files.empty()) LoadMerged(d.files, g_hwnd);
    else if (!d.path.empty()) LoadFile(d.path);
    else if (!d.text.empty()) {
        g_text = d.text;
        g_enc = d.enc;
        g_epub = false;
        g_path.clear(); g_mergeFiles.clear(); g_mergeBounds.clear(); g_lastSaved.clear();
        ForgetSaved();
        ShowSource();
        UpdateTitle();
        Reprocess();
        AfterTextChange();
    } else return false;
    SetStatus(L"[붙여넣기]·[지우기] 전의 글로 되돌렸습니다.");
    return true;
}
// 지금 글을 버리는 동작 전에 확인 (글이 없으면 묻지 않음). 저장하지 않은 고친 내용이 있으면 저장할지 묻고,
// 없으면 [예]/[아니요]로 묻되 기본은 [아니요] (Enter를 잘못 눌러도 지워지지 않게)
static bool AskReplaceDoc(const wchar_t* what) {
    wstring name = !g_path.empty() ? L"(" + FileName(g_path) + L")" : wstring();
    wstring m = L"지금 연 글" + name + L"을 " + what + L"?\n\n바로 뒤에 Ctrl+Z를 누르면 되돌릴 수 있습니다.";
    return MessageBoxW(g_hwnd, m.c_str(), L"야문 클린리더", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
}
static void PasteAsSource();
// [붙여넣기] 단추·오른쪽 단추 메뉴: 확인한 뒤 클립보드 글로 바꿈
static void PasteAsSourceAsk() {
    if (g_busy) return;
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) { SetStatus(L"클립보드에 글이 없습니다."); return; }
    if (!g_text.empty()) {
        if (HasUnsavedEdits()) { if (!ConfirmLeave(L"붙여넣은 글로 바꿈")) return; }
        else if (!AskReplaceDoc(L"비우고 클립보드 글로 바꿀까요")) return;
    }
    PasteAsSource();
}
static void PasteAsSource() {
    if (!OpenClipboard(g_hwnd)) return;
    HANDLE hd = GetClipboardData(CF_UNICODETEXT);
    wstring w;
    if (hd) {
        const wchar_t* p = (const wchar_t*)GlobalLock(hd);
        if (p) { w = p; GlobalUnlock(hd); }
    }
    CloseClipboard();
    if (w.empty()) return;
    DocUndoSnap();
    g_text = NormalizeNL(WToU32(w.data(), w.size()));
    g_enc = E_UTF8BOM;
    g_epub = false;
    g_path.clear();
    g_mergeFiles.clear();
    g_mergeBounds.clear();
    g_lastSaved.clear();
    ForgetSaved();
    ShowSource();
    UpdateTitle();
    Reprocess();
    AfterTextChange();
    g_docUndo.armed = !g_docUndo.path.empty() || !g_docUndo.files.empty() || !g_docUndo.text.empty();
    SetStatus(g_docUndo.armed ? L"붙여넣은 글을 정리했습니다. 저장하면 파일 이름을 묻습니다.   (되돌리기: Ctrl+Z)"
                              : L"붙여넣은 글을 정리했습니다. 저장하면 파일 이름을 묻습니다.");
    SetFocus(g_reading ? g_dst : g_src);
}

// 원본·결과 칸 비우기 (처음 상태)
static void ClearAll() {
    if (g_busy) return;
    if (!g_text.empty()) {
        if (HasUnsavedEdits()) { if (!ConfirmLeave(L"비움")) return; }
        else if (!AskReplaceDoc(L"비울까요")) return;
    }
    DocUndoSnap();
    SaveReadPos();
    g_posPath.clear();
    ForgetSaved();
    g_newDoc = true;
    g_text.clear(); g_out.clear(); g_outToSrc.clear(); g_srcToOut.clear();
    g_path.clear(); g_mergeFiles.clear(); g_mergeBounds.clear(); g_lastSaved.clear();
    g_preview = false;
    g_epub = false;
    g_readEdit = false; g_editPending = false;
    g_srcEdited = false; g_resultOnly = false;
    if (g_btnEdit) InvalidateRect(g_btnEdit, nullptr, FALSE);
    SendMessageW(g_src, EM_SETREADONLY, FALSE, 0);
    SendMessageW(g_dst, EM_SETREADONLY, g_reading ? TRUE : FALSE, 0);
    SetRichText(g_src, L"");
    SetRichText(g_dst, L"");
    g_srcStale = false;
    g_dstDirty = false; g_srcPending = false;
    g_metaSrc.clear(); g_metaDst.clear(); g_sizeText.clear(); g_chips.clear();
    UpdateTitle();
    AfterTextChange();
    Layout();
    InvalidateRect(g_hwnd, nullptr, FALSE);
    g_docUndo.armed = !g_docUndo.path.empty() || !g_docUndo.files.empty() || !g_docUndo.text.empty();
    SetStatus(g_docUndo.armed ? L"원본과 결과를 비웠습니다. 새 글을 붙여넣거나 파일을 여세요.   (되돌리기: Ctrl+Z)"
                              : L"원본과 결과를 비웠습니다. 새 글을 붙여넣거나 파일을 여세요.");
    SetFocus(g_reading ? g_dst : g_src);
}
// 정리 결과 전체를 클립보드로 (큰 파일도 전체)
static void CopyResult() {
    if (g_text.empty() || g_busy) return;
    EditCommit();
    wstring w = (g_preview || !g_dstDirty) ? U32ToW(g_out, true) : GetRichText(g_dst);
    if (SplitMode() != 2)
        while (!w.empty() && (w.back() == L'\n' || w.back() == L'\r')) w.pop_back();
    if (!PutClipboardText(g_hwnd, w)) return;
    SetStatus(L"정리 결과를 모두 복사했습니다. 원하는 곳에 붙여넣으세요.");
    g_statusOk = true;
    InvalidateRect(g_hwnd, &g_rcStatus, FALSE);
}
// 글 칸 오른쪽 단추 메뉴
static void ShowEditMenu(HWND ed, LPARAM lp) {
    bool src = ed == g_src;
    bool ro = (g_reading && ed == g_dst) ? !g_readEdit : g_preview;  // 읽기 모드 결과 칸은 수정 모드에서만 고칠 수 있음
    CHARRANGE cr; SendMessageW(ed, EM_EXGETSEL, 0, (LPARAM)&cr);
    bool sel = cr.cpMax > cr.cpMin;
    bool clip = IsClipboardFormatAvailable(CF_UNICODETEXT) != 0;
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | ((sel && !ro) ? 0 : MF_GRAYED), ID_M_CUT, L"잘라내기\tCtrl+X");
    AppendMenuW(m, MF_STRING | (sel ? 0 : MF_GRAYED), ID_M_COPY, L"복사\tCtrl+C");
    AppendMenuW(m, MF_STRING | ((clip && !ro) ? 0 : MF_GRAYED), ID_M_PASTE, L"붙여넣기\tCtrl+V");
    AppendMenuW(m, MF_STRING, ID_M_SELALL, L"모두 선택\tCtrl+A");
    if (!src) AppendMenuW(m, MF_STRING | (g_text.empty() ? MF_GRAYED : 0), ID_REPLACE, L"찾기·바꾸기…\tCtrl+H");
    if (!src && g_reading) AppendMenuW(m, MF_STRING | (g_text.empty() || g_readEdit || g_ttsDl >= 0 || g_ttsSv >= 0 ? MF_GRAYED : 0), ID_TTS, L"여기부터 소리 내어 읽기");
    if (!src && g_reading) AppendMenuW(m, MF_STRING | (!sel || g_text.empty() || g_busy || g_ttsDl >= 0 || g_ttsSv >= 0 ? MF_GRAYED : 0), ID_M_SAVESEL, L"선택한 부분 mp3로 저장…");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    if (src) AppendMenuW(m, MF_STRING | (clip ? 0 : MF_GRAYED), ID_PASTE, L"클립보드 글로 바꿔서 정리");
    else AppendMenuW(m, MF_STRING | (g_text.empty() ? MF_GRAYED : 0), ID_COPYALL, L"정리 결과 모두 복사");
    AppendMenuW(m, MF_STRING | (g_text.empty() ? MF_GRAYED : 0), ID_CLEAR, L"원본·결과 비우기");
    POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    if (pt.x == -1 && pt.y == -1) { RECT r; GetWindowRect(ed, &r); pt.x = r.left + S(20); pt.y = r.top + S(20); }
    SetFocus(ed);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hwnd, nullptr);
    DestroyMenu(m);
    switch (cmd) {
        case ID_M_CUT: SendMessageW(ed, WM_CUT, 0, 0); break;
        case ID_M_COPY: SendMessageW(ed, WM_COPY, 0, 0); break;
        case ID_M_PASTE: SendMessageW(ed, EM_PASTESPECIAL, CF_UNICODETEXT, 0); break;
        case ID_M_SELALL: SendMessageW(ed, EM_SETSEL, 0, -1); break;
        case ID_PASTE: PasteAsSourceAsk(); break;
        case ID_COPYALL: CopyResult(); break;
        case ID_REPLACE: OpenReplace(); break;
        case ID_TTS: {
            POINT cp = pt; ScreenToClient(ed, &cp);
            POINTL pl = {cp.x, cp.y};
            TtsStart((long)SendMessageW(ed, EM_CHARFROMPOS, 0, (LPARAM)&pl));
            break;
        }
        case ID_M_SAVESEL: if (TtsInstalled()) TsvMenu(0); else TtsAsk(); break;  // 선택한 부분만 음성 파일로 (읽기 · 수정 모드)
        case ID_CLEAR: ClearAll(); break;
    }
}

// ---------------------------------------------------------------------------
static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ACTIVATE) ApplyDialogTitle(wp, lp);
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = h;
        ApplyTitleBar(h);
        CreateUI();
        if (!g_advWarn.empty()) PostMessageW(h, WM_APP_ADVWARN, 0, 0);  // 상태줄은 곧 다른 안내로 바뀌므로 창이 뜬 뒤 확인 창으로
        DragAcceptFiles(h, TRUE);
        Layout();
        SetStatus(L"파일을 끌어다 놓거나 [열기]를 누르세요. 원본 칸에 글을 붙여넣어도 됩니다.");
        return 0;
    }
    case WM_SIZE:
        Layout();
        InvalidateRect(h, nullptr, FALSE);
        if (g_busyShown) { if (wp == SIZE_MINIMIZED) ShowWindow(g_busyWnd, SW_HIDE); else { BusyPlace(); ShowWindow(g_busyWnd, SW_SHOWNOACTIVATE); } }
        return 0;
    case WM_MOVE:
        if (g_busyShown) BusyPlace();
        if (g_scrMs > 0) ScrPlace();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = S(1050);
        mm->ptMinTrackSize.y = S(500);
        {   // 옵션 칸(정리)·보기 설정 줄(읽기)이 두 줄로 바뀌지 않는 폭까지만 줄어들게
            int needClient = std::max(g_panelNeedW, g_viewNeedW);
            RECT r = {0, 0, needClient, 100};
            AdjustWindowRectEx(&r, (DWORD)GetWindowLongW(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongW(h, GWL_EXSTYLE));
            if (needClient > 0 && r.right - r.left > mm->ptMinTrackSize.x) mm->ptMinTrackSize.x = r.right - r.left;
        }
        {   // 화면(작업 영역)보다 크게 요구하지 않음 — 좁은 화면 + 높은 배율 대비
            RECT wa;
            if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) {
                if (mm->ptMinTrackSize.x > wa.right - wa.left) mm->ptMinTrackSize.x = wa.right - wa.left;
                if (mm->ptMinTrackSize.y > wa.bottom - wa.top) mm->ptMinTrackSize.y = wa.bottom - wa.top;
            }
        }
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        Paint(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* m = (MEASUREITEMSTRUCT*)lp;
        if (m->CtlType == ODT_COMBOBOX) { m->itemHeight = (m->itemID == (UINT)-1) ? S(20) : S(24); return TRUE; }  // 닫힌 칸 20 + 테두리 = 26
        break;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT* d = (const DRAWITEMSTRUCT*)lp;
        if (d->CtlType == ODT_COMBOBOX) DrawComboItem(d);
        else DrawButton(d);
        return TRUE;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, col::field);
        SetTextColor(dc, col::text);
        return (LRESULT)g_brField;
    }
    case WM_CTLCOLORSTATIC: {  // 주 창의 읽기 전용·비활성 칸 바탕 (v2.6.0부터 주 창에는 이런 칸이 없지만, 생기면 테마에 맞게)
        HDC dc = (HDC)wp;
        SetBkColor(dc, col::fieldDis);
        SetTextColor(dc, col::faint);
        return (LRESULT)g_brFieldDis;
    }
    case WM_ACTIVATEAPP:
        if (!wp) HideTip();  // 다른 프로그램으로 가면 풍선 도움말을 닫음
        break;
    case WM_SETTINGCHANGE:
        if (g_themeMode == 0 && lp && lstrcmpiW((const wchar_t*)lp, L"ImmersiveColorSet") == 0 && SystemDark() != g_dark) SetTheme(0);
        break;
    case WM_DROPFILES:
        HandleDrop((HDROP)wp);
        DragFinish((HDROP)wp);
        AfterTextChange();
        return 0;
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lp;
        if (nh->code == EN_DROPFILES && (nh->idFrom == ID_SRC || nh->idFrom == ID_DST)) {
            ENDROPFILES* ed = (ENDROPFILES*)lp;
            HandleDrop((HDROP)ed->hDrop);
            AfterTextChange();
            return 0;
        }
        if (nh->code == EN_SELCHANGE && !g_syncing) {
            SELCHANGE* sc = (SELCHANGE*)lp;
            if (nh->idFrom == ID_SRC && GetFocus() == g_src) SyncFromSrc(sc->chrg);
            else if (nh->idFrom == ID_DST && GetFocus() == g_dst) SyncFromDst(sc->chrg);
        }
        break;
    }
    case WM_CONTEXTMENU:
        if ((HWND)wp == g_src || (HWND)wp == g_dst) { ShowEditMenu((HWND)wp, lp); return 0; }
        break;
#ifdef MEASURE
    case WM_APP_MEAS:
        meas::Finish();
        return 0;
#endif
    case WM_APP_TTS:
        TtsOnMsg((TtsMsg*)lp);
        return 0;
    case WM_APP_PROCDONE:
        OnProcDone((ProcJob*)lp);
        return 0;
    case WM_TIMER:
#ifdef MEASURE
        if (wp == 77) { meas::Tick(); return 0; }
#endif
        if (wp == TIMER_READ) {  // 읽기 모드: 읽은 곳 %
            ChapEmphTick();  // 회차 제목 강조 (v2.5.8: 보이는 부분만)
            int p = ReadPercent();
            if (p != g_readPct) {
                g_readPct = p; InvalidateRect(h, g_fullscreen ? &g_rcDstHead : &g_rcStatus, FALSE);
                // v2.4.6: 읽던 곳은 닫을 때만 기록해, 정전·강제 종료 때는 처음부터 다시 찾아야 했음 — 읽는 중에도 1분에 한 번 기록
                static DWORD lastPosSave = 0;
                DWORD now = GetTickCount();
                if (now - lastPosSave >= 60000) { lastPosSave = now; SaveReadPos(); }
            }
            return 0;
        }
        if (wp == TIMER_CHG) { ChgTick(); return 0; }    // 바뀐 곳 표시 (정리 모드)
        if (wp == TIMER_BUSY) { BusyTick(); return 0; }  // 큰 글 정리 중 안내
        if (wp == TIMER_TTS) { TtsTick(); return 0; }    // 소리 내어 읽기
        if (wp == TIMER_TTSDL) { TtsDownTick(); return 0; }
        if (wp == TIMER_TTSSAVE) { TsvTick(); return 0; }  // 음성 파일로 저장
        if (wp == TIMER_AUTO) { AutoTick(); return 0; }  // 자동 넘김 (읽기 모드)
        KillTimer(h, wp);
        if (wp == TIMER_TTSIDLE) { if (!g_ttsOn) TtsWorkerStop(); return 0; }  // 읽지 않은 지 2분: 음성 프로세스를 끔
        if (wp == TIMER_SAVED) { g_savedFlash = false; InvalidateRect(g_btnSave, nullptr, FALSE); return 0; }
        if (wp == TIMER_SRC) {
            if (g_srcStale) { g_srcPending = false; return 0; }  // 원본 칸을 새 원본으로 다시 채울 참 (지금 칸 글은 쓰지 않음)
            EditCommit();  // 결과 칸에서 고친 글을 먼저 정리 결과로 (원본 칸 글은 그대로)
            wstring w = GetRichText(g_src);
            g_text = NormalizeNL(WToU32(w.data(), w.size()));
            g_srcEdited = true;  // 원본 칸을 직접 고침: 저장하지 않고 닫으면 물음
            g_mergeBounds.clear();  // 직접 고치면 파일 경계를 알 수 없으므로 한 글로 정리
            g_srcPending = false;
            // v2.4.6: 원본 칸을 고치면 결과를 다시 정리하므로, 결과 창에서 고친(저장하지 않은) 내용이 있으면 먼저 물음.
            // [취소]하면 결과는 그대로 두고, 원본 칸 수정은 다음 정리(옵션 변경 등) 때 함께 반영됨.
            if (g_resultOnly && g_dstDirty && HasUnsavedEdits()) {
                if (g_srcHoldHash != TextHash(ResultText())) {
                    if (MessageBoxW(h, L"원본 칸을 고치면 결과를 다시 정리해, 결과 창에서 직접 고친(저장하지 않은) 내용이 사라집니다.\n계속할까요?\n\n"
                                       L"취소를 누르면 결과 창은 그대로 두고, 원본 칸 수정은 다음에 다시 정리할 때 반영됩니다.",
                                    L"야문 클린리더", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) {
                        g_srcHoldHash = TextHash(ResultText());
                        SetStatus(L"결과 창의 고친 내용을 지키려고 원본 칸 수정을 아직 반영하지 않았습니다.");
                        AfterTextChange();
                        return 0;
                    }
                } else {
                    AfterTextChange();
                    return 0;  // 이미 [취소]함: 같은 결과 창 내용이면 다시 묻지 않음
                }
            }
            g_srcHoldHash = 0;
            Reprocess();
            AfterTextChange();
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (lp && (code == CBN_DROPDOWN || code == CBN_CLOSEUP)) InvalidateRect((HWND)lp, nullptr, FALSE);
        if (code == CBN_DROPDOWN) HideTip();  // 펼친 목록 위에 풍선 도움말이 겹치지 않게
        switch (id) {
        case ID_OPEN: DoOpen(); AfterTextChange(); return 0;
        case ID_RECENT: if (SwallowMenuReclick((HWND)lp)) return 0; ShowRecentMenu(g_btnOpen, g_btnRecent); AfterTextChange(); return 0;
        case ID_THEME: if (SwallowMenuReclick((HWND)lp)) return 0; ShowThemeMenu(g_btnTheme); return 0;
        case ID_SAVE: DoSave(); return 0;
        case ID_SAVEAS: if (!g_text.empty()) DoSaveAs(); return 0;
        case ID_BATCH: DoBatchDialog(); AfterTextChange(); return 0;
        case ID_PASTE: PasteAsSourceAsk(); return 0;
        case ID_CLEAR: ClearAll(); return 0;
        case ID_COPYALL: CopyResult(); return 0;
        case ID_READ: SetReading(true); return 0;
        case ID_RTOC: if (SwallowMenuReclick((HWND)lp)) return 0; if (g_reading) ShowTocMenu(g_btnToc); return 0;
        case ID_RFIND: OpenReplace(); return 0;  // 정리·읽기 모드 모두 같은 찾기·바꾸기 창
        case ID_REPLACE: OpenReplace(); return 0;
        case ID_RMARK: if (SwallowMenuReclick((HWND)lp)) return 0; if (g_reading) ShowMarkMenu(g_btnMark); return 0;
        case ID_RAUTO:
            if (SwallowMenuReclick((HWND)lp)) return 0;
            if (g_readEdit) { SetStatus(L"수정 모드에서는 자동 넘김을 쓸 수 없습니다. [수정]을 끈 뒤 쓰세요."); SetFocus(g_dst); return 0; }
            if (g_reading) ShowAutoMenu(g_btnAuto);
            return 0;
        case ID_RSCROLL: case ID_RSCRSET:
            if (id == ID_RSCRSET && SwallowMenuReclick((HWND)lp)) return 0;
            if (g_readEdit) { SetStatus(L"수정 모드에서는 자동 스크롤을 쓸 수 없습니다. [수정]을 끈 뒤 쓰세요."); SetFocus(g_dst); return 0; }
            if (!g_reading) return 0;
            if (id == ID_RSCROLL) ScrToggle(); else ShowScrMenu(g_btnScroll, g_btnScrSet);
            return 0;
        case ID_TTS: case ID_TTSSET:
            if (id == ID_TTSSET && SwallowMenuReclick((HWND)lp)) return 0;
            if (g_readEdit) { SetStatus(L"수정 모드에서는 소리 내어 읽기를 쓸 수 없습니다. [수정]을 끈 뒤 쓰세요."); SetFocus(g_dst); return 0; }
            if (!g_reading) { SetStatus(L"소리 내어 읽기는 읽기 모드에서 쓸 수 있습니다."); return 0; }
            if (id == ID_TTS) TtsToggle(); else ShowTtsMenu(g_btnTts, g_btnTtsSet);
            return 0;
        case ID_REDIT: if (g_reading) SetReadEdit(!g_readEdit); return 0;
        case ID_VINDENT:
            g_vIndent = !g_vIndent;
            InvalidateRect(g_btnVIndent, nullptr, FALSE);
            SaveView();
            ApplyView(false, true);
            SetFocus(g_dst);
            return 0;
        case ID_CHG:
            if (code == BN_CLICKED || code == BN_DOUBLECLICKED) ChgToggle();
            return 0;
        case ID_MARK_ADD: AddMark(); return 0;
        case ID_RFULL: SetFullscreen(!g_fullscreen); return 0;
        case ID_SIZE_UP: if (g_reading) StepFontSize(1); return 0;
        case ID_SIZE_DOWN: if (g_reading) StepFontSize(-1); return 0;
        case ID_MODE_TIDY: SetReading(false); return 0;
        case ID_VRESET:  // 보기 설정을 처음 상태로
            if (MessageBoxW(h, L"읽기 모드의 글꼴·크기·굵게·색·줄 간격·여백·들여쓰기를 처음 상태로 되돌릴까요?", L"보기 초기화",
                            MB_OKCANCEL | MB_ICONQUESTION) != IDOK) { SetFocus(g_dst); return 0; }
            {
                const wchar_t* defFont = L"맑은 고딕";
                auto it = std::find(g_fontNames.begin(), g_fontNames.end(), wstring(defFont));
                if (it == g_fontNames.end()) { g_fontNames.push_back(defFont); SendMessageW(g_cbVFont, CB_ADDSTRING, 0, (LPARAM)defFont); it = g_fontNames.end() - 1; }
                g_vFont = defFont; g_vSize = 11; g_vColor = 0; g_vLine = 1; g_vMargin = 1; g_vBold = false; g_vIndent = false;
                InvalidateRect(g_btnVBold, nullptr, FALSE);
                InvalidateRect(g_btnVIndent, nullptr, FALSE);
                SendMessageW(g_cbVFont, CB_SETCURSEL, (WPARAM)(it - g_fontNames.begin()), 0);
                int si = 0;
                for (int i = 0; i < (int)(sizeof(kSizes) / sizeof(*kSizes)); ++i) if (kSizes[i] == 11) si = i;
                SendMessageW(g_cbVSize, CB_SETCURSEL, si, 0);
                SendMessageW(g_cbVColor, CB_SETCURSEL, 0, 0);
                SendMessageW(g_cbVLine, CB_SETCURSEL, 1, 0);
                SendMessageW(g_cbVMargin, CB_SETCURSEL, 1, 0);
                SaveView();
                ApplyView(true, true);
                SetStatus(L"보기 설정을 처음 상태로 되돌렸습니다.");
            }
            SetFocus(g_dst);
            return 0;
        case ID_VBOLD:
            g_vBold = !g_vBold;
            InvalidateRect(g_btnVBold, nullptr, FALSE);
            SaveView();
            ApplyView(true, true);
            SetFocus(g_dst);
            return 0;
        case ID_VFG: PickViewColor(true); SetFocus(g_dst); return 0;
        case ID_VBG: PickViewColor(false); SetFocus(g_dst); return 0;
        case ID_VFONT: case ID_VSIZE: case ID_VCOLOR: case ID_VLINE: case ID_VMARGIN:
            if (code == CBN_SELCHANGE) {
                int sel = CbSel((HWND)lp);
                bool fontChanged = false;
                if (id == ID_VFONT && sel >= 0 && sel < (int)g_fontNames.size()) { g_vFont = g_fontNames[sel]; fontChanged = true; }
                if (id == ID_VSIZE && sel >= 0 && sel < (int)(sizeof(kSizes) / sizeof(*kSizes))) { g_vSize = kSizes[sel]; fontChanged = true; }
                if (id == ID_VCOLOR) g_vColor = sel;
                if (id == ID_VLINE) g_vLine = sel;
                if (id == ID_VMARGIN) g_vMargin = sel;
                SaveView();
                ApplyView(fontChanged, id == ID_VLINE);
                SetFocus(g_dst);
            }
            return 0;
        case ID_ABOUT: OpenAbout(); return 0;
        case ID_FOLD:
            g_fold = !g_fold;
            Layout();  // [접기] / [옵션 펼치기] 글자도 Layout에서 바꿈
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case ID_RESET: {
            int scope = AskResetScope(h);
            if (scope == 0) return 0;
            if (!ConfirmDiscardEdits()) return 0;
            if (scope == 2) ResetAdvSettings();
            ResetOptions();
            if (scope == 2) SetStatus(L"옵션과 고급 설정을 처음 상태로 되돌렸습니다.");
            return 0;
        }
        case ID_SETTINGS:
            OpenAdvSettings();
            return 0;
        case ID_READENC:
            if (code == CBN_SELCHANGE) {
                HWND cb = (HWND)lp;
                if (CbSel(cb) == CbApplied(cb)) return 0;
                if (!g_path.empty() && !ConfirmDiscardEdits()) { CbRevert(cb); return 0; }  // 취소: 읽기 인코딩도 그대로
                CbRemember(cb);
                g_forceEnc = ReadEncForceOf(CbSel(g_cbReadEnc));
                if (!g_path.empty()) Reload();
            }
            return 0;
        case ID_RESTORE:
            if(code==BN_CLICKED||code==BN_DOUBLECLICKED){
                if(!ConfirmDiscardEdits())return 0;
                SetToggle(g_chkRestore,!Checked(g_chkRestore));UpdateRestoreControls();Layout();OptionChanged();
            }
            return 0;
        case ID_BLANK: case ID_JOIN: case ID_SPACE: case ID_SPLIT: case ID_PARASEP: case ID_SCENE: case ID_INDENT: case ID_QUOTE: case ID_ELLIPSIS: case ID_TITLE:
            if(ReadRestoreMode()!=paragraph_restore::Mode::Off)return 0;
            if (code == CBN_SELCHANGE) {
                HWND cb = (HWND)lp;
                if (CbSel(cb) == CbApplied(cb)) return 0;  // 같은 항목을 다시 고름: 다시 정리하지 않음
                bool ok = ConfirmDiscardEdits();
                if (ok) CbRemember(cb); else CbRevert(cb);  // 취소: 고르기 전 항목으로 되돌림
                if (ok) OptionChanged();
            }
            return 0;
        case ID_COLLAPSE: case ID_JUNK: case ID_SYNC: case ID_HANJA:
            if(id!=ID_SYNC&&ReadRestoreMode()!=paragraph_restore::Mode::Off)return 0;
            if (code == BN_CLICKED || code == BN_DOUBLECLICKED) {
                HWND t = (HWND)lp;
                if (id != ID_SYNC && !ConfirmDiscardEdits()) return 0;
                SetToggle(t, !Checked(t));
                if (id != ID_SYNC) OptionChanged();
            }
            return 0;
        case ID_SRC:
            if (code == EN_CHANGE && !g_loading) { DmUpdate(g_src); g_srcPending = true; g_docUndo.armed = false; SetTimer(h, TIMER_SRC, 400, nullptr); }
            return 0;
        case ID_DST:
            if (code == EN_CHANGE && !g_loading) { DmUpdate(g_dst); g_dstDirty = true; ++g_rpTextSerial; g_docUndo.armed = false; g_editPending = true; }
            return 0;
        }
        break;
    }
    case WM_CLOSE:
        if (g_bwWnd || g_rulesWnd || g_aboutWnd) {  // 여러 파일 정리 등 보조 창이 열려 있으면 그 창부터
            HWND pop = GetLastActivePopup(h);
            if (pop && pop != h) SetForegroundWindow(pop);
            return 0;
        }
        if (!TsvConfirmClose()) return 0;  // 음성 파일로 저장하는 중
        if (!ConfirmLeave(L"닫음")) return 0;
        if (g_fullscreen) SetFullscreen(false);
        SaveReadPos();
        SaveSettings();
        DestroyWindow(h);
        return 0;
    case WM_QUERYENDSESSION:
        // v2.4.6: Windows 종료·재시작·로그오프에서는 WM_CLOSE 없이 끝나므로 읽던 곳·설정을 여기서 저장.
        // 결과 창에 저장하지 않은 고친 내용이 있으면 종료를 멈추고 이유를 알림 (Windows 화면에 표시됨).
        SaveReadPos();
        SaveSettings();
        if (HasUnsavedEdits()) {
            ShutdownBlockReasonCreate(h, L"결과 창에서 고친 내용을 아직 저장하지 않았습니다");
            PostMessageW(h, WM_APP_ENDSAVE, 0, 0);
            return FALSE;
        }
        return TRUE;
    case WM_ENDSESSION:
        if (wp) { SaveReadPos(); SaveSettings(); TsvAbort(); }
        return 0;
    case WM_APP_ENDSAVE:
        if (HasUnsavedEdits() &&
            MessageBoxW(h, L"Windows를 끄려고 했지만, 결과 창에서 고친 내용을 아직 저장하지 않아 멈췄습니다.\n지금 저장할까요?",
                        L"야문 클린리더", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND) == IDYES)
            DoSave();
        ShutdownBlockReasonDestroy(h);
        return 0;
    case WM_COPYDATA: {  // v2.4.6: 이미 실행 중일 때 다시 실행하면 그 파일을 이 창에서 엶
        const COPYDATASTRUCT* cd = (const COPYDATASTRUCT*)lp;
        if (!cd || cd->dwData != kOpenFilesMagic || cd->cbData % sizeof(wchar_t)) return FALSE;
        auto* files = new std::vector<wstring>();
        wstring all;
        if (cd->cbData && cd->lpData) all.assign((const wchar_t*)cd->lpData, cd->cbData / sizeof(wchar_t));
        for (size_t a = 0; a <= all.size();) {
            size_t b = all.find(L'\n', a);
            if (b == wstring::npos) b = all.size();
            if (b > a) files->push_back(all.substr(a, b - a));
            a = b + 1;
        }
        if (!PostMessageW(h, WM_APP_OPENFILES, 0, (LPARAM)files)) delete files;
        return TRUE;
    }
    case WM_APP_ADVWARN: {  // 켤 때 고급 설정에 잘못된 값·모르는 항목이 있었음
        if (g_advWarn.empty()) return 0;
        wstring msg = g_advWarn + L"\n\n지금 고급 설정 파일을 열어 고칠까요?\n(고친 뒤 저장하고 프로그램을 다시 켜면 적용됩니다)";
        if (MessageBoxW(h, msg.c_str(), L"고급 설정 확인", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) OpenAdvSettings();
        return 0;
    }
    case WM_APP_OPENFILES: {
        std::unique_ptr<std::vector<wstring>> files((std::vector<wstring>*)lp);
        BringToFront();
        std::vector<wstring> ok;
        for (auto& f : *files) if (FileExists(f)) ok.push_back(f);
        if (ok.empty()) return 0;
        if (g_bwWnd || g_rulesWnd || g_aboutWnd || g_busy) {  // 다른 창이 열려 있거나 정리 중: 지금은 열지 않고 알림
            HWND pop = GetLastActivePopup(h);
            MessageBoxW(pop ? pop : h, (L"지금 열린 창을 닫거나 정리가 끝난 뒤 다시 열어 주세요.\n\n" + FileName(ok[0]) +
                        (ok.size() > 1 ? L" 외 " + std::to_wstring(ok.size() - 1) + L"개" : L"")).c_str(),
                        L"야문 클린리더", MB_ICONINFORMATION);
            return 0;
        }
        std::sort(ok.begin(), ok.end(), [](const wstring& a, const wstring& b) { return StrCmpLogicalW(FileName(a).c_str(), FileName(b).c_str()) < 0; });
        if (ok.size() == 1) { if (ConfirmLeave(L"다른 파일을 엶")) LoadFile(ok[0]); }
        else OpenBatchWindow(ok);
        AfterTextChange();
        return 0;
    }
    case WM_DESTROY:
        TtsShutdown();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

#ifdef MEASURE
// 측정 끝: 첫 화면 그리기와 남은 줄 나눔까지 잰 뒤 결과를 보여 주고 기록 파일에 덧붙임
void meas::LogLine(const wstring& line) {
    if (logPath.empty()) {
        size_t sl = g_ini.find_last_of(L"\\/");
        logPath = (sl == wstring::npos ? wstring() : g_ini.substr(0, sl + 1)) + L"YamoonCleanReader_측정기록.txt";
    }
    bool fresh = GetFileAttributesW(logPath.c_str()) == INVALID_FILE_ATTRIBUTES;
    HANDLE fh = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fh == INVALID_HANDLE_VALUE) return;
    SetFilePointer(fh, 0, nullptr, FILE_END);
    int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), nullptr, 0, nullptr, nullptr);
    std::string u8(fresh ? "\xEF\xBB\xBF" : "");
    size_t at = u8.size();
    u8.resize(at + n);
    WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), &u8[at], n, nullptr, nullptr);
    DWORD wr = 0;
    WriteFile(fh, u8.data(), (DWORD)u8.size(), &wr, nullptr);
    CloseHandle(fh);
}
static const UINT_PTR kMeasTimer = 77;
// 1단계: 첫 화면까지 잰 뒤, 화면이 멈추는지·뒤에서 하는 줄 나눔이 언제 끝나는지 지켜봄 (억지로 끝내게 하지 않음)
void meas::Finish() {
    if (!on || mon) return;
    Mark(L"(앞 단계 뒤 대기 중이던 다른 처리)");
    RedrawWindow(g_hwnd, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
    Mark(L"첫 화면 그리기");
    mon = true;
    maxGap = 0;
    QueryPerformanceCounter(&monStart);
    monLast = monChange = monStart;
    SCROLLINFO si = {sizeof(si), SIF_RANGE};
    lastMax = GetScrollInfo(g_dst, SB_VERT, &si) ? si.nMax : -1;
    firstFlipMs = -1;
    flipPending = true;
    SetTimer(g_hwnd, kMeasTimer, 15, nullptr);
}
// 2단계: 15ms마다. 틱 사이가 길면 그동안 화면이 멈춘 것. 스크롤 막대 범위가 2초 동안 그대로면 줄 나눔이 끝난 것으로 봄
void meas::Tick() {
    LARGE_INTEGER n; QueryPerformanceCounter(&n);
    double gap = Ms(monLast, n);
    if (gap > maxGap) maxGap = gap;
    monLast = n;
    SCROLLINFO si = {sizeof(si), SIF_RANGE};
    int mx = GetScrollInfo(g_dst, SB_VERT, &si) ? si.nMax : -1;
    if (mx != lastMax) { lastMax = mx; monChange = n; }
    if (Ms(monChange, n) < 2000 && Ms(monStart, n) < 30000) return;
    KillTimer(g_hwnd, kMeasTimer);
    mon = false;
    on = false;
    double bg = Ms(monStart, monChange);
    long lines = (long)SendMessageW(g_dst, EM_GETLINECOUNT, 0, 0);  // 이미 끝났으면 바로 나옴

    double toFirst = 0;
    for (auto& st : steps) toFirst += st.second;
    wstring fileLine;
    if (!g_path.empty()) {
        size_t sl = g_path.find_last_of(L"\\/");
        fileLine = L"파일: " + (sl == wstring::npos ? g_path : g_path.substr(sl + 1));
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExW(g_path.c_str(), GetFileExInfoStandard, &fa))
            fileLine += L"  (" + SizeText(((long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow) + L", " + (g_epub ? wstring(L"EPUB") : wstring(kEncName[g_enc])) + L")";
    }
    RECT dr; GetClientRect(g_dst, &dr);
    auto sec = [](double ms) { long long t = (long long)(ms / 100 + 0.5); return std::to_wstring(t / 10) + L"." + std::to_wstring(t % 10) + L"초"; };
    wstring r = L"[" + title + L"]\r\n";
    if (!fileLine.empty()) r += fileLine + L"\r\n";
    r += L"읽기 글꼴: " + g_vFont + L" " + std::to_wstring(g_vSize) + L"pt  ·  결과 칸 폭 " + std::to_wstring(dr.right - dr.left) + L"px  ·  화면 줄 수 " + Num(lines) + L"줄\r\n";
    for (auto& nt : notes) r += nt + L"\r\n";
    r += L"\r\n★ 열기 → 첫 화면: " + Num((long long)(toFirst + 0.5)) + L" ms (" + sec(toFirst) + L")\r\n";
    r += L"★ 첫 화면 뒤 줄 나눔이 끝나기까지: 약 " + Num((long long)(bg + 0.5)) + L" ms" + (bg < 50 ? L" (바로 끝남)" : L"") + L"\r\n";
    r += L"★ 그동안 화면이 가장 오래 멈춘 시간: " + Num((long long)(maxGap + 0.5)) + L" ms\r\n";
    r += L"\r\n단계별 시간 (1ms 미만은 생략)\r\n";
    for (auto& st : steps) {
        if (st.second < 1.0) continue;
        r += L"  " + Num((long long)(st.second + 0.5)) + L" ms   " + st.first + L"\r\n";
    }
    SYSTEMTIME tm; GetLocalTime(&tm);
    wchar_t ts[64];
    swprintf(ts, 64, L"===== %04d-%02d-%02d %02d:%02d:%02d =====\r\n", tm.wYear, tm.wMonth, tm.wDay, tm.wHour, tm.wMinute, tm.wSecond);
    LogLine(wstring(ts) + r + L"\r\n");
    if (toFirst + bg < 300) return;  // 금방 끝난 것은 기록 파일에만
    wstring q = r + L"\r\n(실행 파일 옆 YamoonCleanReader_측정기록.txt에도 저장됐습니다. 이 창에서 Ctrl+C를 누르면 글이 복사됩니다.)\r\n"
                    L"창을 닫은 뒤 바로 Space를 눌러 첫 쪽 넘김이 얼마나 걸리는지도 기록됩니다.\r\n\r\n";
    MessageBoxW(g_hwnd, q.c_str(), L"야문 클린리더 측정판", MB_OK | MB_ICONINFORMATION);
}
#endif

// v2.4.6: 한 번에 하나만 실행. 이미 실행 중이면 넘겨받은 파일을 그 창에서 열게 하고 끝냄
// (설정·읽던 곳 기록을 여러 창이 서로 덮어쓰지 않게, 번역기의 [클린리더로 열기]도 같은 창으로).
// 프로그램 폴더와 상관없이 같은 Windows 사용자 안에서 하나. 기존 창을 찾지 못하면 그냥 새로 실행.
static bool HandOffToRunning() {
    HANDLE mtx = CreateMutexW(nullptr, FALSE, L"Local\\YamoonCleanReader.Single");
    if (!mtx || GetLastError() != ERROR_ALREADY_EXISTS) return false;  // 첫 실행 (핸들은 끝날 때까지 유지)
    CloseHandle(mtx);
    wstring payload;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            wchar_t full[MAX_PATH * 4] = {};
            DWORD n = GetFullPathNameW(argv[i], MAX_PATH * 4, full, nullptr);
            wstring f = (n && n < MAX_PATH * 4) ? wstring(full, n) : wstring(argv[i]);
            if (!FileExists(f)) continue;
            if (!payload.empty()) payload += L'\n';
            payload += f;
        }
        LocalFree(argv);
    }
    HWND other = nullptr;
    for (int t = 0; t < 30 && !other; ++t) {  // 막 켜지는 중이면 창이 생길 때까지 잠깐 기다림
        other = FindWindowW(kWndClass, nullptr);
        if (!other) Sleep(100);
    }
    if (!other) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(other, &pid);
    if (pid) AllowSetForegroundWindow(pid);
    COPYDATASTRUCT cd = {};
    cd.dwData = kOpenFilesMagic;
    cd.cbData = (DWORD)(payload.size() * sizeof(wchar_t));
    cd.lpData = payload.empty() ? nullptr : (void*)payload.data();
    DWORD_PTR res = 0;
    if (!SendMessageTimeoutW(other, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 5000, &res) || !res) return false;
    return true;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int nShow) {
    g_hInst = hi;
    if (wcsstr(GetCommandLineW(), L"\" --tts-worker") && GetStdHandle(STD_INPUT_HANDLE)) return TtsWorkerMain();  // 소리 내어 읽기의 음성 프로세스 (창 없음)
#ifdef TTS_TEST
    if (wcsstr(GetCommandLineW(), L"\" --tts-setup")) {  // 시험용 빌드: 창 없이 음성 파일을 받아 설치만 함
        wchar_t me[MAX_PATH * 2]; g_ini.assign(me, GetModuleFileNameW(nullptr, me, MAX_PATH * 2));
        TtsSetupThread(nullptr);
        return g_td.state == 3 && TtsInstalled() ? 0 : 10 + g_td.state;
    }
#endif
#ifdef TTS_TEST
    if (wcsstr(GetCommandLineW(), L"\" --tts-savetest")) return TsvSelfTest();  // 시험용 빌드: 창 없이 음성 파일로 저장해 봄
#endif
    if (HandOffToRunning()) return 0;
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    LoadLibraryW(L"Msftedit.dll");
    GdiplusStartupInput gsi;
    ULONG_PTR gtoken = 0;
    GdiplusStartup(&gtoken, &gsi, nullptr);

    wchar_t exe[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
    wstring ep(exe, n);
    size_t d = ep.find_last_of(L'.');
    wstring base = d == wstring::npos ? ep : ep.substr(0, d);
    size_t sl = ep.find_last_of(L"\\/");
    wstring dir = sl == wstring::npos ? L"" : ep.substr(0, sl + 1);
    g_ini = dir + L"YamoonCleanReader.ini";
    g_rulesPath = dir + L"YamoonCleanReader_rules.txt";
    // 예전 이름(문단 정리기)의 설정·규칙 파일이 있으면 그대로 이어 씀
    CopyFileW((dir + L"YamoonTextTidy.ini").c_str(), g_ini.c_str(), TRUE);
    (void)base;
    g_advPath = dir + kAdvFileName;  // 고급 설정: 켤 때 한 번 읽음 (없으면 기본값으로 만듦)
    AdvLoad();

    HDC sdc = GetDC(nullptr);
    g_dpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    g_themeMode = IniGet(L"theme", 0);
    if (g_themeMode < 0 || g_themeMode > 3) g_themeMode = 0;
    ApplyThemeColors(SkinOf(g_themeMode));

    auto font = [&](int pt10, int weight) {
        return CreateFontW(-MulDiv(pt10, g_dpi, 720), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"맑은 고딕");
    };
    g_uiFont = font(85, FW_NORMAL);
    g_smallFont = font(80, FW_NORMAL);
    g_sectFont = font(80, FW_BOLD);
    g_btnFont = font(90, FW_NORMAL);
    g_btnBold = font(90, FW_BOLD);
    g_cardFont = font(90, FW_BOLD);
    g_titleFont = font(115, FW_BOLD);
    g_dropFont = g_titleFont;
    g_aboutTitle = font(160, FW_BOLD);
    {   // 보기 설정 불러오기
        wchar_t fb[LF_FACESIZE] = {};
        GetPrivateProfileStringW(L"opt", L"vfont", L"맑은 고딕", fb, LF_FACESIZE, g_ini.c_str());
        g_vFont = fb[0] ? fb : L"맑은 고딕";
        g_vSize = IniGet(L"vsize", 11);
        if (g_vSize < 6 || g_vSize > 72) g_vSize = 11;
        {   // 색 조합 (예전 번호는 새 목록 번호로 바꿔 읽음)
            int v3 = IniGet(L"vcolor3", -1);
            if (v3 < 0) {  // v2.4.x까지: vcolor2 (8 = 사용자 지정)
                int v2 = IniGet(L"vcolor2", -1);
                if (v2 < 0) { static const int old2new[] = {0, 2, 3, 7, 8}; int o = IniGet(L"vcolor", 0); v2 = (o >= 0 && o <= 4) ? old2new[o] : 0; }
                v3 = v2 == 8 ? kColorCustom : v2;
            }
            g_vColor = (v3 >= 0 && v3 <= kColorCustom) ? v3 : 0;
        }
        g_vfg = (COLORREF)GetPrivateProfileIntW(L"opt", L"vfg", RGB(30, 30, 30), g_ini.c_str());
        g_vbg = (COLORREF)GetPrivateProfileIntW(L"opt", L"vbg", RGB(255, 255, 255), g_ini.c_str());
        {   // 줄 간격 (예전 번호 0~3은 "좁게"가 앞에 들어간 새 목록 번호 1~4로 바꿔 읽음)
            int v2 = IniGet(L"vline2", -1);
            if (v2 < 0) { int o = IniGet(L"vline", 0); v2 = (o >= 0 && o <= 3) ? o + 1 : 1; }
            g_vLine = (v2 >= 0 && v2 <= 4) ? v2 : 1;
        }
        g_vBold = IniGet(L"vbold", 0) != 0;
        g_vMargin = IniGet(L"vmargin", 1); if (g_vMargin < 0 || g_vMargin > 2) g_vMargin = 1;
        g_vIndent = IniGet(L"vindent", 0) != 0;
        g_reading = IniGet(L"reading", 0) != 0;
        for (auto& c : g_custCols) c = RGB(255, 255, 255);
        // 한글 글꼴 목록 (세로쓰기용 @글꼴 제외)
        HDC fdc = GetDC(nullptr);
        LOGFONTW lf = {};
        lf.lfCharSet = HANGUL_CHARSET;
        EnumFontFamiliesExW(fdc, &lf, [](const LOGFONTW* l, const TEXTMETRICW*, DWORD, LPARAM p) -> int {
            auto* v = (std::vector<wstring>*)p;
            wstring n = l->lfFaceName;
            if (!n.empty() && n[0] != L'@' && std::find(v->begin(), v->end(), n) == v->end()) v->push_back(n);
            return 1;
        }, (LPARAM)&g_fontNames, 0);
        ReleaseDC(nullptr, fdc);
        std::sort(g_fontNames.begin(), g_fontNames.end());
        if (std::find(g_fontNames.begin(), g_fontNames.end(), g_vFont) == g_fontNames.end()) g_fontNames.insert(g_fontNames.begin(), g_vFont);
    }
    g_edFont = font(IniGet(L"fontsize", 11) * 10, FW_NORMAL);  // 정리 모드 글꼴
    g_readFont = MakeReadFont();                                // 읽기 모드 글꼴


    WNDCLASSEXW wc = {sizeof(wc)};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kWndClass;
    RegisterClassExW(&wc);

    int w = S(IniGet(L"w", 1320)), hh = S(IniGet(L"h", 820));
    {   // 화면보다 크지 않게 (1024x768 등 작은 화면)
        RECT wa;
        if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) {
            int aw = wa.right - wa.left, ah = wa.bottom - wa.top;
            if (w > aw) w = aw;
            if (hh > ah) hh = ah;
        }
    }
    HWND hwnd = CreateWindowExW(WS_EX_ACCEPTFILES, kWndClass, kAppName, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, w, hh, nullptr, nullptr, hi, nullptr);
    RestoreWindowPos(hwnd);
    ShowWindow(hwnd, IniGet(L"maximized", 0) ? SW_SHOWMAXIMIZED : nShow);
    UpdateWindow(hwnd);
    if (g_reading) SetTimer(hwnd, TIMER_READ, 300, nullptr);
    else ChgModeSwitch(false);  // 바뀐 곳 표시가 켜져 있으면

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        std::vector<wstring> files;
        for (int i = 1; i < argc; ++i) if (FileExists(argv[i])) files.push_back(argv[i]);
        LocalFree(argv);
        std::sort(files.begin(), files.end(), [](const wstring& a, const wstring& b) { return StrCmpLogicalW(FileName(a).c_str(), FileName(b).c_str()) < 0; });
        if (files.size() == 1) LoadFile(files[0]);
        else if (files.size() > 1) OpenBatchWindow(files);
        else if (IniGet(L"resume", 0)) {  // 마지막 글 이어서 열기 (최근 파일 메뉴에서 켬). 파일이 옮겨졌으면 조용히 빈 화면으로
            std::vector<wstring> rv = LoadRecent();
            if (!rv.empty() && FileExists(rv[0])) LoadFile(rv[0]);
        }
        AfterTextChange();
    }

    ACCEL acc[] = {
        {FCONTROL | FVIRTKEY, 'O', ID_OPEN},
        {FCONTROL | FVIRTKEY, 'S', ID_SAVE},
        {FCONTROL | FSHIFT | FVIRTKEY, 'S', ID_SAVEAS},
        {FVIRTKEY, VK_F1, ID_ABOUT},
        {FVIRTKEY, VK_F5, ID_TTS},
        {FVIRTKEY, VK_F11, ID_RFULL},
        {FCONTROL | FVIRTKEY, 'F', ID_RFIND},
        {FCONTROL | FVIRTKEY, 'H', ID_REPLACE},
        {FCONTROL | FVIRTKEY, 'B', ID_MARK_ADD},
        {FCONTROL | FVIRTKEY, VK_OEM_PLUS, ID_SIZE_UP},
        {FCONTROL | FVIRTKEY, VK_ADD, ID_SIZE_UP},
        {FCONTROL | FVIRTKEY, VK_OEM_MINUS, ID_SIZE_DOWN},
        {FCONTROL | FVIRTKEY, VK_SUBTRACT, ID_SIZE_DOWN},
    };
    HACCEL hacc = CreateAcceleratorTableW(acc, (int)(sizeof(acc) / sizeof(acc[0])));
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (g_aboutWnd && m.message == WM_KEYDOWN && (m.wParam == VK_RETURN || m.wParam == VK_ESCAPE)) {
            DestroyWindow(g_aboutWnd);
            continue;
        }
        if (g_rulesWnd && IsDialogMessageW(g_rulesWnd, &m)) continue;
        if (g_rpWnd && IsDialogMessageW(g_rpWnd, &m)) continue;
        if (g_bwWnd && m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE && !g_bwRunning) { DestroyWindow(g_bwWnd); continue; }
        if (!g_rulesWnd && !g_aboutWnd && !g_bwWnd && TranslateAcceleratorW(hwnd, hacc, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    GdiplusShutdown(gtoken);
    return 0;
}

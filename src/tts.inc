// 야문 클린리더 - 소리 내어 읽기 (AI 음성, 읽기 모드) (v2.11.0). main.cpp가 불러 씀.
// 구성: 음성 파일 내려받기·설치 / 음성을 만드는 별도 프로세스(이 exe를 --tts-worker로 다시 실행) / 재생과 화면 연동
// - 음성 파일(약 170MB)은 배포 zip에 없고, 처음 쓸 때 물어본 뒤 프로그램 폴더의 tts 폴더에 내려받음. 그 뒤로는 인터넷이 필요 없음
// - 음성은 이 PC에서만 만들고 글을 밖으로 보내지 않음. 정리 엔진·파일·화면의 글은 건드리지 않음
// - 음성 엔진이 멈추거나 죽어도 별도 프로세스라 프로그램에는 영향이 없음
#include "tts_pack.h"
#include "tts_text.h"
#include "tts_parts.h"
#include "../third_party/sherpa_onnx/c-api.h"
#include <deque>
#include <mmsystem.h>
#include <winhttp.h>

static const wchar_t* const kTtsPack = L"supertonic3-int8-1";  // tts 폴더 안의 꾸러미 이름 (음성 파일이 바뀌면 이름도 바꿈)
struct TtsDown { const wchar_t* url; const wchar_t* part; long long size; const char* sha; };
static const TtsDown kTtsDown[2] = {
    {L"https://files.pythonhosted.org/packages/17/1c/c257f40d17c228c627961f7d65fbb2aa4397c7393cb6779b99eeb32f9947/sherpa_onnx_core-2.0.4-py3-none-win_amd64.whl",
     L"engine.part", 18346926, "c4ae7a06bedc35b52f1278c2dbddd5d33758ae0573a11357bcf87577c8502574"},
    {L"https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/sherpa-onnx-supertonic-3-tts-int8-2026-05-11.tar.bz2",
     L"voice.part", 128774318, "82fa96f91c4ef8abaae3a14a3f4153facf88bed821d1f7331cec2700f432c427"},
};
struct TtsFile { const char* name; long long size; const char* sha; };  // sha: 불러오기 직전에 다시 확인하는 파일 (실행되는 DLL)
static const TtsFile kTtsFiles[] = {
    {"onnxruntime.dll", 17799168, "7f66f939a881baf4f46a2216496798edf4a1429878b646d12674aa62f27d8a25"},
    {"sherpa-onnx-c-api.dll", 5864960, "ed3560d8abd22766f97c873c00e51701fa92be2a2b9a20646e21a8cde681fb6a"},
    {"duration_predictor.int8.onnx", 3700147, nullptr}, {"text_encoder.int8.onnx", 36416150, nullptr},
    {"vector_estimator.int8.onnx", 78400833, nullptr},  {"vocoder.int8.onnx", 25991073, nullptr},
    {"tts.json", 8253, nullptr}, {"unicode_indexer.bin", 262144, nullptr}, {"voice.bin", 517168, nullptr},
};
static wstring TtsRoot() { size_t sl = g_ini.find_last_of(L"\\/"); return (sl == wstring::npos ? wstring() : g_ini.substr(0, sl + 1)) + L"tts"; }
static wstring TtsDir() { return TtsRoot() + L"\\" + kTtsPack; }
static long long TtsFileSize(const wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return -1;
    return ((long long)d.nFileSizeHigh << 32) | d.nFileSizeLow;
}
static wstring TtsW(const char* s) { wstring w; for (; *s; ++s) w += (wchar_t)(unsigned char)*s; return w; }
static bool TtsInstalled() {
    wstring d = TtsDir() + L"\\";
    for (auto& f : kTtsFiles) if (TtsFileSize(d + TtsW(f.name)) != f.size) return false;
    return true;
}
static void TtsRemoveDir(const wstring& d) {  // 우리가 만든 폴더 안의 파일과 그 폴더만
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((d + L"\\" + fd.cFileName).c_str()); while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(d.c_str());
}

// ---------------------------------------------------------------------------
// 음성을 만드는 프로세스. 표준 입력으로 요청을 받고 표준 출력으로 소리를 냄. 부모가 끝나면(입력이 닫히면) 함께 끝남
static const DWORD kTtsMagic = 0x31535459;  // "YTS1"
struct TtsReq { DWORD magic, id; float speed; int sid; DWORD bytes; char lang[4]; };  // id 0: 기다리는 요청을 모두 버림
struct TtsAns { DWORD magic, id; int rate, samples; };                               // id 0: 준비됨. samples < 0: 실패
static bool TtsReadAll(HANDLE h, void* p, DWORD n) {
    char* c = (char*)p;
    while (n) { DWORD g = 0; if (!ReadFile(h, c, n, &g, nullptr) || !g) return false; c += g; n -= g; }
    return true;
}
static bool TtsWriteAll(HANDLE h, const void* p, DWORD n) {
    const char* c = (const char*)p;
    while (n) { DWORD g = 0; if (!WriteFile(h, c, n, &g, nullptr) || !g) return false; c += g; n -= g; }
    return true;
}
struct TtsJob { TtsReq r; std::string text; };
static CRITICAL_SECTION g_twCs;
static std::deque<TtsJob> g_twQ;
static HANDLE g_twEv;
static DWORD WINAPI TtsWorkerIn(LPVOID) {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    for (;;) {
        TtsJob j;
        if (!TtsReadAll(in, &j.r, sizeof(j.r)) || j.r.magic != kTtsMagic || j.r.bytes > 65536) break;
        j.text.resize(j.r.bytes);
        if (j.r.bytes && !TtsReadAll(in, &j.text[0], j.r.bytes)) break;
        EnterCriticalSection(&g_twCs);
        if (j.r.id) g_twQ.push_back(std::move(j)); else g_twQ.clear();
        LeaveCriticalSection(&g_twCs);
        SetEvent(g_twEv);
    }
    ExitProcess(0);
}
static int TtsWorkerMain() {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    auto fail = [&](int why) { TtsAns a = {kTtsMagic, 0, why, -1}; TtsWriteAll(out, &a, sizeof(a)); return 1; };
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    wchar_t cwd[MAX_PATH * 2];
    DWORD cn = GetCurrentDirectoryW(MAX_PATH * 2, cwd);  // 부모가 음성 폴더를 지금 폴더로 정해 줌: 모델은 이름만으로 엶(한글 폴더에서도 됨)
    if (!cn || cn >= MAX_PATH * 2) return fail(1);
    wstring dir = wstring(cwd, cn) + L"\\";
    HMODULE dll = nullptr;
    for (auto& f : kTtsFiles) {
        if (!f.sha) continue;
        HANDLE h = CreateFileW((dir + TtsW(f.name)).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (h == INVALID_HANDLE_VALUE) return fail(2);
        tts_pack::Sha256 sh; std::vector<char> b(1 << 20); DWORD g = 0;
        while (ReadFile(h, b.data(), (DWORD)b.size(), &g, nullptr) && g) sh.Add(b.data(), g);
        bool same = sh.Hex() == f.sha;
        if (same) dll = LoadLibraryExW((dir + TtsW(f.name)).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        CloseHandle(h);  // 확인한 파일을 불러올 때까지 바꾸지 못하게 열어 둠
        if (!same) return fail(2);
        if (!dll) return fail(3);
    }
    auto create = (decltype(&SherpaOnnxCreateOfflineTts))(void*)GetProcAddress(dll, "SherpaOnnxCreateOfflineTts");
    auto rateOf = (decltype(&SherpaOnnxOfflineTtsSampleRate))(void*)GetProcAddress(dll, "SherpaOnnxOfflineTtsSampleRate");
    auto gen = (decltype(&SherpaOnnxOfflineTtsGenerateWithConfig))(void*)GetProcAddress(dll, "SherpaOnnxOfflineTtsGenerateWithConfig");
    auto freeA = (decltype(&SherpaOnnxDestroyOfflineTtsGeneratedAudio))(void*)GetProcAddress(dll, "SherpaOnnxDestroyOfflineTtsGeneratedAudio");
    if (!create || !rateOf || !gen || !freeA) return fail(3);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    SYSTEM_INFO si; GetSystemInfo(&si);
    SherpaOnnxOfflineTtsConfig c = {};
    c.model.supertonic.duration_predictor = "duration_predictor.int8.onnx";
    c.model.supertonic.text_encoder = "text_encoder.int8.onnx";
    c.model.supertonic.vector_estimator = "vector_estimator.int8.onnx";
    c.model.supertonic.vocoder = "vocoder.int8.onnx";
    c.model.supertonic.tts_json = "tts.json";
    c.model.supertonic.unicode_indexer = "unicode_indexer.bin";
    c.model.supertonic.voice_style = "voice.bin";
    const wchar_t* na = wcsstr(GetCommandLineW(), L" --tts-worker ");
    const int nt = na ? _wtoi(na + 14) : 0;
    c.model.num_threads = nt > 0 ? std::min(nt, 8) : std::max(1, std::min(4, (int)si.dwNumberOfProcessors / 2));
    c.model.provider = "cpu";
    const SherpaOnnxOfflineTts* tts = create(&c);
    if (!tts) return fail(4);
    InitializeCriticalSection(&g_twCs);
    g_twEv = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CloseHandle(CreateThread(nullptr, 0, TtsWorkerIn, nullptr, 0, nullptr));
    TtsAns ok = {kTtsMagic, 0, rateOf(tts), 0};
    if (!TtsWriteAll(out, &ok, sizeof(ok))) return 0;
    for (;;) {
        TtsJob j; bool have = false;
        EnterCriticalSection(&g_twCs);
        if (!g_twQ.empty()) { j = std::move(g_twQ.front()); g_twQ.pop_front(); have = true; }
        LeaveCriticalSection(&g_twCs);
        if (!have) { WaitForSingleObject(g_twEv, INFINITE); continue; }
        SherpaOnnxGenerationConfig g = {};
        g.silence_scale = 0.2f; g.speed = j.r.speed; g.sid = j.r.sid; g.num_steps = 8;
        std::string ex = std::string("{\"lang\": \"") + std::string(j.r.lang, strnlen(j.r.lang, 3)) + "\"}";
        g.extra = ex.c_str();
        const SherpaOnnxGeneratedAudio* a = gen(tts, j.text.c_str(), &g, nullptr, nullptr);
        TtsAns r = {kTtsMagic, j.r.id, 0, -1};
        std::vector<short> pcm;
        if (a && a->n > 0) {
            pcm.resize((size_t)a->n);
            for (int i = 0; i < a->n; ++i) { float v = a->samples[i] * 32767.0f; pcm[i] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
            r.rate = a->sample_rate; r.samples = a->n;
        }
        if (a) freeA(a);
        if (!TtsWriteAll(out, &r, sizeof(r)) || (r.samples > 0 && !TtsWriteAll(out, pcm.data(), (DWORD)(pcm.size() * 2)))) return 0;
    }
}

// ---------------------------------------------------------------------------
// 부모 쪽: 음성 프로세스 켜기·끄기
struct TtsMsg { unsigned gen = 0; DWORD id = 0; int rate = 0, samples = 0; bool gone = false; std::vector<short> pcm; };
static struct { HANDLE proc = nullptr, in = nullptr, job = nullptr; unsigned gen = 0; bool ready = false; } g_tw;
struct TtsReadArg { HANDLE out; unsigned gen; };
static DWORD WINAPI TtsReadThread(LPVOID p) {
    std::unique_ptr<TtsReadArg> a((TtsReadArg*)p);
    for (;;) {
        TtsAns r;
        auto m = std::make_unique<TtsMsg>();
        m->gen = a->gen;
        bool ok = TtsReadAll(a->out, &r, sizeof(r)) && r.magic == kTtsMagic && r.samples <= 44100 * 600;
        if (ok) {
            m->id = r.id; m->rate = r.rate; m->samples = r.samples;
            if (r.samples > 0) { m->pcm.resize((size_t)r.samples); ok = TtsReadAll(a->out, m->pcm.data(), (DWORD)r.samples * 2); }
        }
        m->gone = !ok;
        TtsMsg* raw = m.release();
        if (!PostMessageW(g_hwnd, WM_APP_TTS, 0, (LPARAM)raw)) { delete raw; break; }
        if (!ok) break;
    }
    CloseHandle(a->out);
    return 0;
}
struct TtsProc { HANDLE proc = nullptr, in = nullptr, out = nullptr, job = nullptr; };
static bool TtsSpawn(TtsProc& p, int threads = 0);
static void TtsWorkerStop() {
    if (g_tw.in) CloseHandle(g_tw.in);          // 입력이 닫히면 스스로 끝남
    if (g_tw.job) CloseHandle(g_tw.job);        // 만드는 중이어도 바로 끝나게
    if (g_tw.proc) { if (!g_tw.job) TerminateProcess(g_tw.proc, 0); CloseHandle(g_tw.proc); }
    unsigned g = g_tw.gen + 1;
    g_tw = {}; g_tw.gen = g;
}
static bool TtsWorkerStart() {
    if (g_tw.proc) return true;
    TtsWorkerStop();
    TtsProc p;
    if (!TtsSpawn(p)) return false;
    g_tw.proc = p.proc; g_tw.in = p.in; g_tw.job = p.job; g_tw.ready = false;
    auto* a = new TtsReadArg{p.out, g_tw.gen};
    HANDLE th = CreateThread(nullptr, 0, TtsReadThread, a, 0, nullptr);
    if (!th) { delete a; CloseHandle(p.out); TtsWorkerStop(); return false; }
    CloseHandle(th);
    return true;
}
// 음성 프로세스를 켬 (듣기와 음성 파일 저장이 함께 씀)
static bool TtsSpawn(TtsProc& p, int threads) {  // threads: 쓸 CPU 스레드 수 (0 = 알아서)
    SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
    HANDLE ir = nullptr, iw = nullptr, or_ = nullptr, ow = nullptr;
    if (!CreatePipe(&ir, &iw, &sa, 1 << 16)) return false;
    if (!CreatePipe(&or_, &ow, &sa, 1 << 20)) { CloseHandle(ir); CloseHandle(iw); return false; }
    SetHandleInformation(iw, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(or_, HANDLE_FLAG_INHERIT, 0);
    wchar_t exe[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
    wstring cmd = L"\"" + wstring(exe, n) + L"\" --tts-worker";
    if (threads > 0) cmd += L" " + std::to_wstring(threads);
    STARTUPINFOW si = {sizeof(si)};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = ir; si.hStdOutput = ow; si.hStdError = nullptr;
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(exe, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, TtsDir().c_str(), &si, &pi);
    CloseHandle(ir); CloseHandle(ow);
    if (!ok) { CloseHandle(iw); CloseHandle(or_); return false; }
    p.job = CreateJobObjectW(nullptr, nullptr);  // 프로그램이 갑자기 끝나도 음성 프로세스가 남지 않게
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (p.job && !(SetInformationJobObject(p.job, JobObjectExtendedLimitInformation, &li, sizeof(li)) && AssignProcessToJobObject(p.job, pi.hProcess))) { CloseHandle(p.job); p.job = nullptr; }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    p.proc = pi.hProcess; p.in = iw; p.out = or_;
    return true;
}

// ---------------------------------------------------------------------------
// 재생 (winmm: 실행할 때 불러옴)
static struct TtsAudio {
    HMODULE dll = nullptr; HWAVEOUT h = nullptr; int rate = 0;
    WAVEHDR hd = {}; std::vector<short> buf; bool busy = false; double t0 = 0, len = 0, held = 0, holdAt = 0; int errs = 0;
    decltype(&waveOutOpen) open; decltype(&waveOutPrepareHeader) prep; decltype(&waveOutUnprepareHeader) unprep; decltype(&waveOutWrite) write;
    decltype(&waveOutReset) reset; decltype(&waveOutPause) pause; decltype(&waveOutRestart) restart; decltype(&waveOutClose) close;
    bool Load() {
        if (dll) return true;
        HMODULE m = LoadLibraryW(L"winmm.dll");
        if (!m) return false;
#define TTS_FN(v, n) v = (decltype(v))(void*)GetProcAddress(m, n)
        TTS_FN(open, "waveOutOpen"); TTS_FN(prep, "waveOutPrepareHeader"); TTS_FN(unprep, "waveOutUnprepareHeader"); TTS_FN(write, "waveOutWrite");
        TTS_FN(reset, "waveOutReset"); TTS_FN(pause, "waveOutPause"); TTS_FN(restart, "waveOutRestart"); TTS_FN(close, "waveOutClose");
#undef TTS_FN
        if (!open || !prep || !unprep || !write || !reset || !pause || !restart || !close) return false;
        dll = m;
        return true;
    }
    void Stop() {  // 내던 소리를 바로 끊음
        if (h) { reset(h); if (busy) unprep(h, &hd, sizeof(hd)); }
        busy = false; held = holdAt = 0; hd = {};
    }
    void Close() { Stop(); if (h) close(h); h = nullptr; rate = 0; }
    bool Play(std::vector<short>&& pcm, int r) {
        Stop();
        buf = std::move(pcm);
        len = buf.size() * 1000.0 / r; t0 = ScrNow();
#ifdef TTS_TEST
        rate = r; busy = true; return true;   // 시험용 빌드: 소리 장치 없이 시간만 흐르게
#endif
        for (int k = 0; k < 2; ++k) {
            if (!h || rate != r) {
                Close();
                if (!Load()) return false;
                WAVEFORMATEX f = {WAVE_FORMAT_PCM, 1, (DWORD)r, (DWORD)r * 2, 2, 16, 0};
                if (open(&h, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { h = nullptr; return false; }
                rate = r;
            }
            hd = {}; hd.lpData = (LPSTR)buf.data(); hd.dwBufferLength = (DWORD)(buf.size() * 2);
            if (prep(h, &hd, sizeof(hd)) == MMSYSERR_NOERROR) {
                if (write(h, &hd, sizeof(hd)) == MMSYSERR_NOERROR) { busy = true; return true; }
                unprep(h, &hd, sizeof(hd));
            }
            close(h); h = nullptr;  // 장치가 바뀌었을 수 있음: 다시 열어 한 번 더
        }
        return false;
    }
    void Hold(bool on) {
        if (!busy) return;
        if (on && holdAt <= 0) { holdAt = ScrNow(); if (h) pause(h); }
        else if (!on && holdAt > 0) { held += ScrNow() - holdAt; holdAt = 0; if (h) restart(h); }
    }
    bool Done() {
        if (!busy) return true;
        if (holdAt > 0) return false;
        double t = ScrNow() - t0 - held;
        if (h ? !(hd.dwFlags & WHDR_DONE) && t < len + 5000 : t < len) return false;  // 장치가 사라져 끝났다는 신호가 없어도 넘어감
        if (h) { if (!(hd.dwFlags & WHDR_DONE)) reset(h); unprep(h, &hd, sizeof(hd)); }
        busy = false; held = 0;
        return true;
    }
} g_ta;

// ---------------------------------------------------------------------------
// 읽는 차례
struct TtsHow { bool talk = false; float speed = 1, pitch = 1, gain = 0; int more = 0; };  // 대사인지, 감정 낭독의 빠르기 · 높낮이 · 크기 · 쉼
struct TtsSeg { long a, b; std::string say, lang; int pause; TtsHow how; };                      // 결과 칸 글자 위치
struct TtsItem { TtsSeg s; DWORD id = 0; int st = 0; int rate = 0; std::vector<short> pcm; };  // st 0 요청 전, 1 만드는 중, 2 준비됨
static struct TtsRun {
    std::deque<TtsItem> q;            // 맨 앞 = 지금 읽는 문장
    std::deque<TtsSeg> segs;          // 아직 차례에 넣지 않은 문장
    long next = 0; bool end = false;  // 다음에 가져올 문단 시작
    int empty = 0; long long read = 0;
    HWND ed = nullptr; unsigned long long serial = 0, look = 0;
    long ha = -1, hb = -1;            // 바탕색을 칠한 문장
    long len = 0, curA = -1; wstring cur;        // 글 길이와 지금 문장 (글이 바뀌었는지 볼 때)
    int bad = 0;
} g_tr;
static DWORD g_ttsId = 0;
static long g_ttsLastA = -1; static unsigned long long g_ttsLastSerial = 0;  // 마지막에 읽던 문장
static tts_text::Dict g_ttsDict;
static const int kTtsAhead = 4;       // 미리 만들어 둘 문장 수 (지금 문장 포함)
static const int kTtsSpeeds[] = {75, 90, 100, 110, 125, 150, 175, 200};
static int TtsSpeed() { int v = IniGet(L"ttsspeed", 100); return std::find(std::begin(kTtsSpeeds), std::end(kTtsSpeeds), v) != std::end(kTtsSpeeds) ? v : 100; }
static bool TtsMale() { return IniGet(L"ttsvoice", 0) == 1; }
static bool TtsFeel() { return IniGet(L"ttsfeel", 0) == 1; }              // 감정 낭독
static int TtsTalk() { int v = IniGet(L"ttstalk", 0); return v == 1 || v == 2 ? v : 0; }  // 대사 목소리: 0 지문과 같게, 1 여성, 2 남성
static int TtsSid(bool talk = false) { const int t = talk ? TtsTalk() : 0; return (t ? t == 2 : TtsMale()) ? 8 : 0; }
static wstring TtsVoiceText() { return wstring(TtsFeel() ? L"감정 낭독" : L"기본 낭독") + L" · " + (TtsMale() ? L"남성" : L"여성") + (TtsTalk() ? wstring(L" (대사 ") + (TtsTalk() == 2 ? L"남성)" : L"여성)") : wstring()); }
static wstring TtsSpeedText(int v) { wstring t = std::to_wstring(v / 100) + L"." + std::to_wstring(v % 100 / 10); if (v % 10) t += std::to_wstring(v % 10); return t + L"배"; }
static std::string TtsU8(const U32& s) {
    wstring w = U32ToW(s, false);
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string r((size_t)std::max(0, n), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &r[0], n, nullptr, nullptr);
    return r;
}
static wstring TtsRange(long a, long b) {
    if (b <= a) return L"";
    wstring w((size_t)(b - a) + 1, L'\0');
    TEXTRANGEW tr; tr.chrg.cpMin = a; tr.chrg.cpMax = b; tr.lpstrText = &w[0];
    long got = (long)SendMessageW(g_dst, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
    w.resize(got > 0 ? (size_t)got : 0);
    return w;
}
static long TtsParaStart(long c, long back = 3000) {  // c가 든 문단의 시작
    for (;; back *= 8) {
        long a = std::max(0L, c - back);
        wstring w = TtsRange(a, c);
        size_t p = w.find_last_of(L"\r\n");
        if (p != wstring::npos) return a + (long)p + 1;
        if (!a || back > 200000) return a;
    }
}
// 문단 시작 from부터 문단이 끝나는 곳까지 한 덩어리를 문장으로. next: 다음 덩어리 시작 (글 끝이면 -1)
static std::vector<TtsSeg> TtsChunk(long from, long& next, long until = -1) {
    std::vector<TtsSeg> r;
    wstring w; long want = 6000;
    for (;; want *= 8) {
        long to = until >= 0 ? std::min(until, from + want) : from + want;
        w = TtsRange(from, to);
        if ((long)w.size() < want) { next = -1; break; }
        size_t p = w.find_last_of(L"\r\n");
        if (p != wstring::npos) { w.resize(p + 1); next = from + (long)w.size(); break; }
        if (want > 400000) { next = from + (long)w.size(); break; }
    }
    U32 t; std::vector<long> cp;
    t.reserve(w.size()); cp.reserve(w.size() + 1);
    for (size_t i = 0; i < w.size(); ++i) {
        char32_t u = (unsigned short)w[i]; long at = from + (long)i;
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) { u = 0x10000 + ((u - 0xD800) << 10) + (w[i + 1] - 0xDC00); ++i; }
        if (u == '\r' || u == 0x0B) u = '\n';
        t += u; cp.push_back(at);
    }
    cp.push_back(from + (long)w.size());
    std::vector<size_t> skip;  // 글 앞 목차 줄은 읽지 않음
    TocClickBuild();
    for (auto& e : g_tcc.ent) { if (e.first < from) continue; if (e.first >= cp.back()) break; skip.push_back((size_t)(std::lower_bound(cp.begin(), cp.end(), e.first) - cp.begin())); }
    const bool feel = TtsFeel();
    auto segs = tts_text::Segments(t, g_ttsDict, skip, feel || TtsTalk());
    if (feel && !segs.empty()) {  // 덩어리 앞뒤의 글도 조금 봄 (대사 옆 지문이 다른 덩어리에 있을 수 있음)
        auto side = [](long a, long b) { wstring s = TtsRange(a, b); for (wchar_t& c : s) if (c == L'\r' || c == 0x0B) c = L'\n'; return WToU32(s.data(), s.size()); };
        const U32 pre = side(std::max(0L, from - 200), from);
        tts_text::Feel(pre + t + side(cp.back(), cp.back() + 200), pre.size(), segs);
    }
    for (auto& s : segs) r.push_back({cp[s.a], cp[s.b], TtsU8(s.say), s.lang, s.pause, {s.talk, s.speed, s.pitch, s.gain, s.more}});
    return r;
}
static void TtsMark(long a, long b) {  // 읽는 문장 바탕색 (글은 그대로). 찾기 창이 열려 있으면 찾은 곳 표시에 맡김
    if (!g_dst) return;
    if (g_tr.ed != g_dst || g_tr.look != g_lookGen) { g_tr.ha = g_tr.hb = -1; g_tr.ed = g_dst; g_tr.look = g_lookGen; }  // 글 칸을 다시 채움: 칠한 것도 없음
    if (a == g_tr.ha && b == g_tr.hb) return;
    if (g_rpWnd) a = b = -1;
    if (a < 0 && g_tr.ha < 0) return;
    ITextDocument* doc = TomDocOf(g_dst);
    if (!doc) return;
    bool ol = g_loading, os = g_syncing;
    g_loading = true; g_syncing = true;
    {
        RoUnlock unlock(g_dst);
        doc->Undo(tomSuspend, nullptr);
        if (g_tr.ha >= 0) RpSetBack(doc, g_tr.ha, g_tr.hb, tomAutoColor);
        if (a >= 0) {
            COLORREF fg, bg; ViewColors(fg, bg);
            auto mix = [](int back, int ac) { return (back * 76 + ac * 24) / 100; };  // 바탕에 강조색을 옅게
            RpSetBack(doc, a, b, (long)RGB(mix(GetRValue(bg), GetRValue(col::accent)), mix(GetGValue(bg), GetGValue(col::accent)), mix(GetBValue(bg), GetBValue(col::accent))));
        }
        doc->Undo(tomResume, nullptr);
    }
    doc->Release();
    g_loading = ol; g_syncing = os;
    g_tr.ha = a; g_tr.hb = b;
}
static void TtsFollow(long a, long b) {  // 읽는 문장이 화면 밖이면 그 줄을 맨 위로
    if (IsIconic(g_hwnd)) return;
    RECT rc; GetClientRect(g_dst, &rc);
    POINTL pa = {}, pb = {};
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pa, a);
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&pb, std::max(a, b - 1));
    TEXTMETRICW tm = {}; HDC dc = GetDC(g_dst); HGDIOBJ o = SelectObject(dc, g_readFont); GetTextMetricsW(dc, &tm); SelectObject(dc, o); ReleaseDC(g_dst, dc);
    long bottom = pb.y + tm.tmHeight;
    if (pa.y >= 0 && bottom <= rc.bottom) return;
    if (pa.y >= 0 && pa.y < rc.bottom / 3 && bottom - pa.y > rc.bottom * 2 / 3) return;  // 한 화면보다 긴 문장이 위쪽에서 시작함
    TocHoverSet(-1);
    ScrollToChar(g_dst, a);
    bool os = g_syncing; g_syncing = true;
    long c = TopChar(g_dst);
    SendMessageW(g_dst, EM_SETSEL, c, c);
    g_syncing = os;
}
static void TtsButtons() { for (HWND b : {g_btnTts, g_btnTtsSet}) if (b) InvalidateRect(b, nullptr, FALSE); if (g_fullscreen) InvalidateRect(g_hwnd, &g_rcDstHead, FALSE); else InvalidateRect(g_hwnd, &g_rcStatus, FALSE); }
static wstring TtsMsgText() { return TtsVoiceText() + L" · " + TtsSpeedText(TtsSpeed()) + L"   문장 클릭: 거기부터   잠시 멈춤: Space   앞·뒤 문장: ←·→   빠르기: ↑·↓   끝: Esc"; }
static void TtsSendReq(DWORD id, const TtsSeg* s) {
    TtsReq r = {kTtsMagic, id, TtsSpeed() / 100.0f * (s ? s->how.speed / s->how.pitch : 1.0f), TtsSid(s && s->how.talk), s ? (DWORD)s->say.size() : 0, {}};
    if (s) { strncpy(r.lang, s->lang.c_str(), 3); }
    if (!g_tw.in || !TtsWriteAll(g_tw.in, &r, sizeof(r)) || (s && !TtsWriteAll(g_tw.in, s->say.data(), r.bytes))) return;
}
static void TtsFlush(size_t keep) {  // 만들어 둔 것·만드는 중인 것을 버리고 keep번째부터 다시 만듦 (빠르기·목소리를 바꿨을 때)
    TtsSendReq(0, nullptr);
    for (size_t i = keep; i < g_tr.q.size(); ++i) { g_tr.q[i].st = 0; g_tr.q[i].id = 0; g_tr.q[i].pcm.clear(); }
}
static void TtsStop(const wchar_t* why) {
    if (!g_ttsOn) return;
    if (g_dst && g_reading && !g_text.empty()) TtsMark(-1, -1);
    g_ttsOn = 0;
    KillTimer(g_hwnd, TIMER_TTS);
    g_ta.Close();
    if (g_tw.ready) TtsSendReq(0, nullptr);
    if (g_tw.proc) SetTimer(g_hwnd, TIMER_TTSIDLE, 120000, nullptr);  // 2분 뒤 메모리를 돌려줌
    g_tr = TtsRun();
    AutoAwake(false);
    TtsButtons();
    if (why) SetStatus(why);
}
static void TtsFeed() {
    for (int k = 0; k < 6 && g_tr.q.size() < (size_t)kTtsAhead; ++k) {
        while (!g_tr.segs.empty() && g_tr.q.size() < (size_t)kTtsAhead) { TtsItem it; it.s = std::move(g_tr.segs.front()); g_tr.segs.pop_front(); g_tr.q.push_back(std::move(it)); g_tr.empty = 0; }
        if (g_tr.q.size() >= (size_t)kTtsAhead || g_tr.end) break;
        long nx = -1;
        auto v = TtsChunk(g_tr.next, nx);
        for (auto& s : v) g_tr.segs.push_back(std::move(s));
        if (v.empty()) ++g_tr.empty;
        if (nx < 0) g_tr.end = true; else g_tr.next = nx;
    }
    if (!g_tw.ready) return;
    for (auto& it : g_tr.q) if (it.st == 0) { it.st = 1; it.id = ++g_ttsId; TtsSendReq(it.id, &it.s); }
}
// 글자 위치 c부터 (exact가 아니면 c가 문장 가운데일 때 다음 문장부터)
static void TtsSeek(long c, bool exact) {
    g_ta.Stop();
    if (g_tw.ready) TtsSendReq(0, nullptr);
    g_tr.q.clear(); g_tr.segs.clear(); g_tr.end = false; g_tr.empty = 0;
    long nx = -1, from = TtsParaStart(c);
    auto v = TtsChunk(from, nx);
    if (nx < 0) g_tr.end = true; else g_tr.next = nx;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].b <= c) continue;
        if (!exact && v[i].a < c - 40 && i + 1 < v.size()) continue;
        g_tr.segs.push_back(std::move(v[i]));
        exact = true;
    }
}
static void TtsStep(int dir) {  // 앞·다음 문장
    if (!g_ttsOn || g_tr.q.empty()) return;
    long cur = g_tr.q.front().s.a;
    if (dir > 0) {
        if (g_tr.q.size() < 2 && g_tr.end && g_tr.segs.empty()) return;
        g_ta.Stop(); g_tr.q.pop_front();
    } else {
        long to = -1;
        for (long back = 2000; cur > 0 && to < 0; back *= 8) {
            long nx, from = TtsParaStart(std::max(0L, cur - back));
            for (;;) { auto v = TtsChunk(from, nx, cur); for (auto& s : v) if (s.a < cur) to = s.a; if (nx < 0 || nx >= cur) break; from = nx; }
            if (cur - back <= 0 || back > 200000) break;
        }
        TtsSeek(to >= 0 ? to : cur, true);
    }
    if (g_ttsOn == 2) { g_ttsOn = 1; AutoAwake(true); TtsButtons(); SetStatus(TtsMsgText()); }
}
static void TtsTrim(std::vector<short>& p, int rate) {  // 앞뒤의 소리 없는 부분을 줄임 (쉬는 길이는 우리가 정함)
    size_t a = 0, b = p.size(), keep = (size_t)rate * 30 / 1000;
    while (a < b && std::abs((int)p[a]) < 260) ++a;
    while (b > a && std::abs((int)p[b - 1]) < 260) --b;
    a = a > keep ? a - keep : 0; b = std::min(p.size(), b + keep * 2);
    p = std::vector<short>(p.begin() + (long)a, p.begin() + (long)std::max(a, b));
}
static void TtsFinish(std::vector<short>& p, int rate, int pause, int speed, const TtsHow& how) {  // 앞뒤를 다듬고 문장 뒤 쉬는 길이를 붙임 (듣기와 저장이 같음)
    TtsTrim(p, rate);
    tts_text::Shape(p, how.pitch, how.gain);  // 기본 낭독에서는 아무것도 바꾸지 않음
    p.resize(p.size() + (size_t)((long long)rate * (pause + how.more) * 100 / speed / 1000), 0);
}
static void TtsTick() {
    if (!g_ttsOn) { KillTimer(g_hwnd, TIMER_TTS); return; }
    if (!g_reading || g_readEdit || g_text.empty() || g_busy) { AutoStop(L"소리 내어 읽기를 멈췄습니다."); return; }
    if (g_tr.serial != g_rpTextSerial) {  // 보기 설정을 바꾸면 같은 글을 다시 채움: 글이 그대로면 이어 읽음
        if (RichLen(g_dst) != g_tr.len || (!g_tr.q.empty() && TtsRange(g_tr.q.front().s.a, g_tr.q.front().s.b) != g_tr.cur)) { AutoStop(L"글이 바뀌어 소리 내어 읽기를 멈췄습니다."); return; }
        g_tr.serial = g_ttsLastSerial = g_rpTextSerial;
    }
    if (g_ttsOn == 2) { if (g_ta.busy && !g_tr.q.empty()) TtsMark(g_tr.q.front().s.a, g_tr.q.front().s.b); return; }
    TtsFeed();
    if (g_tr.empty >= 40) { AutoStop(L"이 음성이 읽을 수 있는 글을 찾지 못했습니다. (한국어·일본어·영어 등을 읽으며, 중국어는 읽지 못합니다)"); return; }
    if (g_ta.busy) {
        if (!g_ta.Done()) { if (!g_tr.q.empty()) TtsMark(g_tr.q.front().s.a, g_tr.q.front().s.b); return; }
        if (!g_tr.q.empty()) g_tr.q.pop_front();
        TtsFeed();
    }
    if (g_tr.q.empty()) { if (g_tr.end && g_tr.segs.empty()) AutoStop(g_tr.read ? L"글 끝까지 읽었습니다." : L"여기부터는 소리 내어 읽을 글이 없습니다."); return; }
    TtsItem& it = g_tr.q.front();
    if (g_tr.curA != it.s.a) { g_tr.curA = it.s.a; g_tr.cur = TtsRange(it.s.a, it.s.b); }
    if (it.st != 2) return;
    if (it.pcm.empty()) { g_tr.q.pop_front(); return; }  // 만들지 못한 문장은 건너뜀
    std::vector<short> p = std::move(it.pcm);
    TtsFinish(p, it.rate, it.s.pause, TtsSpeed(), it.s.how);
    if (!g_ta.Play(std::move(p), it.rate)) { AutoStop(L"소리를 낼 장치를 찾지 못했습니다. 스피커나 이어폰 연결을 확인해 주세요."); return; }
    ++g_tr.read;
#ifdef TTS_TEST
    {   // 시험용 빌드: 읽은 차례를 파일로 남김
        HANDLE f = CreateFileW((TtsRoot() + L"\\_log.txt").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
        std::string l = std::to_string((long long)ScrNow() % 1000000) + " " + std::to_string((int)g_ta.len) + "ms " + std::to_string(it.s.a) + "-" + std::to_string(it.s.b) + " " + it.s.say + "\n";
        TtsWriteAll(f, l.data(), (DWORD)l.size()); CloseHandle(f);
    }
#endif
    g_ttsLastA = it.s.a; g_ttsLastSerial = g_rpTextSerial;
    TtsMark(it.s.a, it.s.b);
    TtsFollow(it.s.a, it.s.b);
    if (g_ttsOn == 3) { g_ttsOn = 1; TtsButtons(); SetStatus(TtsMsgText()); }
}
static void TtsOnMsg(TtsMsg* raw) {
    std::unique_ptr<TtsMsg> m(raw);
    if (m->gen != g_tw.gen) return;  // 이미 끈 프로세스의 것
    if (m->gone || (m->id == 0 && m->samples < 0)) {
        int why = m->gone ? 9 : m->rate;
        bool was = g_ttsOn != 0;
        TtsWorkerStop();
        if (!was) return;
        if (why == 9 && g_tw.gen && g_tr.read && ++g_tr.bad <= 2 && TtsWorkerStart()) {  // 읽는 중 갑자기 끝남: 다시 켜서 이어 읽음
            for (auto& it : g_tr.q) if (it.st == 1) it.st = 0;
            return;
        }
        AutoStop(why == 2 ? L"음성 파일이 없거나 달라졌습니다. 스피커 단추를 눌러 다시 받아 주세요." : L"AI 음성을 켜지 못했습니다.");
        if (why == 2) TtsRemoveDir(TtsDir());
        else MessageBoxW(g_hwnd, L"AI 음성을 켜지 못했습니다.\n\nWindows 10 이상(64비트)이고 남은 메모리가 1GB 이상인지 확인해 주세요.\n"
                         L"백신이 막았을 수도 있습니다. 계속 안 되면 스피커 옆 ▾ → [AI 음성 관리]에서 [AI 음성 지우기]를 한 뒤 다시 받아 보세요.\n\n다른 기능은 그대로 쓸 수 있습니다.", L"소리 내어 읽기", MB_ICONINFORMATION);
        return;
    }
    if (m->id == 0) { g_tw.ready = true; return; }
    for (auto& it : g_tr.q) if (it.id == m->id && it.st == 1) { it.st = 2; it.rate = m->rate; it.pcm = std::move(m->pcm); }
}
static void TtsPause(bool on) {
    if (!g_ttsOn || (on ? g_ttsOn == 2 : g_ttsOn != 2)) return;
    g_ta.Hold(on);
    g_ttsOn = on ? 2 : g_ta.busy ? 1 : 3;
    AutoAwake(!on);
    TtsButtons();
    SetStatus(on ? wstring(L"소리 내어 읽기를 잠시 멈췄습니다.   계속: Space   다른 문장부터: 그 문장 클릭   끝내기: Esc") : TtsMsgText());
}
static bool TtsVisible(long c) {
    RECT rc; GetClientRect(g_dst, &rc);
    POINTL p = {}; SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&p, c);
    return p.y >= 0 && p.y < rc.bottom - S(10) && c >= TopChar(g_dst);
}
// 마우스가 놓인 문장의 글자 위치 (빈 곳과 지금 읽는 문장은 -1)
static long TtsPick(int x, int y) {
    if (!g_dst || g_text.empty()) return -1;
    POINTL at = {x, y}, p = {};
    long c = (long)SendMessageW(g_dst, EM_CHARFROMPOS, 0, (LPARAM)&at);
    if (c < 0) return -1;
    SendMessageW(g_dst, EM_POSFROMCHAR, (WPARAM)&p, c);
    TEXTMETRICW tm = {}; HDC dc = GetDC(g_dst); HGDIOBJ o = SelectObject(dc, g_readFont); GetTextMetricsW(dc, &tm); SelectObject(dc, o); ReleaseDC(g_dst, dc);
    if (y < p.y - tm.tmHeight / 2 || y > p.y + tm.tmHeight * 3 / 2 || x > p.x + tm.tmHeight * 2 || x < p.x - tm.tmHeight * 2) return -1;  // 줄 끝 빈 곳·빈 줄·글 아래
    wstring w = TtsRange(std::max(0L, c - 1), c + 1);
    if (std::all_of(w.begin(), w.end(), [](wchar_t k) { return k == L'\r' || k == L'\n' || k == L' ' || k == 0x3000 || k == 0xA0; })) return -1;
    if (!g_tr.q.empty() && c >= g_tr.q.front().s.a && c < g_tr.q.front().s.b) return -1;
    return c;
}
// 읽는 중의 클릭: 다른 문장이면 거기부터, 지금 문장이나 빈 곳이면 잠시 멈춤/계속. 글 앞 목차 줄이면 그 회차부터
static void TtsClick(int x, int y) {
    int ti = TocHitAt(x, y);
    long c = -1;
    if (ti >= 0) { TocClickJump(ti); c = TopChar(g_dst); }
    else c = TtsPick(x, y);
    if (c < 0) { TtsPause(g_ttsOn != 2); return; }
    TtsMark(-1, -1);
    TtsSeek(c, true);
    if (g_ttsOn == 2) { g_ttsOn = 3; AutoAwake(true); TtsButtons(); }
    SetStatus(TtsMsgText());
}
static void TtsAsk();
// at < 0: 끌어서 선택한 곳이 보이면 거기부터, 아니면 화면 맨 위부터 (마지막에 읽던 문장이 화면에 있으면 거기부터)
static void TtsStart(long at) {
    if (!g_reading || g_text.empty()) { SetStatus(L"소리 내어 읽기는 글을 연 뒤 읽기 모드에서 쓸 수 있습니다."); return; }
    if (g_busy) { SetStatus(L"정리가 끝난 뒤 읽을 수 있습니다."); return; }
    if (g_ttsSv >= 0) { SetStatus(L"음성 파일을 저장하는 중입니다. 저장이 끝난 뒤 소리 내어 읽을 수 있습니다."); return; }
    if (!TtsInstalled()) { TtsAsk(); return; }
    if (g_readEdit) SetReadEdit(false);
    AutoStop(nullptr);  // 자동 넘김·자동 스크롤과 함께 켜지지 않음
    if (at < 0) {
        CHARRANGE cr = {}; SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
        if (cr.cpMax > cr.cpMin && TtsVisible(cr.cpMin)) {
            at = cr.cpMin;
            bool os = g_syncing; g_syncing = true;
            SendMessageW(g_dst, EM_SETSEL, at, at);  // 선택 표시가 읽는 문장 표시를 가리지 않게
            g_syncing = os;
        }
    }
    KillTimer(g_hwnd, TIMER_TTSIDLE);
    if (!TtsWorkerStart()) { SetStatus(L"AI 음성을 켜지 못했습니다."); return; }
    tts_text::ParseDict(WToU32(g_adv.ttsDict.data(), g_adv.ttsDict.size()), g_ttsDict);
    g_tr = TtsRun();
    g_tr.ed = g_dst; g_tr.serial = g_rpTextSerial; g_tr.look = g_lookGen; g_tr.len = RichLen(g_dst);
    g_ttsOn = 3;
    bool last = at < 0 && g_ttsLastA >= 0 && g_ttsLastSerial == g_rpTextSerial && TtsVisible(g_ttsLastA);
    TtsSeek(at >= 0 ? at : last ? g_ttsLastA : TopChar(g_dst), at >= 0 || last);
    TocHoverSet(-1);
    AutoAwake(true);
    TtsButtons();
    SetStatus(L"AI 음성을 준비하고 있습니다…   멈춤: Esc");
    SetTimer(g_hwnd, TIMER_TTS, 15, nullptr);
    SetFocus(g_dst);
}
static void TtsSetSpeed(int v) {
    IniSet(L"ttsspeed", v);
    if (!g_ttsOn) { SetStatus(L"읽는 빠르기: " + TtsSpeedText(v)); return; }
    TtsFlush(g_ta.busy ? 1 : 0);
    SetStatus(L"읽는 빠르기: " + TtsSpeedText(v) + L" (다음 문장부터)");
}
static void TtsSpeedStep(int dir) {
    int k = (int)(std::find(std::begin(kTtsSpeeds), std::end(kTtsSpeeds), TtsSpeed()) - std::begin(kTtsSpeeds)) + dir;
    if (k >= 0 && k < (int)(sizeof(kTtsSpeeds) / sizeof(*kTtsSpeeds))) TtsSetSpeed(kTtsSpeeds[k]);
}

// ---------------------------------------------------------------------------
// 내려받기·설치 (뒤에서 함: 그동안 읽기·정리는 그대로 쓸 수 있음)
static struct { std::atomic<int> state{0}, cancel{0}; std::atomic<long long> got{0}; wstring err; DWORD t0 = 0, tick = 0; long long last = 0; double rate = 0; } g_td;  // state 1 받는 중, 2 푸는 중, 3 끝, 4 실패, 5 취소
struct TtsHttp {
    HMODULE m; decltype(&WinHttpOpen) open; decltype(&WinHttpSetTimeouts) tmo; decltype(&WinHttpCrackUrl) crack; decltype(&WinHttpConnect) conn; decltype(&WinHttpOpenRequest) req;
    decltype(&WinHttpSendRequest) send; decltype(&WinHttpReceiveResponse) recv; decltype(&WinHttpQueryHeaders) head; decltype(&WinHttpReadData) read; decltype(&WinHttpCloseHandle) close;
    bool Load() {
        m = LoadLibraryW(L"winhttp.dll");
        if (!m) return false;
#define TTS_FN(v, n) v = (decltype(v))(void*)GetProcAddress(m, n)
        TTS_FN(open, "WinHttpOpen"); TTS_FN(tmo, "WinHttpSetTimeouts"); TTS_FN(crack, "WinHttpCrackUrl"); TTS_FN(conn, "WinHttpConnect"); TTS_FN(req, "WinHttpOpenRequest");
        TTS_FN(send, "WinHttpSendRequest"); TTS_FN(recv, "WinHttpReceiveResponse"); TTS_FN(head, "WinHttpQueryHeaders"); TTS_FN(read, "WinHttpReadData"); TTS_FN(close, "WinHttpCloseHandle");
#undef TTS_FN
        return open && tmo && crack && conn && req && send && recv && head && read && close;
    }
};
static wstring TtsFetch(TtsHttp& H, const TtsDown& d, const wstring& path, long long base) {  // 빈 글: 성공
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return L"음성 폴더에 파일을 쓸 수 없습니다.";
    LARGE_INTEGER sz = {}; GetFileSizeEx(f, &sz);
    long long have = sz.QuadPart;
    if (have > d.size) { have = 0; SetFilePointer(f, 0, nullptr, FILE_BEGIN); SetEndOfFile(f); }
    wstring err;
    if (have < d.size) {  // 받다 만 것이 있으면 이어받음
        HINTERNET s = H.open((wstring(L"YamoonCleanReader/") + kVersion).c_str(), 4 /* 시스템 프록시 자동 */, nullptr, nullptr, 0);
        if (!s) s = H.open(L"YamoonCleanReader", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
        HINTERNET c = nullptr, q = nullptr;
        URL_COMPONENTS uc = {}; uc.dwStructSize = sizeof(uc);
        wchar_t host[256] = {}, upath[1024] = {};
        uc.lpszHostName = host; uc.dwHostNameLength = 256; uc.lpszUrlPath = upath; uc.dwUrlPathLength = 1024;
        const wchar_t* net = L"인터넷에서 음성 파일을 받지 못했습니다. 연결을 확인한 뒤 다시 눌러 주세요. (받은 데까지 이어받습니다)";
        if (s) H.tmo(s, 15000, 15000, 30000, 30000);
        if (s && H.crack(d.url, 0, 0, &uc) && (c = H.conn(s, host, uc.nPort, 0)) != nullptr) q = H.req(c, L"GET", upath, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        wstring rg = have ? L"Range: bytes=" + std::to_wstring(have) + L"-" : L"";
        DWORD code = 0, cl = sizeof(code);
        if (!q || !H.send(q, rg.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : rg.c_str(), (DWORD)-1, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !H.recv(q, nullptr) ||
            !H.head(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &cl, WINHTTP_NO_HEADER_INDEX) || (code != 200 && code != 206)) err = net;
        else {
            if (code == 200) have = 0;
            LARGE_INTEGER at; at.QuadPart = have; SetFilePointerEx(f, at, nullptr, FILE_BEGIN); SetEndOfFile(f);
            std::vector<char> b(1 << 16); DWORD g = 0;
            while (err.empty() && have < d.size) {
                if (g_td.cancel) { err = L"-"; break; }
                if (!H.read(q, b.data(), (DWORD)b.size(), &g) || !g) { err = net; break; }
                DWORD wr = 0;
                if (!WriteFile(f, b.data(), g, &wr, nullptr) || wr != g) { err = L"디스크에 자리가 없거나 음성 폴더에 쓸 수 없습니다."; break; }
                have += g; g_td.got = base + have;
            }
        }
        if (q) H.close(q);
        if (c) H.close(c);
        if (s) H.close(s);
    }
    g_td.got = base + have;
    if (err.empty()) {  // 받은 파일이 정해 둔 그 파일인지
        SetFilePointer(f, 0, nullptr, FILE_BEGIN);
        tts_pack::Sha256 sh; std::vector<char> b(1 << 20); DWORD g = 0;
        while (ReadFile(f, b.data(), (DWORD)b.size(), &g, nullptr) && g) sh.Add(b.data(), g);
        if (have != d.size || sh.Hex() != d.sha) err = L"받은 음성 파일이 올바르지 않아 지웠습니다. 잠시 뒤 다시 눌러 주세요.";
    }
    CloseHandle(f);
    if (!err.empty() && err[0] == L'받') DeleteFileW(path.c_str());
    return err;
}
static bool TtsWriteFile(const wstring& p, const void* d, size_t n) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    bool ok = TtsWriteAll(f, d, (DWORD)n);
    CloseHandle(f);
    return ok;
}
static wstring TtsUnpack(const wstring& tmp, const wstring& pack) {
    TtsRemoveDir(pack);
    if (!CreateDirectoryW(pack.c_str(), nullptr)) return L"음성 폴더를 만들 수 없습니다.";
    const wchar_t* disk = L"음성 파일을 푸는 중 디스크에 쓰지 못했습니다. 남은 자리를 확인해 주세요.";
    {
        HANDLE f = CreateFileW((tmp + L"\\" + kTtsDown[0].part).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) return disk;
        std::string z((size_t)kTtsDown[0].size, '\0');
        bool ok = TtsReadAll(f, &z[0], (DWORD)z.size());
        CloseHandle(f);
        for (int k = 0; k < 2 && ok; ++k) {
            std::string o;
            ok = ZipReadFile(z, std::string("sherpa_onnx/lib/") + kTtsFiles[k].name, o) && TtsWriteFile(pack + L"\\" + TtsW(kTtsFiles[k].name), o.data(), o.size());
        }
        if (!ok) return disk;
    }
    HANDLE f = CreateFileW((tmp + L"\\" + kTtsDown[1].part).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return disk;
    HANDLE o = INVALID_HANDLE_VALUE;
    tts_pack::Bunzip2 bz([&](unsigned char* p, size_t n) { DWORD g = 0; return ReadFile(f, p, (DWORD)n, &g, nullptr) ? (size_t)g : (size_t)0; });
    tts_pack::Untar tar;
    tar.open = [&](const std::string& n, uint64_t) {
        wstring name = n == "LICENSE" ? L"LICENSE-Supertonic.txt" : n == "README.md" ? L"README-Supertonic.md" : L"";
        for (auto& k : kTtsFiles) if (!k.sha && n == k.name) name = TtsW(k.name);  // 아는 파일만 풂
        o = name.empty() ? INVALID_HANDLE_VALUE : CreateFileW((pack + L"\\" + name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        return name.empty() || o != INVALID_HANDLE_VALUE;
    };
    tar.data = [&](const unsigned char* p, size_t n) { return !g_td.cancel && (o == INVALID_HANDLE_VALUE || TtsWriteAll(o, p, (DWORD)n)); };
    tar.close = [&] { if (o != INVALID_HANDLE_VALUE) CloseHandle(o); o = INVALID_HANDLE_VALUE; return true; };
    bool ok = bz.Run([&](const unsigned char* p, size_t n) { return tar.Feed(p, n); }) && tar.Done();
    if (o != INVALID_HANDLE_VALUE) CloseHandle(o);
    CloseHandle(f);
    if (g_td.cancel) return L"-";
    for (auto& k : kTtsFiles) if (TtsFileSize(pack + L"\\" + TtsW(k.name)) != k.size) ok = false;
    static const char note[] = "\xEF\xBB\xBF"
        "이 폴더는 야문 클린리더의 [소리 내어 읽기]에 쓰는 AI 음성 파일입니다.\r\n"
        "지우면 소리 내어 읽기만 쓸 수 없게 되고, 다시 받으면 됩니다. 프로그램 폴더를 옮길 때 함께 옮기면 다시 받지 않아도 됩니다.\r\n\r\n"
        "음성 모델: Supertonic 3 (Copyright Supertone Inc.) - 모델은 BigScience Open RAIL-M 라이선스로 제공되며, 사용 제한 조건이 있습니다.\r\n"
        "  https://huggingface.co/Supertone/supertonic-3\r\n"
        "음성 엔진: sherpa-onnx (Apache License 2.0), ONNX Runtime (MIT License)\r\n"
        "  https://github.com/k2-fsa/sherpa-onnx   https://github.com/microsoft/onnxruntime\r\n";
    TtsWriteFile(pack + L"\\읽어보세요.txt", note, sizeof(note) - 1);
    return ok ? wstring() : wstring(disk);
}
static DWORD WINAPI TtsSetupThread(LPVOID) {
    wstring root = TtsRoot(), tmp = root + L"\\_tmp", pack = root + L"\\_new", err;
    CreateDirectoryW(root.c_str(), nullptr);
    CreateDirectoryW(tmp.c_str(), nullptr);
    TtsHttp H = {};
    if (!H.Load()) err = L"Windows의 인터넷 기능을 쓸 수 없습니다.";
    long long base = 0;
    for (auto& d : kTtsDown) { if (err.empty()) err = TtsFetch(H, d, tmp + L"\\" + d.part, base); base += d.size; }
    if (err.empty()) {
        g_td.state = 2;
        err = TtsUnpack(tmp, pack);
        if (err.empty()) {  // 다 푼 뒤에야 정식 이름으로: 중간에 꺼져도 덜 된 폴더를 쓰지 않음
            TtsRemoveDir(TtsDir());
            bool moved = false;
            for (int k = 0; k < 20 && !(moved = MoveFileExW(pack.c_str(), TtsDir().c_str(), 0) != 0); ++k) Sleep(250);  // 백신이 검사하는 동안 잠깐 잡고 있을 수 있음
            if (!moved) err = L"음성 폴더를 마무리하지 못했습니다. 백신이 파일을 검사 중일 수 있으니 잠시 뒤 다시 눌러 주세요.";
        }
        if (!err.empty()) TtsRemoveDir(pack);
    }
    if (err.empty() || err == L"-") TtsRemoveDir(tmp);
    g_td.err = err;
    g_td.state = err.empty() ? 3 : err == L"-" ? 5 : 4;
    return 0;
}
static long long TtsDownTotal() { return kTtsDown[0].size + kTtsDown[1].size; }
static void TtsDownTick() {
    int st = g_td.state;
    if (st == 1 || st == 2) {
        long long got = g_td.got, tot = TtsDownTotal();
        DWORD now = GetTickCount();
        if (now - g_td.tick >= 1000) { double r = (got - g_td.last) * 1000.0 / (now - g_td.tick); g_td.rate = g_td.rate > 0 ? g_td.rate * 0.6 + r * 0.4 : r; g_td.last = got; g_td.tick = now; }
        int pct = st == 2 ? 100 : (int)(got * 100 / tot);
        wchar_t sp[32]; swprintf(sp, 32, L"%.1f", std::max(0.0, g_td.rate) / 1e6);
        g_statusMsg = st == 2 ? wstring(L"AI 음성 파일을 확인하고 푸는 중입니다… (1분 안팎)") :
            L"AI 음성 내려받는 중  " + std::to_wstring(pct) + L"%   " + std::to_wstring(got / 1000000) + L" / " + std::to_wstring(tot / 1000000) + L"MB   초당 " + sp + L"MB   ·   취소: 스피커 단추";
        g_statusOk = false;
        if (g_ttsDl != pct) { g_ttsDl = pct; TtsButtons(); }
        InvalidateRect(g_hwnd, &g_rcStatus, FALSE);
        return;
    }
    KillTimer(g_hwnd, TIMER_TTSDL);
    g_ttsDl = -1; g_td.state = 0;
    TtsButtons();
    if (st == 5) { SetStatus(L"AI 음성 내려받기를 취소했습니다."); return; }
    if (st == 4) { SetStatus(g_td.err); MessageBoxW(g_hwnd, (g_td.err + L"\n\n다른 기능은 그대로 쓸 수 있습니다.").c_str(), L"소리 내어 읽기", MB_ICONINFORMATION); return; }
    SetStatus(L"AI 음성 설치를 마쳤습니다. 목소리(여성 · 남성)와 빠르기는 스피커 옆 ▾에서 바꿀 수 있습니다.");
    g_statusOk = true;
    if (g_reading && !g_readEdit && !g_text.empty() && !g_busy && IsWindowEnabled(g_hwnd) &&
        MessageBoxW(g_hwnd, L"AI 음성 설치를 마쳤습니다.\n이제 인터넷 없이도 쓸 수 있습니다.\n\n목소리(여성 · 남성)와 빠르기는 스피커 옆 ▾에서 언제든 바꿀 수 있습니다.\n\n지금 보이는 곳부터 읽을까요?", L"소리 내어 읽기", MB_YESNO | MB_ICONQUESTION) == IDYES) TtsStart(-1);
}
// 처음 누르면: 무엇을 얼마나 받는지 알리고 물어봄
static void TtsAsk() {
    if (g_ttsDl >= 0) return;
    typedef LONG(WINAPI * VerFn)(OSVERSIONINFOW*);
    OSVERSIONINFOW ov = {sizeof(ov)};
    VerFn vf = (VerFn)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (vf && vf(&ov) == 0 && ov.dwMajorVersion < 10) { MessageBoxW(g_hwnd, L"소리 내어 읽기는 Windows 10 이상에서 쓸 수 있습니다.\n다른 기능은 그대로 쓸 수 있습니다.", L"소리 내어 읽기", MB_ICONINFORMATION); return; }
    wstring root = TtsRoot();
    bool had = GetFileAttributesW(root.c_str()) != INVALID_FILE_ATTRIBUTES;
    CreateDirectoryW(root.c_str(), nullptr);
    if (!TtsWriteFile(root + L"\\_test", "1", 1)) {
        MessageBoxW(g_hwnd, L"프로그램 폴더에 파일을 쓸 수 없어 음성을 받을 수 없습니다.\n\n프로그램 폴더를 문서나 바탕 화면처럼 쓸 수 있는 곳으로 옮긴 뒤 다시 눌러 주세요.", L"소리 내어 읽기", MB_ICONINFORMATION);
        return;
    }
    DeleteFileW((root + L"\\_test").c_str());
    ULARGE_INTEGER fr = {};
    if (GetDiskFreeSpaceExW(root.c_str(), &fr, nullptr, nullptr) && fr.QuadPart < 400ull * 1000 * 1000) {
        if (!had) RemoveDirectoryW(root.c_str());
        MessageBoxW(g_hwnd, L"디스크에 남은 자리가 모자랍니다. 400MB 이상 비운 뒤 다시 눌러 주세요.", L"소리 내어 읽기", MB_ICONINFORMATION);
        return;
    }
    wstring body = L"소설을 자연스러운 AI 목소리로 읽어 줍니다. 처음 한 번만 받으면 그 뒤로는 인터넷 없이 쓸 수 있습니다.\n\n"
                   L"  · 여성 · 남성 목소리가 함께 들어 있습니다. 스피커 옆 ▾에서 언제든 바꿀 수 있습니다.\n"
                   L"  · 받는 크기: 약 " + std::to_wstring((TtsDownTotal() + 500000) / 1000000) + L"MB   (설치한 뒤 약 170MB)\n"
                   L"  · 받는 곳: " + root + L"\n"
                   L"  · 글은 이 컴퓨터 안에서만 읽고 밖으로 보내지 않습니다.\n\n"
                   L"음성 모델 Supertonic 3 (Supertone), 음성 엔진 sherpa-onnx";
    TASKDIALOG_BUTTON btns[] = {{IDOK, L"내려받기"}, {IDCANCEL, L"취소"}};
    TASKDIALOGCONFIG tc = {};
    tc.cbSize = sizeof(tc);
    tc.hwndParent = g_hwnd;
    tc.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
    tc.pszWindowTitle = L"소리 내어 읽기";
    tc.pszMainIcon = TD_INFORMATION_ICON;
    tc.pszMainInstruction = L"AI 음성 파일을 내려받을까요?";
    tc.pszContent = body.c_str();
    tc.cButtons = 2; tc.pButtons = btns; tc.nDefaultButton = IDOK;
    int pressed = 0;
    typedef HRESULT(WINAPI * TaskDlgFn)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    HMODULE cc = GetModuleHandleW(L"comctl32.dll");
    TaskDlgFn td = cc ? (TaskDlgFn)(void*)GetProcAddress(cc, "TaskDialogIndirect") : nullptr;
    if (!td || FAILED(td(&tc, &pressed, nullptr, nullptr))) pressed = MessageBoxW(g_hwnd, (L"AI 음성 파일을 내려받을까요?\n\n" + body).c_str(), L"소리 내어 읽기", MB_OKCANCEL | MB_ICONQUESTION);
    if (pressed != IDOK) { if (!had) RemoveDirectoryW(root.c_str()); SetFocus(g_dst); return; }
    g_td.cancel = 0; g_td.got = 0; g_td.err.clear(); g_td.last = 0; g_td.rate = 0; g_td.tick = GetTickCount(); g_td.state = 1;
    HANDLE th = CreateThread(nullptr, 0, TtsSetupThread, nullptr, 0, nullptr);
    if (!th) { g_td.state = 0; SetStatus(L"내려받기를 시작하지 못했습니다."); return; }
    CloseHandle(th);
    g_ttsDl = 0;
    TtsButtons();
    SetTimer(g_hwnd, TIMER_TTSDL, 300, nullptr);
    SetFocus(g_dst);
}
static void TtsCancelDown() {
    if (MessageBoxW(g_hwnd, L"AI 음성 내려받기를 취소할까요?", L"소리 내어 읽기", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) g_td.cancel = 1;
}

// ---------------------------------------------------------------------------
// 단추: 읽기 / 잠시 멈춤 / 계속
#include "tts_save.inc"
static void TtsToggle() {
    HideTip();
    if (g_ttsSv >= 0) { TsvAskCancel(); return; }
    if (g_ttsDl >= 0) { TtsCancelDown(); return; }
    if (!g_ttsOn) TtsStart(-1);
    else TtsPause(g_ttsOn != 2);
    SetFocus(g_dst);
}
static void TtsAgain() {  // 낭독 방식이나 목소리를 바꿨을 때: 읽던 문장부터 새로
    if (!g_ttsOn || g_tr.q.empty()) return;
    const long c = g_tr.q.front().s.a;
    TtsMark(-1, -1);
    TtsSeek(c, true);
    if (g_ttsOn == 1) g_ttsOn = 3;
}
static void ShowTtsMenu(HWND anchor, HWND btn) {
    HideTip();
    const bool inst = TtsInstalled(), feel = TtsFeel(), male = TtsMale();
    const int talk = TtsTalk();
    enum { mSpeed = 1, mFemale = 20, mMale, mStop, mGet, mFolder, mRemove, mSaveSel, mSaveChap, mSaveHere, mSaveAll, mSaveStop, mPlain, mFeel, mTalk0, mTalk1, mTalk2 };
    HMENU m = CreatePopupMenu();
    auto item = [](HMENU h, int id, const wstring& t, bool on = false, bool gray = false) { AppendMenuW(h, MF_STRING | (on ? MF_CHECKED : 0) | (gray ? MF_GRAYED : 0), (UINT_PTR)id, t.c_str()); };
    auto sub = [&](HMENU h, const wstring& t) { AppendMenuW(m, MF_POPUP, (UINT_PTR)h, t.c_str()); };
    auto line = [&] { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
    item(m, mPlain, L"기본 낭독", !feel);
    item(m, mFeel, L"감정 낭독", feel);
    line();
    HMENU w = CreatePopupMenu();
    item(w, mFemale, L"여성", !male); item(w, mMale, L"남성", male);
    sub(w, wstring(L"지문 목소리\t") + (male ? L"남성" : L"여성"));
    w = CreatePopupMenu();
    item(w, mTalk0, L"지문과 같게", talk == 0); item(w, mTalk1, L"여성", talk == 1); item(w, mTalk2, L"남성", talk == 2);
    sub(w, wstring(L"대사 목소리\t") + (talk == 0 ? L"지문과 같게" : talk == 1 ? L"여성" : L"남성"));
    w = CreatePopupMenu();
    int now = TtsSpeed(), n = (int)(sizeof(kTtsSpeeds) / sizeof(*kTtsSpeeds));
    for (int k = 0; k < n; ++k) item(w, mSpeed + k, TtsSpeedText(kTtsSpeeds[k]), kTtsSpeeds[k] == now);
    sub(w, L"빠르기\t" + TtsSpeedText(now));
    line();
    if (inst) {
        if (g_ttsSv >= 0) item(m, mSaveStop, L"mp3 저장 취소…\t" + std::to_wstring(g_ttsSv) + L"%");
        else {
            const bool can = g_reading && !g_text.empty() && !g_busy;
            CHARRANGE cr = {}; if (can) SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
            w = CreatePopupMenu();
            item(w, mSaveSel, L"선택한 부분…", false, cr.cpMax <= cr.cpMin);
            item(w, mSaveChap, L"지금 회차…", false, !can);
            item(w, mSaveHere, L"여기부터 끝까지…", false, !can);
            item(w, mSaveAll, L"글 전체…", false, !can);
            sub(w, L"mp3로 저장");
        }
        w = CreatePopupMenu();
        item(w, mFolder, L"AI 음성 폴더 열기"); item(w, mRemove, L"AI 음성 지우기…", false, g_ttsSv >= 0);
        sub(w, L"AI 음성 관리");
    } else item(m, mGet, g_ttsDl >= 0 ? L"AI 음성 내려받는 중…" : L"AI 음성 내려받기…", false, g_ttsDl >= 0);
    if (g_ttsOn) { line(); item(m, mStop, L"읽기 끝내기\tEsc"); }
    RECT r; GetWindowRect(anchor, &r);
    int cmd = TrackBtnMenu(m, btn, TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom);
    DestroyMenu(m);
    if (cmd >= mSpeed && cmd < mSpeed + n) { if (kTtsSpeeds[cmd - mSpeed] != now) TtsSetSpeed(kTtsSpeeds[cmd - mSpeed]); }
    else if (cmd == mFemale || cmd == mMale || cmd == mPlain || cmd == mFeel || (cmd >= mTalk0 && cmd <= mTalk2)) {
        const wstring was = TtsVoiceText();
        if (cmd == mFemale || cmd == mMale) IniSet(L"ttsvoice", cmd == mMale ? 1 : 0);
        else if (cmd == mPlain || cmd == mFeel) IniSet(L"ttsfeel", cmd == mFeel ? 1 : 0);
        else IniSet(L"ttstalk", cmd - mTalk0);
        if (TtsVoiceText() != was) {
            TtsAgain();
            SetStatus(cmd == mFeel ? wstring(L"감정 낭독: 대사의 느낌에 따라 빠르기와 높낮이를 바꿔 읽습니다. 어색하면 [기본 낭독]으로 바꾸세요.") : L"소리 내어 읽기: " + TtsVoiceText());
        }
    }
    else if (cmd == mStop) AutoStop(L"소리 내어 읽기를 끝냈습니다.");
    else if (cmd == mGet) TtsAsk();
    else if (cmd == mSaveStop) TsvAskCancel();
    else if (cmd >= mSaveSel && cmd <= mSaveAll) TsvMenu(cmd - mSaveSel);
    else if (cmd == mFolder) ShellExecuteW(g_hwnd, L"open", TtsDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    else if (cmd == mRemove && MessageBoxW(g_hwnd, L"AI 음성 파일(약 170MB)을 지울까요?\n소리 내어 읽기를 다시 쓰려면 새로 받아야 합니다.\n저장해 둔 mp3 파일은 지우지 않습니다.", L"소리 내어 읽기", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
        AutoStop(nullptr);
        HANDLE p = nullptr;
        if (g_tw.proc) DuplicateHandle(GetCurrentProcess(), g_tw.proc, GetCurrentProcess(), &p, SYNCHRONIZE, FALSE, 0);
        TtsWorkerStop();
        if (p) { WaitForSingleObject(p, 5000); CloseHandle(p); }  // 쓰던 DLL을 놓을 때까지
        TtsRemoveDir(TtsDir());
        RemoveDirectoryW(TtsRoot().c_str());
        SetStatus(TtsFileSize(TtsDir() + L"\\onnxruntime.dll") < 0 ? L"AI 음성 파일을 지웠습니다." : L"일부 파일을 지우지 못했습니다. 프로그램을 껐다 켠 뒤 다시 해 주세요.");
    }
    if (g_reading) SetFocus(g_dst);
}
static bool TtsKey(WPARAM wp, LPARAM lp) {  // 읽는 중의 키 (처리했으면 참)
    if (GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0) return false;
    switch (wp) {
    case VK_SPACE: if (!(lp & (1 << 30))) TtsPause(g_ttsOn != 2); return true;
    case VK_LEFT: TtsStep(-1); return true;
    case VK_RIGHT: TtsStep(1); return true;
    case VK_UP: TtsSpeedStep(1); return true;
    case VK_DOWN: TtsSpeedStep(-1); return true;
    }
    return false;
}
static void TtsShutdown() {  // 프로그램을 닫을 때
    g_td.cancel = 1;
    g_ttsOn = 0;
    TsvAbort();
    g_ta.Close();
    TtsWorkerStop();
}

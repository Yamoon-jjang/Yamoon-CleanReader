// 야문 클린리더 - 소리 내어 읽기를 음성 파일(mp3)로 저장 (v2.12.0). tts.inc가 불러 씀.
// - 저장을 시작할 때의 글을 떠서 따로 만듦: 저장하는 동안 글을 읽거나 다른 글을 열어도 됨
// - 문장 나누기 · 읽는 규칙 · 쉬는 길이는 듣기와 같음. mp3 변환은 Windows에 들어 있는 것을 쓰고, 없는 PC에서는 wav로 저장
// - 만드는 중에는 "이름.저장중.mp3"에 쓰고 다 만든 뒤에 이름을 바꿈: 덜 된 파일이 완성된 것처럼 남지 않음
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

static const int kTsvRate = 44100, kTsvBytes = 8000;   // 44.1kHz 모노, 64kbps
static const GUID kMfMajor = {0x48eba18e, 0xf8c9, 0x4687, {0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f}};
static const GUID kMfSub = {0xf7e34c9a, 0x42e8, 0x4714, {0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5}};
static const GUID kMfAudio = {0x73647561, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID kMfPcm = {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID kMfMp3 = {0x00000055, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID kMfChan = {0x37e48bf5, 0x645e, 0x4c5b, {0x89, 0xde, 0xad, 0xa9, 0xe2, 0x9b, 0x69, 0x6a}};
static const GUID kMfRate = {0x5faeeae7, 0x0290, 0x4c31, {0x9e, 0x8a, 0xc5, 0x34, 0xf6, 0x8d, 0x9d, 0xba}};
static const GUID kMfAvg = {0x1aab75c8, 0xcfef, 0x451c, {0xab, 0x95, 0xac, 0x03, 0x4b, 0x8e, 0x17, 0x31}};
static const GUID kMfBlock = {0x322de230, 0x9eeb, 0x43bd, {0xab, 0x7a, 0xff, 0x41, 0x22, 0x51, 0x54, 0x1d}};
static const GUID kMfBits = {0xf2deb57f, 0x40fa, 0x4764, {0xaa, 0x33, 0xed, 0x4f, 0x2d, 0x1f, 0xf6, 0x69}};
static const GUID kMfIidType = {0x44ae0fa8, 0xea31, 0x4109, {0x8d, 0x2e, 0x4c, 0xae, 0x49, 0x97, 0xc5, 0x55}};  // IMFMediaType

template <class T> static void TsvRel(T*& p) { if (p) { p->Release(); p = nullptr; } }
// Windows의 미디어 기능은 쓸 때만 불러옴 (Windows 7 · N 버전에서도 프로그램은 그대로 켜지게)
static struct TsvMf {
    int st = 0;  // 0 아직, 1 됨, 2 없음
    decltype(&MFCreateMediaType) type; decltype(&MFCreateSample) sample; decltype(&MFCreateMemoryBuffer) buffer;
    decltype(&MFCreateSinkWriterFromURL) sink; decltype(&MFTranscodeGetAudioOutputAvailableTypes) types;
    bool Load() {
        if (st) return st == 1;
        st = 2;
        HMODULE a = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), b = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), c = LoadLibraryExW(L"mf.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!a || !b || !c) return false;
        auto start = (decltype(&MFStartup))(void*)GetProcAddress(a, "MFStartup");
        type = (decltype(type))(void*)GetProcAddress(a, "MFCreateMediaType");
        sample = (decltype(sample))(void*)GetProcAddress(a, "MFCreateSample");
        buffer = (decltype(buffer))(void*)GetProcAddress(a, "MFCreateMemoryBuffer");
        sink = (decltype(sink))(void*)GetProcAddress(b, "MFCreateSinkWriterFromURL");
        types = (decltype(types))(void*)GetProcAddress(c, "MFTranscodeGetAudioOutputAvailableTypes");
        if (!start || !type || !sample || !buffer || !sink || !types || FAILED(start(MF_VERSION, MFSTARTUP_LITE))) return false;
        st = 1;
        return true;
    }
} g_mf;

// 파일 하나 쓰기 (mp3 또는 wav)
struct TsvOut {
    IMFSinkWriter* w = nullptr; DWORD idx = 0;
    HANDLE f = INVALID_HANDLE_VALUE;
    long long n = 0;  // 쓴 표본 수
    bool Open(const wstring& path, bool mp3) {
        n = 0;
        if (!mp3) {
            f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            return f != INVALID_HANDLE_VALUE && WavHead();
        }
        IMFCollection* all = nullptr; IMFMediaType *out = nullptr, *in = nullptr;
        if (SUCCEEDED(g_mf.types(kMfMp3, 0x3F /* MFT_ENUM_FLAG_ALL */, nullptr, &all)) && all) {
            DWORD c = 0; all->GetElementCount(&c);
            for (DWORD k = 0; k < c && !out; ++k) {
                IUnknown* u = nullptr; IMFMediaType* t = nullptr;
                if (SUCCEEDED(all->GetElement(k, &u)) && u && SUCCEEDED(u->QueryInterface(kMfIidType, (void**)&t)) && t) {
                    UINT32 r = 0, ch = 0, by = 0;
                    t->GetUINT32(kMfRate, &r); t->GetUINT32(kMfChan, &ch); t->GetUINT32(kMfAvg, &by);
                    if (r == (UINT32)kTsvRate && ch == 1 && by == (UINT32)kTsvBytes) { out = t; t = nullptr; }
                }
                TsvRel(t); TsvRel(u);
            }
        }
        TsvRel(all);
        bool ok = out && SUCCEEDED(g_mf.type(&in)) && SUCCEEDED(g_mf.sink(path.c_str(), nullptr, nullptr, &w)) && SUCCEEDED(w->AddStream(out, &idx));
        if (ok) {
            in->SetGUID(kMfMajor, kMfAudio); in->SetGUID(kMfSub, kMfPcm);
            in->SetUINT32(kMfChan, 1); in->SetUINT32(kMfRate, (UINT32)kTsvRate); in->SetUINT32(kMfBits, 16);
            in->SetUINT32(kMfBlock, 2); in->SetUINT32(kMfAvg, (UINT32)kTsvRate * 2);
            ok = SUCCEEDED(w->SetInputMediaType(idx, in, nullptr)) && SUCCEEDED(w->BeginWriting());
        }
        TsvRel(in); TsvRel(out);
        if (!ok) TsvRel(w);
        return ok;
    }
    bool WavHead() {
        DWORD data = (DWORD)(n * 2);
        struct { char a[4]; DWORD len; char b[8]; DWORD sz; WORD fmt, ch; DWORD rate, bytes; WORD al, bits; char d[4]; DWORD dn; } h =
            {{'R', 'I', 'F', 'F'}, data + 36, {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}, 16, 1, 1, (DWORD)kTsvRate, (DWORD)kTsvRate * 2, 2, 16, {'d', 'a', 't', 'a'}, data};
        static_assert(sizeof(h) == 44, "wav");
        return TtsWriteAll(f, &h, sizeof(h));
    }
    bool Write(const std::vector<short>& p) {
        if (p.empty()) return true;
        DWORD bytes = (DWORD)(p.size() * 2);
        bool ok;
        if (!w) ok = (n + (long long)p.size()) * 2 < 0xFFFF0000LL && TtsWriteAll(f, p.data(), bytes);  // wav는 4GB까지
        else {
            IMFMediaBuffer* b = nullptr; IMFSample* s = nullptr; BYTE* d = nullptr;
            ok = SUCCEEDED(g_mf.buffer(bytes, &b)) && SUCCEEDED(b->Lock(&d, nullptr, nullptr));
            if (ok) { memcpy(d, p.data(), bytes); b->Unlock(); b->SetCurrentLength(bytes); }
            LONGLONG t0 = n * 10000000LL / kTsvRate, t1 = (n + (long long)p.size()) * 10000000LL / kTsvRate;
            ok = ok && SUCCEEDED(g_mf.sample(&s)) && SUCCEEDED(s->AddBuffer(b)) && SUCCEEDED(s->SetSampleTime(t0)) && SUCCEEDED(s->SetSampleDuration(t1 - t0)) && SUCCEEDED(w->WriteSample(idx, s));
            TsvRel(s); TsvRel(b);
        }
        n += (long long)p.size();
        return ok;
    }
    bool Close(bool keep) {
        bool ok = true;
        if (w) { if (keep) ok = SUCCEEDED(w->Finalize()); TsvRel(w); }
        if (f != INVALID_HANDLE_VALUE) {
            if (keep) ok = SetFilePointer(f, 0, nullptr, FILE_BEGIN) == 0 && WavHead();
            CloseHandle(f); f = INVALID_HANDLE_VALUE;
        }
        return ok;
    }
};
static bool TsvMp3Probe() {
#ifdef TTS_TEST
    if (GetEnvironmentVariableW(L"YCR_WAV", nullptr, 0)) return false;
#endif
    if (!g_mf.Load()) return false;
    wchar_t dir[MAX_PATH + 1]; DWORD k = GetTempPathW(MAX_PATH, dir);
    if (!k || k > MAX_PATH) return false;
    wstring p = wstring(dir, k) + L"YamoonCleanReader_" + std::to_wstring(GetCurrentProcessId()) + L".mp3";
    TsvOut o;
    const bool ok = o.Open(p, true) && o.Write(std::vector<short>(kTsvRate / 2, 0)) && o.Close(true);
    if (!ok) o.Close(false);
    DeleteFileW(p.c_str());
    return ok;
}
static DWORD WINAPI TsvMp3Thread(LPVOID r) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    *(bool*)r = TsvMp3Probe();
    CoUninitialize();
    return 0;
}
static bool TsvMp3Ok() {  // 이 PC에서 mp3를 만들 수 있는지 (한 번만 확인). 저장할 때와 같은 조건의 스레드에서 확인해야 결과가 같음
    static int st = 0;
    if (st) return st == 1;
    bool ok = false;
    HANDLE th = CreateThread(nullptr, 0, TsvMp3Thread, &ok, 0, nullptr);
    if (!th) return false;
    WaitForSingleObject(th, INFINITE); CloseHandle(th);
    st = ok ? 1 : 2;
    return ok;
}

// ---------------------------------------------------------------------------
// 만드는 일 (따로 도는 스레드)
struct TsvFile { size_t a, b; wstring path; };
static struct TsvJob {
    std::atomic<int> state{0}, cancel{0}, file{0}, saved{0};  // state 1 만드는 중, 3 끝, 4 실패, 5 취소
    std::atomic<size_t> done{0}; std::atomic<long long> ms{0};  // 지난 글자 수, 만든 소리 길이
    size_t total = 0;
    U32 t; std::vector<size_t> skip; std::vector<TsvFile> files; tts_text::Dict dict;
    int speed = 100, sid = 0, talkSid = 0; bool mp3 = true, feel = false;
    wstring err, last; DWORD t0 = 0;
    HANDLE th = nullptr;
    CRITICAL_SECTION cs; bool csOk = false; HANDLE job[4] = {};  // 취소할 때 바로 끝낼 음성 프로세스들
} g_ts;
// 문장을 몇 개씩 동시에 만들지: 이 PC의 코어 수와 남은 메모리로 정함 (한 개에 메모리 약 400MB)
struct TsvPlan { int jobs = 1, threads = 1; double power = 1; };  // power: 한 스레드로 한 문장씩 만들 때를 1로 본 속도 어림
static TsvPlan TsvPlanFor(int cores, long long freeMb) {
    static const double gain[5] = {0, 1, 1.7, 2.2, 2.6};  // 한 문장에 스레드를 늘려 얻는 속도 (늘릴수록 효과가 줄어듦)
    TsvPlan best;
    const long long room = std::max(1LL, std::min(4LL, (freeMb - 800) / 450));
    for (int j = 1; j <= room && j <= std::max(1, cores); ++j) {
        const int t = std::max(1, std::min(4, cores / j));
        if (j * gain[t] > best.power + 0.01) { best.jobs = j; best.threads = t; best.power = j * gain[t]; }
    }
    return best;
}
static TsvPlan TsvPlanNow() {
    int cores = 0;
    DWORD len = 0;
    GetLogicalProcessorInformation(nullptr, &len);
    std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> v(len / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION) + 1);
    len = (DWORD)(v.size() * sizeof(v[0]));
    if (GetLogicalProcessorInformation(v.data(), &len)) for (size_t i = 0; i < len / sizeof(v[0]); ++i) if (v[i].Relationship == RelationProcessorCore) ++cores;
    SYSTEM_INFO si; GetSystemInfo(&si);
    if (cores <= 0) cores = std::max(1, (int)si.dwNumberOfProcessors / 2);
    MEMORYSTATUSEX m = {sizeof(m)};
    const long long mb = GlobalMemoryStatusEx(&m) ? (long long)(m.ullAvailPhys >> 20) : 0;
#ifdef TTS_TEST
    wchar_t e[16]; if (GetEnvironmentVariableW(L"YCR_JOBS", e, 16)) { TsvPlan p; p.jobs = std::max(1, std::min(4, _wtoi(e))); p.threads = std::max(1, std::min(4, cores / p.jobs)); return p; }
#endif
    return TsvPlanFor(cores, mb);
}
static void TsvProcEnd(TtsProc& p, int k) {
    EnterCriticalSection(&g_ts.cs); g_ts.job[k] = nullptr; LeaveCriticalSection(&g_ts.cs);
    if (p.in) CloseHandle(p.in);
    if (p.out) CloseHandle(p.out);
    if (p.job) CloseHandle(p.job);
    if (p.proc) { if (!p.job) TerminateProcess(p.proc, 0); CloseHandle(p.proc); }
    p = TtsProc();
}
static int TsvProcStart(TtsProc& p, int k, int threads) {  // 0 됨, 2 음성 파일이 달라짐, 그 밖 실패
    EnterCriticalSection(&g_ts.cs);  // 한 번에 하나씩 켬: 물려주는 통로가 다른 음성 프로세스로 새지 않게
    const bool ok = !g_ts.cancel && TtsSpawn(p, threads);
    if (ok) g_ts.job[k] = p.job;
    LeaveCriticalSection(&g_ts.cs);
    if (!ok) return 9;
    TtsAns r;
    if (!TtsReadAll(p.out, &r, sizeof(r)) || r.magic != kTtsMagic) return 9;
    return r.samples < 0 ? (r.rate ? r.rate : 9) : 0;
}
static bool TsvSay(TtsProc& p, DWORD id, const tts_text::Seg& s, std::vector<short>& pcm, int& rate) {  // 거짓: 음성 프로세스가 끝남
    std::string say = TtsU8(s.say);
    TtsReq q = {kTtsMagic, id, g_ts.speed / 100.0f * s.speed / s.pitch, s.talk ? g_ts.talkSid : g_ts.sid, (DWORD)say.size(), {}};
    strncpy(q.lang, s.lang, 3);
    TtsAns r;
    pcm.clear();
    if (!TtsWriteAll(p.in, &q, sizeof(q)) || !TtsWriteAll(p.in, say.data(), q.bytes)) return false;
    if (!TtsReadAll(p.out, &r, sizeof(r)) || r.magic != kTtsMagic || r.id != id || r.samples > 44100 * 600) return false;
    rate = r.rate;
    if (r.samples > 0) { pcm.resize((size_t)r.samples); if (!TtsReadAll(p.out, pcm.data(), (DWORD)r.samples * 2)) return false; }
    return true;
}
// 여러 문장을 동시에 만들고, 파일에는 글 차례대로 씀
struct TsvItem { tts_text::Seg s; size_t file = 0, done = 0; std::vector<short> pcm; int rate = 0; bool ok = false; };
struct TsvPool {
    CRITICAL_SECTION cs; CONDITION_VARIABLE cv;
    std::deque<std::shared_ptr<TsvItem>> todo;
    int alive = 0, threads = 1, why = 9; bool quit = false; std::atomic<DWORD> id{0};
};
struct TsvHand { TsvPool* pool; int k; };
static DWORD WINAPI TsvMaker(LPVOID arg) {  // 음성 프로세스 하나를 맡아 문장을 만듦
    const TsvHand h = *(TsvHand*)arg;
    TsvPool& P = *h.pool;
    TtsProc p;
    int st = TsvProcStart(p, h.k, P.threads), bad = 0;
    while (!st) {
        std::shared_ptr<TsvItem> it;
        EnterCriticalSection(&P.cs);
        while (P.todo.empty() && !P.quit) SleepConditionVariableCS(&P.cv, &P.cs, INFINITE);
        if (!P.quit) { it = P.todo.front(); P.todo.pop_front(); }
        LeaveCriticalSection(&P.cs);
        if (!it) break;
        std::vector<short> pcm; int rate = 0;
        bool ok = TsvSay(p, ++P.id, it->s, pcm, rate);
        while (!ok && !g_ts.cancel && !st) {  // 갑자기 끝나면 다시 켜서 그 문장부터
            TsvProcEnd(p, h.k);
            st = ++bad > 3 ? 8 : TsvProcStart(p, h.k, P.threads);
            if (!st) ok = TsvSay(p, ++P.id, it->s, pcm, rate);
        }
        EnterCriticalSection(&P.cs);
        if (ok) { it->pcm = std::move(pcm); it->rate = rate; it->ok = true; }
        else P.todo.push_front(it);  // 이 프로세스를 못 쓰게 됨: 남은 쪽이 맡음
        LeaveCriticalSection(&P.cs);
        WakeAllConditionVariable(&P.cv);
        if (!ok) break;
    }
    TsvProcEnd(p, h.k);
    EnterCriticalSection(&P.cs);
    --P.alive; if (st) P.why = st;
    LeaveCriticalSection(&P.cs);
    WakeAllConditionVariable(&P.cv);
    return 0;
}
static DWORD WINAPI TsvThread(LPVOID) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);  // 만드는 동안 절전으로 멈추지 않게 (화면은 꺼져도 됨)
    wstring err;
    const wchar_t* diskMsg = L"음성 파일을 쓰지 못했습니다. 디스크에 남은 자리와 저장할 폴더를 확인해 주세요.";
    TsvPool P;
    InitializeCriticalSection(&P.cs); InitializeConditionVariable(&P.cv);
    const TsvPlan plan = TsvPlanNow();
    P.threads = plan.threads;
    HANDLE th[4] = {}; TsvHand hand[4]; int made = 0;
    for (int k = 0; k < plan.jobs; ++k) {
        hand[k] = {&P, k};
        EnterCriticalSection(&P.cs); ++P.alive; LeaveCriticalSection(&P.cs);
        th[made] = CreateThread(nullptr, 0, TsvMaker, &hand[k], 0, nullptr);
        if (th[made]) ++made; else { EnterCriticalSection(&P.cs); --P.alive; LeaveCriticalSection(&P.cs); }
    }
    // 다음 문장: 줄이 끝나는 곳까지 6000자 안팎씩 나눔 (문장 나누기는 줄 단위라 어디서 끊어도 결과가 같음)
    size_t fi = 0, at = g_ts.files.empty() ? 0 : g_ts.files[0].a, passed = 0;
    std::deque<std::shared_ptr<TsvItem>> ready;
    auto next = [&]() -> std::shared_ptr<TsvItem> {
        while (ready.empty() && fi < g_ts.files.size() && !g_ts.cancel) {
            const TsvFile& F = g_ts.files[fi];
            if (at >= F.b) { passed += F.b - F.a; if (++fi < g_ts.files.size()) at = g_ts.files[fi].a; continue; }
            const size_t a = at;
            size_t e = std::min(F.b, a + 6000);
            if (e < F.b) { size_t q = g_ts.t.rfind(U'\n', e); if (q != U32::npos && q >= a) e = q + 1; else { q = g_ts.t.find(U'\n', e); e = q == U32::npos ? F.b : std::min(F.b, q + 1); } }
            std::vector<size_t> sk;
            for (auto i = std::lower_bound(g_ts.skip.begin(), g_ts.skip.end(), a); i != g_ts.skip.end() && *i < e; ++i) sk.push_back(*i - a);
            auto segs = tts_text::Segments(U32(g_ts.t, a, e - a), g_ts.dict, sk, g_ts.feel || g_ts.talkSid != g_ts.sid);
            if (g_ts.feel) tts_text::Feel(g_ts.t, a, segs);
            for (auto& s : segs) {
                auto it = std::make_shared<TsvItem>();
                it->file = fi; it->done = passed + (a - F.a) + s.b; it->s = std::move(s);
                ready.push_back(std::move(it));
            }
            at = e;
        }
        if (ready.empty()) return nullptr;
        auto r = ready.front(); ready.pop_front();
        return r;
    };
    TsvOut o; bool open = false; size_t cur = 0; wstring tmp;
    auto finish = [&](bool whole) {  // 쓰던 파일을 마무리 (whole이 거짓이면 지움)
        if (!open) return;
        open = false;
        const wstring& path = g_ts.files[cur].path;
        const bool ok = o.Close(whole);
        if (whole && ok) {
            bool moved = false;
            for (int q = 0; q < 12 && !(moved = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0); ++q) Sleep(250);  // 백신이 잠깐 잡고 있을 수 있음
            if (moved) { ++g_ts.saved; g_ts.last = path; }
            else err = L"파일을 마무리하지 못했습니다. 같은 이름의 파일이 재생 중이면 닫고 다시 해 주세요.\n" + path;
        } else if (whole) err = diskMsg;
        DeleteFileW(tmp.c_str());
    };
    std::deque<std::shared_ptr<TsvItem>> line;  // 차례를 기다리는 문장
    for (bool end = false; err.empty() && !g_ts.cancel;) {
        while (!end && line.size() < (size_t)plan.jobs * 3) {
            auto it = next();
            if (!it) { end = true; break; }
            line.push_back(it);
            EnterCriticalSection(&P.cs); P.todo.push_back(it); LeaveCriticalSection(&P.cs);
            WakeConditionVariable(&P.cv);
        }
        if (line.empty()) break;
        auto it = line.front(); line.pop_front();
        EnterCriticalSection(&P.cs);
        while (!it->ok && P.alive > 0 && !g_ts.cancel) SleepConditionVariableCS(&P.cv, &P.cs, 500);
        const bool ok = it->ok; const int why = P.why;
        LeaveCriticalSection(&P.cs);
        if (g_ts.cancel) break;
        if (!ok) {
            err = why == 2 ? L"내려받아 둔 AI 음성 파일이 없거나 달라졌습니다. 스피커 옆 ▾ → [AI 음성 관리]에서 [AI 음성 지우기]를 한 뒤 다시 받아 주세요."
                : why == 8 ? L"AI 음성이 자꾸 멈춰 저장을 끝내지 못했습니다." : L"AI 음성을 켜지 못했습니다. 남은 메모리가 1GB 이상인지 확인해 주세요.";
            break;
        }
        if (it->file != cur) { finish(true); if (!err.empty()) break; cur = it->file; }
        g_ts.file = (int)cur;
        g_ts.done = it->done;
        if (it->pcm.empty()) continue;  // 만들지 못한 문장은 건너뜀 (듣기와 같음)
        if (it->rate != kTsvRate) { err = L"이 음성은 저장할 수 없는 형식입니다."; break; }
        TtsFinish(it->pcm, it->rate, it->s.pause, g_ts.speed, {it->s.talk, it->s.speed, it->s.pitch, it->s.gain, it->s.more});
        if (!open) {
            const wstring& path = g_ts.files[cur].path;
            tmp = path.substr(0, path.size() - 4) + L".저장중" + path.substr(path.size() - 4);
            if (!o.Open(tmp, g_ts.mp3)) { o.Close(false); DeleteFileW(tmp.c_str()); err = diskMsg; break; }
            open = true;
        }
        if (!o.Write(it->pcm)) { err = diskMsg; break; }
        g_ts.ms = g_ts.ms + (long long)it->pcm.size() * 1000 / it->rate;
    }
    finish(err.empty() && !g_ts.cancel);
    EnterCriticalSection(&P.cs); P.quit = true; P.todo.clear(); LeaveCriticalSection(&P.cs);
    WakeAllConditionVariable(&P.cv);
    if (!err.empty()) {  // 만들던 문장을 기다리지 않음
        EnterCriticalSection(&g_ts.cs); for (HANDLE j : g_ts.job) if (j) TerminateJobObject(j, 0); g_ts.cancel = 2; LeaveCriticalSection(&g_ts.cs);
    }
    if (made) WaitForMultipleObjects((DWORD)made, th, TRUE, INFINITE);
    for (int k = 0; k < made; ++k) CloseHandle(th[k]);
    DeleteCriticalSection(&P.cs);
    const bool cancelled = g_ts.cancel == 1;
    if (err.empty() && !cancelled && !g_ts.saved) err = L"고른 부분에 이 음성이 읽을 수 있는 글이 없습니다. (중국어는 읽지 못합니다)";
    g_ts.err = err;
    SetThreadExecutionState(ES_CONTINUOUS);
    CoUninitialize();
    g_ts.state = cancelled ? 5 : err.empty() ? 3 : 4;
    return 0;
}
static bool TsvBegin() {  // g_ts의 글·파일·설정을 채운 뒤에 부름
    if (!g_ts.csOk) { InitializeCriticalSection(&g_ts.cs); g_ts.csOk = true; }
    g_ts.cancel = 0; g_ts.file = 0; g_ts.saved = 0; g_ts.done = 0; g_ts.ms = 0; g_ts.err.clear(); g_ts.last.clear();
    g_ts.total = 0; for (auto& f : g_ts.files) g_ts.total += f.b - f.a;
    g_ts.t0 = GetTickCount();
    g_ts.state = 1;
    g_ts.th = CreateThread(nullptr, 0, TsvThread, nullptr, 0, nullptr);
    if (!g_ts.th) g_ts.state = 0;
    return g_ts.th != nullptr;
}
static void TsvCancel() {
    g_ts.cancel = 1;
    EnterCriticalSection(&g_ts.cs);
    for (HANDLE j : g_ts.job) if (j) TerminateJobObject(j, 0);
    LeaveCriticalSection(&g_ts.cs);
}
static void TsvAbort() {  // 프로그램을 닫을 때: 덜 된 파일을 지우고 끝날 때까지 잠깐 기다림
    if (!g_ts.th) return;
    TsvCancel();
    WaitForSingleObject(g_ts.th, 8000);
    CloseHandle(g_ts.th); g_ts.th = nullptr;
}

// ---------------------------------------------------------------------------
// 화면 쪽
struct TsvText {
    U32 t; std::vector<size_t> skip; std::vector<tts_parts::Part> parts;  // 결과 칸의 글, 읽지 않을 줄(글 앞 목차), 회차
    size_t selA = 0, selB = 0, here = 0; int chap = -1;
};
static void TsvRead(TsvText& v) {  // 읽기 모드 결과 칸의 글을 그대로 뜸
    wstring w = TtsRange(0, RichLen(g_dst));
    CHARRANGE cr = {}; SendMessageW(g_dst, EM_EXGETSEL, 0, (LPARAM)&cr);
    // 여기 = 읽는 중인 문장, 아니면 화면에 보이는 마지막에 읽던 문장, 아니면 화면 맨 위
    long top = TopChar(g_dst), here = top;
    bool sentence = true;
    if (g_ttsOn && !g_tr.q.empty()) here = g_tr.q.front().s.a;
    else if (g_ttsLastA >= 0 && g_ttsLastSerial == g_rpTextSerial && TtsVisible(g_ttsLastA)) here = g_ttsLastA;
    else sentence = false;
    if (!sentence) {  // 화면 맨 위가 문장 가운데면 그다음 문장부터 (듣기와 같음)
        long nx = -1; auto s = TtsChunk(TtsParaStart(top), nx);
        for (size_t i = 0; i < s.size(); ++i) { if (s[i].b <= top) continue; if (s[i].a < top - 40 && i + 1 < s.size()) continue; here = s[i].a; break; }
    }
    long sa = std::max(0L, (long)cr.cpMin), sb = std::max(sa, (long)cr.cpMax);
    size_t ia = U32::npos, ib = U32::npos, ih = U32::npos, it = U32::npos;
    v.t.reserve(w.size());
    for (size_t i = 0; i < w.size(); ++i) {
        long at = (long)i;
        if (ia == U32::npos && at >= sa) ia = v.t.size();
        if (ib == U32::npos && at >= sb) ib = v.t.size();
        if (ih == U32::npos && at >= here) ih = v.t.size();
        if (it == U32::npos && at >= top) it = v.t.size();
        char32_t u = (unsigned short)w[i];
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) { u = 0x10000 + ((u - 0xD800) << 10) + (w[i + 1] - 0xDC00); ++i; }
        if (u == '\r' || u == 0x0B) u = '\n';
        v.t += u;
    }
    v.selA = std::min(ia, v.t.size()); v.selB = std::min(ib, v.t.size());
    v.here = std::min(ih, v.t.size()); it = std::min(it, v.t.size());
    if (std::none_of(v.t.begin() + (long)v.selA, v.t.begin() + (long)v.selB, [](char32_t c) { return !tts_parts::Blank(c); })) v.selB = v.selA;
    FindHay();  // 되풀이되는 회차 꼴을 지금 글로 맞춰 둠 ([목차]와 같은 회차)
    TocBlock blk = FindTocBlock(v.t);
    std::vector<size_t> starts;
    ForEachLine(v.t, 0, v.t.size(), U'\n', [&](size_t a, size_t i) {
        if (blk.found && a >= blk.a && a < blk.b) v.skip.push_back(a);
        else if (i > a && IsChapterLine(v.t, a, i)) starts.push_back(a);
        return true;
    });
    v.parts = tts_parts::Chapters(v.t, starts);
    if (!v.parts.empty() && v.parts[0].no == 0) {  // 첫 회차 앞에 읽을 글이 없으면(태그·목차뿐) 파일로 만들지 않음
        U32 pre(v.t, 0, std::min(v.parts[0].b, (size_t)20000));
        if (tts_text::Segments(pre, {}, v.skip).empty()) v.parts.erase(v.parts.begin());
    }
    const size_t at = g_ttsOn ? v.here : std::max(it, std::min(v.here, v.t.size()));
    for (size_t k = 0; k < v.parts.size(); ++k) if (v.parts[k].no > 0 && v.parts[k].a <= at && at < v.parts[k].b) v.chap = (int)k;
    if (v.chap < 0) for (size_t k = 0; k < v.parts.size(); ++k) if (v.parts[k].no > 0) {  // 화면 맨 위가 첫 회차 앞(작품 소개)이면 화면에 보이는 첫 회차
        if (v.parts[k].a > at && TtsVisible(CpOf(v.t, v.parts[k].a))) v.chap = (int)k;
        break;
    }
}
static wstring TsvDur(double sec) {  // 어림 시간
    long m = (long)(sec / 60 + 0.5);
    if (m < 1) return L"1분 안쪽";
    return L"약 " + (m < 60 ? std::to_wstring(m) + L"분" : std::to_wstring(m / 60) + L"시간" + (m % 60 ? L" " + std::to_wstring(m % 60) + L"분" : L""));
}
static double TsvSec(const U32& t, size_t a, size_t b, int speed) { return tts_parts::Weight(t, a, b) / 5.0 * 100 / speed; }  // 쉬는 길이까지 1초에 약 5자
static wstring TsvSizeText(double bytes) { return bytes < 1e6 ? L"1MB 안쪽" : bytes < 1e9 ? L"약 " + std::to_wstring((long)(bytes / 1e6 + 0.5)) + L"MB" : L"약 " + std::to_wstring((long)(bytes / 1e9)) + L"." + std::to_wstring((long)(bytes / 1e8) % 10) + L"GB"; }
static wstring TsvStem() {
    if (g_path.empty()) return L"소리 내어 읽기";
    wstring n = FileName(OutPath(g_path));
    n.resize(n.size() - 4);  // .txt
    if (n.size() > 3 && n.compare(n.size() - 3, 3, L"_정리") == 0) n.resize(n.size() - 3);
    return n;
}
static void TsvAsk(TsvText& v, size_t a, size_t b, const wstring& what, bool canSplit);
static void TsvMenu(int kind) {  // 0 선택한 부분, 1 지금 회차, 2 여기부터 끝까지, 3 글 전체
    if (g_ttsSv >= 0 || !g_reading || g_text.empty() || g_busy) return;
    TsvText v;
    HCURSOR old = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    TsvRead(v);
    SetCursor(old);
    if (kind == 0) TsvAsk(v, v.selA, v.selB, L"선택한 부분", false);
    else if (kind == 2) TsvAsk(v, v.here, v.t.size(), L"여기부터 끝까지", true);
    else if (kind == 3) TsvAsk(v, 0, v.t.size(), L"글 전체", true);
    else if (v.chap < 0) MessageBoxW(g_hwnd, L"지금 보이는 곳의 회차 제목을 찾지 못했습니다.\n\n저장할 부분을 마우스로 끌어 선택한 뒤 [선택한 부분]을 고르거나, [여기부터 끝까지] · [글 전체]를 골라 주세요.", L"음성 파일로 저장", MB_ICONINFORMATION);
    else {
        const tts_parts::Part p = v.parts[(size_t)v.chap];
        TsvAsk(v, p.a, p.b, L"지금 회차  (" + U32ToW(tts_parts::FileTitle(p.title, 30), false) + L")", false);
    }
}
static void TsvAsk(TsvText& v, size_t a, size_t b, const wstring& what, bool canSplit) {
    if (a >= b || a >= v.t.size()) return;
    const wchar_t* title = L"음성 파일로 저장";
    const bool mp3 = TsvMp3Ok();
    const wstring ext = mp3 ? L".mp3" : L".wav";
    const int speed = TtsSpeed();
    const double sec = TsvSec(v.t, a, b, speed);
    std::vector<tts_parts::Part> cut;
    bool byChap = false;
    if (canSplit) {
        cut = tts_parts::Clip(v.parts, a, b);
        byChap = cut.size() > 1;
        if (!byChap) { cut.clear(); if (sec > 5400) cut = tts_parts::ByLength(v.t, a, b, (size_t)(3600 * 5.0 * speed / 100)); }
    }
    const TsvPlan plan = TsvPlanNow();
    const int made = std::max(50, std::min(9000, IniGet(L"ttsmake2", (int)(180 * plan.power))));  // 이 PC에서 1초에 만드는 소리 길이(1/100초). 저장할 때마다 재어 둠
    wstring body = L"  · 범위: " + what + L"\n  · 낭독: " + TtsVoiceText() + L" · 빠르기 " + TtsSpeedText(speed) + L"   (스피커 옆 ▾에서 바꿀 수 있습니다)\n"
                   L"  · 소리 길이: " + TsvDur(sec) + L"   (" + TsvSizeText(sec * (mp3 ? kTsvBytes : kTsvRate * 2)) + L")\n"
                   L"  · 만드는 시간: " + TsvDur(sec * 100 / made) + (plan.jobs > 1 ? L"   (이 PC에 맞춰 " + std::to_wstring(plan.jobs) + L"문장씩 동시에 만듭니다)" : wstring(L"   (PC에 따라 다릅니다)")) + L"\n\n"
                   L"저장하는 동안에도 글을 읽거나 정리할 수 있습니다. 소리 내어 읽기는 저장이 끝난 뒤에 쓸 수 있습니다.";
    if (!mp3) body += L"\n\n이 PC의 Windows에는 mp3를 만드는 기능이 없어 wav 파일로 저장합니다. 크기가 mp3의 약 11배입니다.";
    wstring r1 = byChap ? L"회차마다 파일을 나누어 저장 (" + std::to_wstring(cut.size()) + L"개)" : L"약 1시간 길이로 나누어 저장 (" + std::to_wstring(cut.size()) + L"개)";
    TASKDIALOG_BUTTON btns[] = {{IDOK, L"저장할 곳 고르기"}, {IDCANCEL, L"취소"}};
    TASKDIALOG_BUTTON rad[] = {{100, r1.c_str()}, {101, L"파일 하나로 저장"}};
    TASKDIALOGCONFIG tc = {};
    tc.cbSize = sizeof(tc);
    tc.hwndParent = g_hwnd;
    tc.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
    tc.pszWindowTitle = title;
    tc.pszMainIcon = TD_INFORMATION_ICON;
    tc.pszMainInstruction = mp3 ? L"소리 내어 읽기를 mp3 파일로 저장할까요?" : L"소리 내어 읽기를 wav 파일로 저장할까요?";
    tc.pszContent = body.c_str();
    tc.cButtons = 2; tc.pButtons = btns; tc.nDefaultButton = IDOK;
    if (cut.size() > 1) { tc.cRadioButtons = 2; tc.pRadioButtons = rad; tc.nDefaultRadioButton = 100; }
    int pressed = 0, mode = 100;
    typedef HRESULT(WINAPI * TaskDlgFn)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    HMODULE cc = GetModuleHandleW(L"comctl32.dll");
    TaskDlgFn td = cc ? (TaskDlgFn)(void*)GetProcAddress(cc, "TaskDialogIndirect") : nullptr;
    if (!td || FAILED(td(&tc, &pressed, &mode, nullptr))) pressed = MessageBoxW(g_hwnd, (body + (cut.size() > 1 ? L"\n\n" + r1 + L"합니다." : wstring())).c_str(), title, MB_OKCANCEL | MB_ICONQUESTION);
    if (pressed != IDOK) return;
    const bool split = cut.size() > 1 && mode != 101;

    wchar_t buf[MAX_PATH * 4] = {};
    wstring def = TsvStem();
    if (!canSplit && a < v.t.size()) for (auto& p : v.parts) if (p.no > 0 && p.a == a && p.b == b) {  // 지금 회차: 나누어 저장할 때와 같은 이름
        wchar_t no[16]; swprintf(no, 16, L"_%03d", p.no);
        wstring tt = U32ToW(tts_parts::FileTitle(p.title, 40), false);
        def += no + (tt.empty() ? tt : L"_" + tt);
    }
    wcsncpy(buf, (def + ext).c_str(), MAX_PATH * 4 - 1);
    OPENFILENAMEW of = {};
    of.lStructSize = sizeof(of);
    of.hwndOwner = g_hwnd;
    of.lpstrFilter = mp3 ? L"mp3 음성 파일 (*.mp3)\0*.mp3\0" : L"wav 음성 파일 (*.wav)\0*.wav\0";
    of.lpstrTitle = split ? L"나누어 저장할 폴더와 이름 (뒤에 번호가 붙습니다)" : L"음성 파일로 저장";
    of.lpstrFile = buf;
    of.nMaxFile = MAX_PATH * 4;
    of.lpstrDefExt = mp3 ? L"mp3" : L"wav";
    of.Flags = OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetSaveFileNameW(&of)) return;
    wstring path = buf;
    if (path.size() < 5 || _wcsicmp(path.substr(path.size() - 4).c_str(), ext.c_str()) != 0) path += ext;
    const wstring stem = path.substr(0, path.size() - 4);
    if (!mp3 && !split && sec * kTsvRate * 2 > 3.6e9) {  // wav는 파일 하나에 4GB까지: 몇 시간 만든 뒤에 멈추지 않게 미리 알림
        MessageBoxW(g_hwnd, L"wav 파일 하나에 담기에는 글이 너무 깁니다.\n나누어 저장하거나 범위를 줄여 주세요.", title, MB_ICONINFORMATION);
        return;
    }
    std::vector<TsvFile> files;
    if (!split) files.push_back({a, b, path});
    else for (auto& p : cut) {
        wchar_t no[16]; swprintf(no, 16, L"_%03d", p.no);
        wstring n = stem + no;
        const size_t room = n.size() + 12 < 250 ? 250 - n.size() - 12 : 0;  // 경로가 너무 길어지지 않게
        wstring tt = U32ToW(tts_parts::FileTitle(p.title, std::min<size_t>(40, room / 2)), false);
        files.push_back({p.a, p.b, n + (tt.empty() ? tt : L"_" + tt) + ext});
    }
    size_t exist = 0;
    for (auto& f : files) if (FileExists(f.path)) ++exist;
    if (exist && MessageBoxW(g_hwnd, (files.size() == 1 ? L"같은 이름의 파일이 이미 있습니다.\n\n" + FileName(files[0].path) + L"\n\n새로 만든 파일로 바꿀까요?"
                                      : L"같은 이름의 음성 파일이 이미 " + std::to_wstring(exist) + L"개 있습니다.\n\n새로 만든 파일로 바꿀까요?").c_str(), title, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    ULARGE_INTEGER fr = {};
    const size_t sl = path.find_last_of(L"\\/");
    if (sl != wstring::npos && GetDiskFreeSpaceExW(path.substr(0, sl + 1).c_str(), &fr, nullptr, nullptr) && (double)fr.QuadPart < sec * (mp3 ? kTsvBytes : kTsvRate * 2) * 1.2 + 2e7) {
        MessageBoxW(g_hwnd, L"저장할 디스크에 남은 자리가 모자랍니다. 자리를 비우거나 다른 곳을 골라 주세요.", title, MB_ICONINFORMATION);
        return;
    }
    if (g_ttsOn) AutoStop(nullptr);
    KillTimer(g_hwnd, TIMER_TTSIDLE);
    TtsWorkerStop();  // 듣던 음성 프로세스의 메모리를 돌려줌 (저장은 따로 켬)
    g_ts.t = std::move(v.t); g_ts.skip = std::move(v.skip); g_ts.files = std::move(files);
    g_ts.speed = speed; g_ts.sid = TtsSid(); g_ts.talkSid = TtsSid(true); g_ts.feel = TtsFeel(); g_ts.mp3 = mp3;
    tts_text::ParseDict(WToU32(g_adv.ttsDict.data(), g_adv.ttsDict.size()), g_ts.dict);
    if (!TsvBegin()) { SetStatus(L"음성 파일 저장을 시작하지 못했습니다."); return; }
    g_ttsSv = 0;
    TtsButtons();
    SetTimer(g_hwnd, TIMER_TTSSAVE, 500, nullptr);
    SetStatus(L"음성 파일로 저장하고 있습니다…");
}
static void TsvTick() {
    static wstring mine, other; static DWORD since = 0;
    const int st = g_ts.state;
    const DWORD now = GetTickCount();
    if (st == 1) {
        const size_t done = g_ts.done, tot = std::max<size_t>(1, g_ts.total);
        const int pct = std::min(99, (int)((double)done * 100 / tot));
        if (g_ttsSv != pct) { g_ttsSv = pct; TtsButtons(); }
        if (g_statusMsg != mine && g_statusMsg != other) { other = g_statusMsg; since = now; }  // 다른 안내가 떴으면 잠시 보여 둠
        if (g_statusMsg != mine && now - since < 4000) return;
        wstring m = L"음성 파일 저장 중  " + std::to_wstring(pct) + L"%";
        if (g_ts.files.size() > 1) m += L"   " + std::to_wstring(g_ts.file + 1) + L" / " + std::to_wstring(g_ts.files.size()) + L"번째 파일";
        const DWORD el = now - g_ts.t0;
        if (g_ts.cancel == 1) m = L"음성 파일 저장을 취소하고 있습니다…";
        else {
            if (el > 15000 && done > 300) m += L"   남은 시간 " + TsvDur((double)el / 1000 * (double)(tot - done) / (double)done);
            m += L"   ·   취소: 스피커 단추";
        }
        if (m == g_statusMsg) return;
        g_statusMsg = mine = m; g_statusOk = false; other.clear();
        InvalidateRect(g_hwnd, &g_rcStatus, FALSE);
        return;
    }
    KillTimer(g_hwnd, TIMER_TTSSAVE);
    if (g_ts.th) { WaitForSingleObject(g_ts.th, 5000); CloseHandle(g_ts.th); g_ts.th = nullptr; }
    g_ttsSv = -1; g_ts.state = 0;
    mine.clear(); other.clear();
    const DWORD el = now - g_ts.t0; const long long ms = g_ts.ms;
    if (st == 3 && ms > 20000 && el > 5000) IniSet(L"ttsmake2", (int)std::max<long long>(50, std::min<long long>(9000, ms * 100 / el)));
    U32().swap(g_ts.t); g_ts.skip.clear();
    TtsButtons();
    const int n = g_ts.saved;
    const wstring left = n ? L" 다 만든 파일 " + std::to_wstring(n) + L"개는 남겨 두었습니다." : wstring();
    if (st == 5) { SetStatus(L"음성 파일 저장을 취소했습니다." + left); return; }
    FLASHWINFO fi = {sizeof(fi), g_hwnd, FLASHW_TRAY | FLASHW_TIMERNOFG, 3, 0};
    FlashWindowEx(&fi);
    if (st == 4) { SetStatus(L"음성 파일 저장을 끝내지 못했습니다." + left); MessageBoxW(g_hwnd, (g_ts.err + (left.empty() ? left : L"\n\n" + left.substr(1))).c_str(), L"음성 파일로 저장", MB_ICONWARNING); return; }
    SetStatus(L"음성 파일을 저장했습니다: " + FileName(g_ts.last) + (n > 1 ? L" 등 " + std::to_wstring(n) + L"개" : wstring()) + L"   (소리 길이 " + TsvDur((double)ms / 1000) + L")");
    g_statusOk = true;
}
static void TsvAskCancel() {
    if (MessageBoxW(g_hwnd, L"음성 파일 저장을 취소할까요?\n\n만들던 파일은 지우고, 다 만든 파일은 남겨 둡니다.", L"음성 파일로 저장", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES && g_ts.state == 1) TsvCancel();
    if (g_reading) SetFocus(g_dst);
}
static bool TsvConfirmClose() {  // 닫아도 되면 참
    return g_ttsSv < 0 || MessageBoxW(g_hwnd, L"음성 파일로 저장하는 중입니다.\n닫으면 만들던 파일은 지워집니다. (다 만든 파일은 남습니다)\n\n그래도 닫을까요?", L"음성 파일로 저장", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}
#ifdef TTS_TEST
static int TsvSelfTest() {  // 창 없이: 두 회차를 나누어, 그리고 파일 하나로 저장. mp3가 되면 0, wav로 저장되면 50
    wchar_t me[MAX_PATH * 2]; g_ini.assign(me, GetModuleFileNameW(nullptr, me, MAX_PATH * 2));
    const wstring dir = g_ini.substr(0, g_ini.find_last_of(L"\\/") + 1);
    const bool mp3 = TsvMp3Ok();
    const wstring ext = mp3 ? L".mp3" : L".wav";
    U32 one = U"그는 낡은 문을 열고 천천히 안으로 걸어 들어갔다. 대답은 돌아오지 않았다.\n\n", two = U"\"그게…… 사실은…….\"\n그녀는 말끝을 흐렸다. 오후 12:30이었다.\n";
    U32 t = U"제1화 검은 탑\n\n"; for (int i = 0; i < 6; ++i) t += one;
    t += U"제2화 하얀 밤\n\n"; for (int i = 0; i < 6; ++i) t += two;
    auto parts = tts_parts::Chapters(t, {0, t.find(U"제2화")});
    for (int round = 0; round < 2; ++round) {
        g_ts.t = t; g_ts.speed = 100; g_ts.sid = round ? 8 : 0; g_ts.talkSid = 0; g_ts.feel = round == 1; g_ts.mp3 = mp3; g_ts.files.clear();
        if (round) g_ts.files.push_back({0, t.size(), dir + L"전체" + ext});
        else for (auto& p : parts) g_ts.files.push_back({p.a, p.b, dir + L"회차_" + std::to_wstring(p.no) + ext});
        if (!TsvBegin()) return 20;
        WaitForSingleObject(g_ts.th, INFINITE); CloseHandle(g_ts.th); g_ts.th = nullptr;
        if (g_ts.state != 3) return 30 + g_ts.state;
    }
    return mp3 ? 0 : 50;
}
#endif

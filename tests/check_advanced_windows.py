#!/usr/bin/env python3
"""Compile the actual advanced-settings block of src/main.cpp and exercise it on native Windows.

Not a reimplementation: the code between the "고급 설정 시작" / "고급 설정 끝" markers is
compiled as-is with the real Windows file and profile APIs, then these are checked:
- first run creates the file (UTF-16 with BOM) with every item at its default, and an older
  [다듬기 → 전각→반각] setting in YamoonCleanReader.ini is carried over;
- values edited in Notepad (UTF-8 without BOM, UTF-8 with BOM, UTF-16) are read back;
- a deleted line is refilled with its default while edited values and the explanations stay;
- out-of-range or malformed values fall back to their defaults and are reported by name;
- scene marks: spaces are collapsed, letters/digits/quotes/brackets/periods are refused;
- the main YamoonCleanReader.ini is left alone except that the carried-over [opt] half is removed once,
  so deleting the advanced file later does not bring the old value back;
- misspelled item names are reported;
- resetting writes every default again.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / "src/main.cpp").read_text(encoding="utf-8")
start = src.index("// ==== 고급 설정 시작")
end = src.index("// ==== 고급 설정 끝 ====")
block = src[start:end]

cpp = r"""
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <algorithm>
#include <cassert>
#include <cwctype>
#include <iostream>
#include <string>
#include <vector>
using std::wstring;
static wstring g_ini;
static int ReadAll(const wstring& p, std::string& b) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return -1;
    char buf[65536]; DWORD n = 0; b.clear();
    while (ReadFile(h, buf, sizeof(buf), &n, nullptr) && n) b.append(buf, n);
    CloseHandle(h);
    return (int)b.size();
}
static void WriteRaw(const wstring& p, const std::string& b) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(h != INVALID_HANDLE_VALUE);
    DWORD n = 0; assert(WriteFile(h, b.data(), (DWORD)b.size(), &n, nullptr) && n == b.size());
    CloseHandle(h);
}
static std::string U8(const wstring& w) {
    int m = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string r((size_t)m, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &r[0], m, nullptr, nullptr);
    return r;
}
static wstring FileText(const wstring& p) {  // UTF-16 LE with BOM expected
    std::string b; assert(ReadAll(p, b) >= 2);
    assert((unsigned char)b[0] == 0xFF && (unsigned char)b[1] == 0xFE);
    return wstring((const wchar_t*)(b.data() + 2), (b.size() - 2) / 2);
}
""" + block + r"""
int wmain() {
    wchar_t base[MAX_PATH] = {};
    assert(GetTempPathW(MAX_PATH, base) > 0);
    wstring dir = wstring(base) + L"YamoonAdv_" + std::to_wstring(GetCurrentProcessId()) + L"\\";
    assert(CreateDirectoryW(dir.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS);
    g_ini = dir + L"YamoonCleanReader.ini";
    g_advPath = dir + kAdvFileName;
    const std::string mainIni = "[opt]\r\nhalf=1\r\nscene=1\r\nlonglen=600\r\n[pos]\r\n123=4,5,6\r\n";
    WriteRaw(g_ini, mainIni);

    // 1) first run: file created with defaults; old [opt] half=1 carried over; old [opt] longlen=600 is NOT revived
    AdvLoad();
    assert(g_advWarn.empty());
    assert(g_adv.fullHalf == 1 && g_adv.longLen == 400 && g_adv.ruleLen == 12 && g_adv.sceneMark == L"* * *");
    assert(g_adv.recentMax == 20 && g_adv.posMax == 150 && g_adv.autoExtra == 0);
    wstring t = FileText(g_advPath);
    for (auto& it : kAdvItems) { assert(t.find(wstring(it.key) + L"=") != wstring::npos); assert(t.find(it.help) != wstring::npos); }
    assert(t.find(L"[advanced]") != wstring::npos && t.find(L"fullhalf=1\r\n") != wstring::npos && t.find(L"longlen=400\r\n") != wstring::npos);
    // the old value is removed once carried over; every other main-ini entry stays
    assert(GetPrivateProfileIntW(L"opt", L"half", 7, g_ini.c_str()) == 7);
    assert(GetPrivateProfileIntW(L"opt", L"scene", 0, g_ini.c_str()) == 1 && GetPrivateProfileIntW(L"opt", L"longlen", 0, g_ini.c_str()) == 600);
    assert(GetPrivateProfileIntW(L"pos", L"123", 0, g_ini.c_str()) == 4);
    std::string mainAfter; ReadAll(g_ini, mainAfter);
    assert(AdvChanged(false).size() == 1 && AdvChanged(false)[0] == L"전각→반각");

    // 2) a second start with an unchanged file does not rewrite it
    FILETIME before = {}, after = {};
    { HANDLE h = CreateFileW(g_advPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); GetFileTime(h, nullptr, nullptr, &before); CloseHandle(h); }
    Sleep(30);
    AdvLoad();
    { HANDLE h = CreateFileW(g_advPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); GetFileTime(h, nullptr, nullptr, &after); CloseHandle(h); }
    assert(CompareFileTime(&before, &after) == 0);

    // 3) user edits in Notepad saved as UTF-8 without BOM; posmax line deleted; spaces collapsed in scenemark
    {
        wstring w = L"; my notes\r\n[advanced]\r\nlonglen = 600\r\nrulelen=8\r\nscenemark=◇   ◇  ◇\r\nfullhalf=0\r\nrecentmax=30\r\nautoextra=12\r\nttsdict=HP=체력|S급=에스급\r\n";
        WriteRaw(g_advPath, U8(w));
        AdvLoad();
        assert(g_advWarn.empty());
        assert(g_adv.longLen == 600 && g_adv.ruleLen == 8 && g_adv.sceneMark == L"◇ ◇ ◇" && g_adv.fullHalf == 0);
        assert(g_adv.recentMax == 30 && g_adv.autoExtra == 12 && g_adv.posMax == 150 && g_adv.ttsDict == L"HP=체력|S급=에스급");
        wstring t2 = FileText(g_advPath);  // refilled: explanations back, posmax default added, edited values kept as written
        assert(t2.find(L"posmax=150\r\n") != wstring::npos && t2.find(L"longlen=600\r\n") != wstring::npos);
        assert(t2.find(L"scenemark=◇   ◇  ◇\r\n") != wstring::npos);  // the user's text is kept; only the value used is tidied
        for (auto& it : kAdvItems) assert(t2.find(it.help) != wstring::npos);
        auto ch = AdvChanged(true);
        assert(ch.size() == 6);
    }
    // 4) UTF-8 with BOM and UTF-16 written by Notepad are read too
    {
        WriteRaw(g_advPath, "\xEF\xBB\xBF" + U8(L"[advanced]\r\nscenemark=☆ ☆ ☆\r\n"));
        AdvLoad();
        assert(g_adv.sceneMark == L"☆ ☆ ☆" && g_adv.longLen == 400);
        wstring w16 = L"\xFEFF[advanced]\r\nscenemark=~~~\r\nlonglen=1000\r\n";
        WriteRaw(g_advPath, std::string((const char*)w16.data(), w16.size() * 2));
        AdvLoad();
        assert(g_adv.sceneMark == L"~~~" && g_adv.longLen == 1000);
    }
    // 5) bad values fall back to defaults and are named
    {
        WriteRaw(g_advPath, U8(L"[advanced]\r\nlonglen=abc\r\nrulelen=99\r\nscenemark=(x)\r\nfullhalf=2\r\nrecentmax=0\r\nposmax=5000\r\nautoextra=1\r\nttsdict=체력\r\n"));
        AdvLoad();
        assert(g_adv.longLen == 400 && g_adv.ruleLen == 12 && g_adv.sceneMark == L"* * *" && g_adv.fullHalf == 0);
        assert(g_adv.recentMax == 20 && g_adv.posMax == 150 && g_adv.autoExtra == 0 && g_adv.ttsDict.empty());
        for (auto& it : kAdvItems) assert(g_advWarn.find(it.name) != wstring::npos);
        assert(AdvChanged(false).empty());
        WriteRaw(g_advPath, U8(L"[advanced]\r\nautoextra=0\r\nlonglen=30\r\nposmax=1000\r\n"));
        AdvLoad();
        assert(g_advWarn.empty() && g_adv.autoExtra == 0 && g_adv.longLen == 30 && g_adv.posMax == 1000);
    }
    // 6) scene marks
    {
        const wchar_t* okm[] = {L"* * *", L"***", L"~~~", L"~ ~ ~", L"---", L"===", L"◇ ◇ ◇", L"◆ ◆ ◆", L"☆ ☆ ☆", L"※ ※ ※", L"# # #", L"§", L"♡ ♡ ♡", L"-*-*-"};
        for (auto m : okm) { wstring v = m; assert(AdvSceneMarkOk(v) && v == m); }
        const wchar_t* bad[] = {L"", L"   ", L"abc", L"제1장", L"1 2 3", L"\"*\"", L"( * )", L"「 」", L"...", L"…", L"· · ·", L"*.*", L"*****************************", L"*\x200B*"};
        for (auto m : bad) { wstring v = m; assert(!AdvSceneMarkOk(v)); }
        wstring v = L"  ~  ~\t~  "; assert(AdvSceneMarkOk(v) && v == L"~ ~ ~");
    }
    // 6b) a misspelled item name is reported (and the real item keeps its default)
    {
        WriteRaw(g_advPath, U8(L"[advanced]\r\nscenmark=~~~\r\nlonglen=500\r\n"));
        AdvLoad();
        assert(g_adv.sceneMark == L"* * *" && g_adv.longLen == 500);
        assert(g_advWarn.find(L"scenmark") != wstring::npos && g_advWarn.find(L"모르는 항목") != wstring::npos);
    }
    // 6c) deleting the file recreates pure defaults: the old [opt] half=1 does not come back
    {
        assert(DeleteFileW(g_advPath.c_str()));
        AdvLoad();
        assert(g_advWarn.empty() && g_adv.fullHalf == 0 && AdvChanged(false).empty());
    }
    // 7) reset: every default written again
    {
        assert(AdvWriteFile(g_advPath, {}));
        AdvLoad();
        assert(g_advWarn.empty() && AdvChanged(false).empty());
        wstring t3 = FileText(g_advPath);
        assert(t3.find(L"longlen=400\r\n") != wstring::npos && t3.find(L"scenemark=* * *\r\n") != wstring::npos && t3.find(L"fullhalf=0\r\n") != wstring::npos);
    }
    { std::string b; ReadAll(g_ini, b); assert(b == mainAfter); }  // nothing else ever touched the main ini
    DeleteFileW(g_advPath.c_str()); DeleteFileW(g_ini.c_str()); RemoveDirectoryW(dir.c_str());
    std::cout << "PASS advanced settings: first-run defaults + carry-over, no needless rewrite, UTF-8/UTF-8 BOM/UTF-16 edits,"
              << " refill of deleted lines with explanations, bad values -> defaults named, misspelled names reported, old half removed once, scene mark rules, reset, main ini otherwise untouched\n";
    return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    work = Path(td)
    source = work / "adv_test.cpp"
    exe = work / "adv_test.exe"
    source.write_text(cpp, encoding="utf-8")
    subprocess.run(["cl", "/nologo", "/std:c++17", "/EHsc", "/utf-8", str(source), "/Fe:" + str(exe), "user32.lib"],
                   cwd=work, check=True, timeout=100)
    subprocess.run([str(exe)], cwd=work, check=True, timeout=100)

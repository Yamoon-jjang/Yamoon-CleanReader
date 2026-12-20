// 시험용 명령줄 도구: 표준 입력(UTF-8) 글을 기본 옵션(또는 명령줄 옵션)으로 정리해 표준 출력(UTF-8)으로 냄.
// 배포판(exe)에는 들어가지 않음 — tests/run_cases.py가 src/engine.cpp와 함께 빌드해 씀.
#include "../src/engine.h"
#include <cstdio>
#include <iostream>
#include <iterator>
#include <string>

static std::u32string Dec(const std::string& s) {
    std::u32string r;
    size_t i = 0;
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) i = 3;
    while (i < s.size()) {
        unsigned char c = s[i];
        int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        char32_t u = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
        for (int k = 1; k < n && i + k < s.size(); ++k) u = (u << 6) | (s[i + k] & 0x3F);
        r += u;
        i += n;
    }
    return r;
}
static std::string Enc(const std::u32string& s) {
    std::string r;
    for (char32_t u : s) {
        if (u < 0x80) r += char(u);
        else if (u < 0x800) { r += char(0xC0 | (u >> 6)); r += char(0x80 | (u & 63)); }
        else if (u < 0x10000) { r += char(0xE0 | (u >> 12)); r += char(0x80 | ((u >> 6) & 63)); r += char(0x80 | (u & 63)); }
        else { r += char(0xF0 | (u >> 18)); r += char(0x80 | ((u >> 12) & 63)); r += char(0x80 | ((u >> 6) & 63)); r += char(0x80 | (u & 63)); }
    }
    return r;
}
int main(int argc, char** argv) {
    std::string in((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
    TidyOptions opt;
    bool mapcheck = false;
    // 사례 폴더의 options.txt에 적은 옵션 (없으면 기본 옵션): --junk = "쪽 번호·광고·HTML 제거" 켬
    //   --chapnorm = 제목 규격화, --mark1 / --mark2 = 제목 표시(위아래 줄 / 【 】), --quote1 / --quote2 / --quote3 / --quote4 = 따옴표 둥근 / 곧은 / 낫표 / 꺾쇠,
    //   --parasep1 = 문단 사이 줄바꿈만, --scene1 = 장면 전환 표시 넣기, --scenemark=글자, --rulelen=칸 수 (고급 설정)
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--split0") opt.splitMode = 0;
        else if (a == "--preserve") opt.splitMode = 2;
        else if (a == "--legacy-preserve") { opt.splitMode = 2; opt.preserveSentenceLayout = false; }
        else if (a == "--join1") opt.joinMode = 1;
        else if (a == "--space1") opt.spaceMode = 1;
        else if (a == "--space2") opt.spaceMode = 2;
        else if (a == "--blank1") opt.blankMode = 1;
        else if (a == "--blank2") opt.blankMode = 2;
        else if (a == "--scene2") opt.sceneMode = 2;
        else if (a == "--no-collapse") opt.collapseSp = false;
        else if (a == "--indent1") opt.indent=1;
        else if (a == "--indent2") opt.indent=2;
        else if (a == "--indent3") opt.indent=3;
        else if (a == "--ellipsis1") opt.ellipsisMode=1;
        else if (a == "--ellipsis2") opt.ellipsisMode=2;
        else if (a == "--ellipsis3") opt.ellipsisMode=3;
        else if (a == "--hanja") opt.stripHanja=true;
        else if (a == "--fullhalf") opt.fullToHalf=true;
        else if (a == "--mapcheck") mapcheck = true;
        else if (a == "--junk") opt.removeJunk = true;
        else if (a == "--chapnorm") opt.chapNorm = true;
        else if (a == "--mark1") opt.titleMark = 1;
        else if (a == "--mark2") opt.titleMark = 2;
        else if (a == "--quote1") opt.quoteMode = 1;
        else if (a == "--quote2") opt.quoteMode = 2;
        else if (a == "--quote3") opt.quoteMode = 3;
        else if (a == "--quote4") opt.quoteMode = 4;
        else if (a == "--parasep1") opt.paraSep = 1;
        else if (a == "--scene1") opt.sceneMode = 1;                                  // 장면 전환: 표시 넣기
        else if (a.rfind("--scenemark=", 0) == 0) opt.sceneMark = Dec(a.substr(12));   // 장면 전환 표시 (고급 설정)
        else if (a.rfind("--rulelen=", 0) == 0) opt.ruleLen = std::stoi(a.substr(10)); // 제목 점선 칸 수 (고급 설정)
    }
    TidyReport rep;
    auto src = Dec(in);
    std::vector<int> map;
    auto result = TidyProcess(src, opt, &rep, mapcheck ? &map : nullptr);
    if (mapcheck) {
        if (map.size() != result.size()) return 2;
        for (int pos : map) if (pos < 0 || size_t(pos) > src.size()) return 3;
    }
    std::cout << Enc(result);
    return 0;
}


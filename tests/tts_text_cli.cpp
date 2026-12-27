// 시험용: 표준 입력(UTF-8) 글을 읽을 차례대로 "쉼|언어|읽을 말|원문 자리"로 냄. 배포판에는 들어가지 않음
#include "../src/tts_text.h"
#include <codecvt>
#include <iostream>
#include <iterator>
#include <locale>
int main(int argc, char** argv) {
    std::wstring_convert<std::codecvt_utf8<char32_t>, char32_t> cv;
    std::string in((std::istreambuf_iterator<char>(std::cin)), {});
    auto t = cv.from_bytes(in);
    tts_text::Dict d;
    if (argc > 1 && !tts_text::ParseDict(cv.from_bytes(argv[1]), d)) return 2;
    size_t last = 0;
    for (auto& s : tts_text::Segments(t, d)) {
        if (s.a < last || s.b <= s.a || s.b > t.size()) return 3;
        last = s.b;
        std::cout << s.pause << "|" << s.lang << "|" << cv.to_bytes(s.say) << "|" << cv.to_bytes(t.substr(s.a, s.b - s.a)) << "\n";
    }
}

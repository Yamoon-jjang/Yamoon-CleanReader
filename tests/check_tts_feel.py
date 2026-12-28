"""감정 낭독과 대사 나누기 (src/tts_text.h의 Talks · Feel · Shape). 새로 어색한 대사가 나오면 CASES에 더함"""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "src"
# (글, 문장마다 "대사인지 + 느낌"). 느낌: = 그대로, S 소리침·힘 있게, h 속삭임, c 울음, w 힘없이, C 차갑게, l 웃음, r 다급, b 소리말 크게
CASES = [
    ('"거짓말하지 마! 다 알고 있어!"\n그녀는 버럭 소리쳤다.', "TS TS N="),
    ('"쉿. 아무 말도 하지 마." 그녀가 나직이 속삭였다.', "Th N="),
    ('그녀는 귓가에 속삭였다.\n\n"아무 말도 하지 마."', "N= Th"),
    ('"가지 마……."\n그녀가 흐느꼈다.', "Tc N="),
    ('"이제 다 끝났어."\n그가 길게 한숨을 내쉬었다.', "Tw N="),
    ('"다시는 찾아오지 마."\n그녀는 차갑게 말했다.', "TC N="),
    ('"참 재미있네."\n그가 비웃었다.', "TC N="),
    ('"정말 재미있네요."\n그가 웃으며 말했다.', "Tl N="),
    ('"어서 피해야 해!"\n그가 다급하게 말했다.', "Tr N="),
    ('"밥은 먹었어?"\n그가 물었다.', "T= N="),                      # 단서가 없으면 그대로
    ('"어서 도망가!"\n그가 소리쳤다.\n"왜 그러세요?"', "TS N= T="),       # 앞 지문은 앞 대사의 것
    ('"나는 괜찮아요."\n그는 소리치지 않았다.', "T= N="),
    ('그는 "제국"이 무너졌다는 말을 들었다.', "N="),                      # 문장 속 인용은 지문
    ('그가 "가자"라고 말했다.', "N="),
    ('그가 낮게 말했다. "이제 그만 가자." 그녀는 고개를 끄덕였다.', "N= T= N="),
    ('“응.” 그가 버럭 소리쳤다.', "TS N="),
    ('「이제 그만 가자.」\n그가 말했다.', "T= N="),
    ('"닫지 않은 대사가 이어진다.', "T="),
    ("'이럴 수가.' 그는 생각했다.", "N="),
    ("찻잔이 바닥에 떨어졌다.\n쨍그랑!", "N= Nb"),
    ('"으윽……."\n그가 고통스럽게 신음했다.', "Tw N="),
]
code = r'''
#include "tts_text.h"
#include <cassert>
#include <iostream>
#include <iterator>
using namespace tts_text;
static U dec(const std::string& s) { U r; for (size_t i = 0; i < s.size();) { unsigned char c = s[i]; int n = c < 128 ? 1 : c < 224 ? 2 : c < 240 ? 3 : 4; char32_t u = n == 1 ? c : c & (0xFF >> (n + 1)); for (int k = 1; k < n; ++k) u = u << 6 | (s[i + k] & 63); r += u; i += n; } return r; }
int main(int c, char** v) {
    if (c > 1) {
        std::vector<short> p(44100); for (size_t i = 0; i < p.size(); ++i) p[i] = (short)(20000 * std::sin(i * .05));
        auto a = p; Shape(a, 1, 0); assert(a == p);                              // 기본 낭독은 소리를 건드리지 않음
        auto b = p; Shape(b, 1.05f, 4); int hi = 0; for (short x : b) hi = std::max(hi, std::abs((int)x));
        assert(b.size() == (size_t)(44100 / 1.05f) && hi > 22000 && hi < 32000);  // 커지되 찢어지지 않음
        return 0;
    }
    std::string in((std::istreambuf_iterator<char>(std::cin)), {});
    U t = dec(in);
    auto plain = Segments(t, {}), s = Segments(t, {}, {}, true);
    for (auto& g : plain) assert(!g.talk && g.speed == 1 && g.pitch == 1 && g.gain == 0 && g.more == 0);
    auto far = s; Feel(t, 0, s);
    U pad = U"앞 글이다.\n\n"; Feel(pad + t, pad.size(), far);
    for (size_t i = 0; i < s.size(); ++i) {
        auto& g = s[i];
        assert(g.speed == far[i].speed && g.gain == far[i].gain && g.speed >= .85f && g.speed <= 1.06f && g.pitch >= .95f && g.pitch <= 1.06f && g.gain >= -2 && g.gain <= 4);
        const Mood* m = nullptr; U all = t; (void)all; (void)m;
        std::cout << (g.talk ? 'T' : 'N') << ' ' << g.speed << ' ' << g.pitch << ' ' << g.gain << ' ' << g.more << '\n';
    }
}
'''


def mood(talk, sp, pi, db, more):
    if talk == "N":
        return "b" if db == 2 else "="
    if db >= 3.9:
        return "S"
    if db == 1.5:
        return "r"
    if db == 1:
        return "l"
    if db == 0 and pi < 1:
        return "C"
    if db == -1:
        return "w" if more in (150, 300) else "c" if more in (100, 250) else "h"
    return "="


with tempfile.TemporaryDirectory() as d:
    f = Path(d) / "t.cpp"
    f.write_text(code, encoding="utf-8")
    subprocess.run(["g++", "-O1", "-std=c++17", "-Wall", "-D_GLIBCXX_ASSERTIONS", f"-I{src}", str(f), "-o", f"{d}/t"], check=True)
    subprocess.run([f"{d}/t", "shape"], check=True)
    for text, want in CASES:
        out = subprocess.run([f"{d}/t"], input=text.encode(), capture_output=True, check=True).stdout.decode().split("\n")[:-1]
        got = " ".join(r[0] + mood(r[0], *map(float, r.split()[1:])) for r in out)
        assert got == want, (text, got, want, out)
print(f"감정 낭독 · 대사 나누기 {len(CASES)}개: 통과")

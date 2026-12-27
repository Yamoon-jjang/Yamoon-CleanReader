// 시험용: tar.bz2를 풀어 "파일 이름 크기 SHA-256"을 냄. 배포판에는 들어가지 않음
#include "../src/tts_pack.h"
#include <cstdio>
#include <iostream>
int main(int, char** v) {
    FILE* f = fopen(v[1], "rb"); if (!f) return 2;
    tts_pack::Sha256 all, one; std::string name;
    tts_pack::Bunzip2 bz([&](unsigned char* p, size_t n) { size_t g = fread(p, 1, n, f); all.Add(p, g); return g; });
    tts_pack::Untar tar;
    tar.open = [&](const std::string& n, uint64_t) { name = n; one = tts_pack::Sha256(); return true; };
    tar.data = [&](const unsigned char* p, size_t n) { one.Add(p, n); return true; };
    tar.close = [&] { std::cout << name << " " << one.total << " "; std::cout << one.Hex() << "\n"; return true; };
    if (!bz.Run([&](const unsigned char* p, size_t n) { return tar.Feed(p, n); }) || !tar.Done()) return 1;
}

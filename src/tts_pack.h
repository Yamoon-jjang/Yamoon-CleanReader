// 야문 클린리더 - 내려받은 음성 파일 확인과 풀기 (플랫폼 독립, 헤더만) (v2.11.0)
// SHA-256 확인, bzip2 풀기, tar에서 파일 꺼내기. 외부 라이브러리를 쓰지 않음. 시험: tests/check_tts_text.py
#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace tts_pack {
struct Sha256 {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint64_t total = 0; unsigned char buf[64]; size_t n = 0;
    void Block(const unsigned char* p) {
        static const uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        auto rr = [](uint32_t x, int c) { return (x >> c) | (x << (32 - c)); };
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; ++i) w[i] = w[i - 16] + (rr(w[i - 15], 7) ^ rr(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] + (rr(w[i - 2], 17) ^ rr(w[i - 2], 19) ^ (w[i - 2] >> 10));
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], q = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t t1 = q + (rr(e, 6) ^ rr(e, 11) ^ rr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i], t2 = (rr(a, 2) ^ rr(a, 13) ^ rr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            q = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += q;
    }
    void Add(const void* d, size_t len) {
        const unsigned char* p = (const unsigned char*)d; total += len;
        while (len) {
            if (!n && len >= 64) { Block(p); p += 64; len -= 64; continue; }
            size_t c = 64 - n < len ? 64 - n : len; memcpy(buf + n, p, c); n += c; p += c; len -= c;
            if (n == 64) { Block(buf); n = 0; }
        }
    }
    std::string Hex() {
        uint64_t bits = total * 8; unsigned char one = 0x80, zero = 0; Add(&one, 1);
        while (n != 56) Add(&zero, 1);
        unsigned char l[8]; for (int i = 0; i < 8; ++i) l[i] = (unsigned char)(bits >> (56 - i * 8));
        Add(l, 8);
        std::string r; for (uint32_t x : h) for (int i = 28; i >= 0; i -= 4) r += "0123456789abcdef"[(x >> i) & 15];
        return r;
    }
};

// 읽기: 버퍼에 채우고 채운 바이트 수 (0: 끝). 쓰기: 거짓이면 멈춤(취소·쓰기 실패)
typedef std::function<size_t(unsigned char*, size_t)> Reader;
typedef std::function<bool(const unsigned char*, size_t)> Writer;

class Bunzip2 {
    Reader rd; std::vector<unsigned char> in; size_t ip = 0, in_n = 0; uint64_t bb = 0; int bc = 0; bool bad = false;
    unsigned Byte() { if (ip == in_n) { in_n = rd(in.data(), in.size()); ip = 0; if (!in_n) { bad = true; return 0; } } return in[ip++]; }
    uint32_t Bits(int n) { while (bc < n) { bb = (bb << 8) | Byte(); bc += 8; if (bad) return 0; } bc -= n; return (uint32_t)((bb >> bc) & ((1ull << n) - 1)); }
    struct Tab { int lim[22], base[22], perm[258], mn, mx; };
public:
    explicit Bunzip2(Reader r) : rd(std::move(r)), in(1 << 16) {}
    // 성공하면 참. 압축 안의 CRC도 확인
    bool Run(const Writer& wr) {
        static uint32_t crcT[256]; if (!crcT[1]) for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i << 24; for (int k = 0; k < 8; ++k) c = c & 0x80000000u ? (c << 1) ^ 0x04c11db7u : c << 1; crcT[i] = c; }
        if (Bits(8) != 'B' || Bits(8) != 'Z' || Bits(8) != 'h') return false;
        int lv = (int)Bits(8) - '0'; if (lv < 1 || lv > 9) return false;
        const size_t cap = (size_t)lv * 100000;
        std::vector<uint32_t> tt(cap); std::vector<unsigned char> sel(18002), out; out.reserve(1 << 17);
        uint32_t all = 0;
        for (;;) {
            uint64_t mg = ((uint64_t)Bits(24) << 24) | Bits(24); uint32_t want = (Bits(16) << 16) | Bits(16);
            if (bad) return false;
            if (mg == 0x177245385090ull) return want == all;
            if (mg != 0x314159265359ull || Bits(1)) return false;
            uint32_t orig = Bits(24); if (orig >= cap) return false;
            unsigned char seq[256]; int ns = 0; uint32_t u16 = Bits(16);
            for (int i = 0; i < 16; ++i) if (u16 & (0x8000u >> i)) { uint32_t m = Bits(16); for (int j = 0; j < 16; ++j) if (m & (0x8000u >> j)) seq[ns++] = (unsigned char)(i * 16 + j); }
            if (!ns) return false;
            int alpha = ns + 2, ng = (int)Bits(3), nsel = (int)Bits(15);
            if (ng < 2 || ng > 6 || nsel < 1) return false;
            unsigned char mtf[6]; for (int i = 0; i < ng; ++i) mtf[i] = (unsigned char)i;
            for (int i = 0; i < nsel; ++i) { int j = 0; while (Bits(1)) if (++j >= ng || bad) return false; unsigned char v = mtf[j]; for (; j; --j) mtf[j] = mtf[j - 1]; mtf[0] = v; if (i < 18002) sel[i] = v; }
            if (nsel > 18002) nsel = 18002;
            Tab tb[6];
            for (int t = 0; t < ng; ++t) {
                int len[258], l = (int)Bits(5);
                for (int i = 0; i < alpha; ++i) { for (;;) { if (l < 1 || l > 20 || bad) return false; if (!Bits(1)) break; l += Bits(1) ? -1 : 1; } len[i] = l; }
                Tab& T = tb[t]; int cnt[22] = {}; T.mn = 20; T.mx = 1;
                for (int i = 0; i < alpha; ++i) { ++cnt[len[i]]; if (len[i] < T.mn) T.mn = len[i]; if (len[i] > T.mx) T.mx = len[i]; }
                int p = 0; for (int k = T.mn; k <= T.mx; ++k) for (int i = 0; i < alpha; ++i) if (len[i] == k) T.perm[p++] = i;
                int code = 0, idx = 0;
                for (int k = T.mn; k <= T.mx; ++k) { T.base[k] = idx - code; code += cnt[k]; idx += cnt[k]; T.lim[k] = code - 1; code <<= 1; }
            }
            unsigned char m2[256]; for (int i = 0; i < 256; ++i) m2[i] = (unsigned char)i;
            uint32_t cf[257] = {}; size_t nb = 0; int g = -1, left = 0; const Tab* T = nullptr; uint64_t run = 0; int sh = 0;
            for (;;) {
                if (!left) { if (++g >= nsel) return false; T = &tb[sel[g]]; left = 50; }
                --left;
                int k = T->mn, v = (int)Bits(k);
                while (v > T->lim[k]) { if (++k > T->mx || bad) return false; v = (v << 1) | (int)Bits(1); }
                int ix = v + T->base[k]; if (ix < 0 || ix >= alpha) return false;
                int sy = T->perm[ix];
                if (sy <= 1) { if (sh > 21) return false; run += (uint64_t)(sy + 1) << sh++; continue; }
                if (sh) { unsigned char c = seq[m2[0]]; if (run > cap - nb) return false; cf[c + 1] += (uint32_t)run; while (run) { tt[nb++] = c; --run; } sh = 0; }
                if (sy == alpha - 1) break;
                int j = sy - 1; unsigned char x = m2[j]; memmove(m2 + 1, m2, (size_t)j); m2[0] = x;
                if (nb >= cap) return false;
                ++cf[seq[x] + 1]; tt[nb++] = seq[x];
            }
            if (orig >= nb) return false;
            for (int i = 1; i <= 256; ++i) cf[i] += cf[i - 1];
            for (size_t i = 0; i < nb; ++i) { unsigned char c = (unsigned char)tt[i]; tt[cf[c]++] |= (uint32_t)i << 8; }
            uint32_t p = tt[orig] >> 8, crc = 0xffffffffu; int same = 0, prev = -1;
            auto put = [&](unsigned char c) { crc = (crc << 8) ^ crcT[(crc >> 24) ^ c]; out.push_back(c); };
            for (size_t i = 0; i < nb; ++i) {
                uint32_t e = tt[p]; unsigned char c = (unsigned char)e; p = e >> 8;
                if (same == 4) { for (int q = 0; q < c; ++q) put((unsigned char)prev); same = 0; prev = -1; }
                else { if (c == prev) ++same; else { same = 1; prev = c; } put(c); }
                if (out.size() >= (1 << 17)) { if (!wr(out.data(), out.size())) return false; out.clear(); }
            }
            if (!out.empty()) { if (!wr(out.data(), out.size())) return false; out.clear(); }
            if (~crc != want) return false;
            all = ((all << 1) | (all >> 31)) ^ want;
        }
    }
};

// tar를 흘려 읽으며 보통 파일마다 open(이름, 크기) → data(…) → close(). 이름은 폴더를 뺀 파일 이름만 (밖으로 새지 않게)
class Untar {
    unsigned char hd[512]; size_t hn = 0; uint64_t left = 0, pad = 0; bool file = false, end = false;
public:
    std::function<bool(const std::string&, uint64_t)> open; Writer data; std::function<bool()> close;
    bool Feed(const unsigned char* p, size_t n) {
        while (n && !end) {
            if (left) { size_t c = (size_t)(left < n ? left : n); if (file && !data(p, c)) return false; left -= c; p += c; n -= c; if (!left && file) { file = false; if (!close()) return false; } continue; }
            if (pad) { size_t c = (size_t)(pad < n ? pad : n); pad -= c; p += c; n -= c; continue; }
            size_t c = 512 - hn < n ? 512 - hn : n; memcpy(hd + hn, p, c); hn += c; p += c; n -= c;
            if (hn < 512) return true;
            hn = 0;
            if (!hd[0]) { end = true; return true; }
            unsigned sum = 0, want = 0; for (int i = 0; i < 512; ++i) sum += i >= 148 && i < 156 ? ' ' : hd[i];
            for (int i = 148; i < 156; ++i) if (hd[i] >= '0' && hd[i] <= '7') want = want * 8 + (hd[i] - '0');
            if (sum != want) return false;
            uint64_t sz = 0; for (int i = 124; i < 136; ++i) if (hd[i] >= '0' && hd[i] <= '7') sz = sz * 8 + (hd[i] - '0');
            left = sz; pad = (512 - sz % 512) % 512; file = false;
            if (hd[156] == '0' || !hd[156]) {
                std::string nm((const char*)hd, strnlen((const char*)hd, 100)); size_t sl = nm.find_last_of("/\\"); if (sl != std::string::npos) nm = nm.substr(sl + 1);
                file = !nm.empty(); if (file && !open(nm, sz)) return false;
                if (file && !sz) { file = false; if (!close()) return false; }
            }
        }
        return true;
    }
    bool Done() const { return end && !left; }
};
}  // namespace tts_pack

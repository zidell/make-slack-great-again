#include "gfx/png_encode.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <utility>
#include <vector>

namespace gfx {

namespace {

// ── deflate (RFC 1951): LZ77 with one hash probe, dynamic Huffman blocks ────

struct BitWriter {
    std::string &out;
    uint64_t     acc  = 0;
    int          bits = 0;

    void put(uint32_t v, int n) { // least significant bit first
        acc |= uint64_t(v) << bits;
        for (bits += n; bits >= 8; bits -= 8, acc >>= 8)
            out += char(acc & 0xff);
    }
    void flush() {
        if (bits > 0)
            out += char(acc & 0xff);
        acc  = 0;
        bits = 0;
    }
};

struct Code {
    std::vector<uint8_t>  len;
    std::vector<uint16_t> bits; // reversed, ready for BitWriter
};

// A complete canonical Huffman code no longer than `limit`. Two symbols are
// always coded: a code of one symbol is one some inflaters refuse.
Code makeCode(std::vector<uint32_t> freq, int limit) {
    const size_t n = freq.size();
    Code         c;
    freq[0] = std::max(freq[0], 1u);
    freq[1] = std::max(freq[1], 1u);
    for (;;) {
        c.len.assign(n, 0);
        std::vector<std::pair<uint64_t, int>> heap; // (weight, node), smallest first
        std::vector<int>                      parent(n, -1);
        const auto                            later = std::greater<>();
        for (size_t i = 0; i < n; ++i)
            if (freq[i])
                heap.push_back({freq[i], int(i)});
        std::make_heap(heap.begin(), heap.end(), later);
        const auto pop = [&] {
            std::pop_heap(heap.begin(), heap.end(), later);
            const auto top = heap.back();
            heap.pop_back();
            return top;
        };
        while (heap.size() > 1) {
            const auto a = pop(), b = pop();
            const int  node          = int(parent.size());
            parent[size_t(a.second)] = parent[size_t(b.second)] = node;
            parent.push_back(-1);
            heap.push_back({a.first + b.first, node});
            std::push_heap(heap.begin(), heap.end(), later);
        }
        int deepest = 0;
        for (size_t i = 0; i < n; ++i) {
            if (!freq[i])
                continue;
            int d = 0;
            for (int p = parent[i]; p >= 0; p = parent[size_t(p)])
                ++d;
            c.len[i] = uint8_t(std::min(d, 255));
            deepest  = std::max(deepest, d);
        }
        if (deepest <= limit)
            break;
        for (uint32_t &f : freq) // flatter weights, a shallower tree
            if (f)
                f = f / 2 + 1;
    }
    c.bits.assign(n, 0);
    uint32_t code = 0;
    for (int l = 1; l <= limit; ++l, code <<= 1)
        for (size_t i = 0; i < n; ++i)
            if (c.len[i] == l) {
                uint32_t r = 0;
                for (int b = 0; b < l; ++b)
                    r |= ((code >> b) & 1u) << (l - 1 - b);
                c.bits[i] = uint16_t(r);
                ++code;
            }
    return c;
}

constexpr uint16_t kLenBase[29]  = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr uint8_t  kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                    2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr uint16_t kDistBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,
                                    33,  49,  65,  97,  129, 193,  257,  385,  513,  769,
                                    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr uint8_t  kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                     6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

template <size_t N> int slotOf(const uint16_t (&base)[N], int v) {
    return int(std::upper_bound(base, base + N, v) - base) - 1;
}

struct Token {
    uint16_t len;  // 0: a literal
    uint16_t dist; // the literal's byte
};

void writeBlock(BitWriter &w, const std::vector<Token> &tokens, bool last) {
    std::vector<uint32_t> litFreq(286), distFreq(30), lenFreq(19);
    for (const Token &t : tokens) {
        if (!t.len) {
            ++litFreq[t.dist];
            continue;
        }
        ++litFreq[size_t(257 + slotOf(kLenBase, t.len))];
        ++distFreq[size_t(slotOf(kDistBase, t.dist))];
    }
    ++litFreq[256];
    const Code lit = makeCode(std::move(litFreq), 15), dist = makeCode(std::move(distFreq), 15);
    // The lengths go plain, without the repeat codes: ~100 bytes a block.
    for (const Code *c : {&lit, &dist})
        for (uint8_t l : c->len)
            ++lenFreq[l];
    const Code           lens     = makeCode(std::move(lenFreq), 7);
    static const uint8_t kOrder[] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                     11, 4,  12, 3, 13, 2, 14, 1, 15};
    w.put(last ? 1 : 0, 1);
    w.put(2, 2);
    w.put(286 - 257, 5);
    w.put(30 - 1, 5);
    w.put(19 - 4, 4);
    for (uint8_t i : kOrder)
        w.put(lens.len[i], 3);
    for (const Code *c : {&lit, &dist})
        for (uint8_t l : c->len)
            w.put(lens.bits[l], lens.len[l]);
    for (const Token &t : tokens) {
        if (!t.len) {
            w.put(lit.bits[t.dist], lit.len[t.dist]);
            continue;
        }
        const size_t l = size_t(slotOf(kLenBase, t.len)), d = size_t(slotOf(kDistBase, t.dist));
        w.put(lit.bits[257 + l], lit.len[257 + l]);
        w.put(uint32_t(t.len - kLenBase[l]), kLenExtra[l]);
        w.put(dist.bits[d], dist.len[d]);
        w.put(uint32_t(t.dist - kDistBase[d]), kDistExtra[d]);
    }
    w.put(lit.bits[256], lit.len[256]);
}

std::string zlibCompress(const std::vector<uint8_t> &in) {
    std::string          out("\x78\x01", 2);
    BitWriter            w{out};
    std::vector<int64_t> head(1 << 15, -1);
    std::vector<Token>   tokens;
    constexpr size_t     kBlock = 1 << 16;
    tokens.reserve(kBlock);
    const size_t n = in.size();
    for (size_t i = 0; i < n;) {
        size_t len = 0, dist = 0;
        if (i + 4 <= n) {
            const uint32_t v = uint32_t(in[i]) | uint32_t(in[i + 1]) << 8 |
                               uint32_t(in[i + 2]) << 16 | uint32_t(in[i + 3]) << 24;
            int64_t       &h = head[(v * 2654435761u) >> 17];
            if (h >= 0 && i - size_t(h) <= 32768) {
                const size_t from = size_t(h), most = std::min<size_t>(258, n - i);
                while (len < most && in[from + len] == in[i + len])
                    ++len;
                dist = i - from;
            }
            h = int64_t(i);
        }
        if (len >= 4) {
            tokens.push_back({uint16_t(len), uint16_t(dist)});
            i += len;
        } else {
            tokens.push_back({0, in[i]});
            ++i;
        }
        if (tokens.size() == kBlock && i < n) {
            writeBlock(w, tokens, false);
            tokens.clear();
        }
    }
    writeBlock(w, tokens, true);
    w.flush();
    uint32_t a = 1, b = 0; // Adler-32
    for (size_t i = 0; i < n;) {
        for (const size_t end = std::min(n, i + 5552); i < end; ++i) {
            a += in[i];
            b += a;
        }
        a %= 65521;
        b %= 65521;
    }
    for (uint32_t v : {b >> 8, b, a >> 8, a})
        out += char(v & 0xff);
    return out;
}

// ── the files ───────────────────────────────────────────────────────────────

void put32be(std::string &s, uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8)
        s += char((v >> shift) & 0xff);
}

void chunk(std::string &out, const char *type, const std::string &data) {
    static const std::array<uint32_t, 256> kCrc = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    put32be(out, uint32_t(data.size()));
    const size_t from = out.size();
    out.append(type, 4);
    out += data;
    uint32_t crc = 0xffffffffu;
    for (size_t i = from; i < out.size(); ++i)
        crc = kCrc[(crc ^ uint8_t(out[i])) & 0xff] ^ (crc >> 8);
    put32be(out, ~crc);
}

int paeth(int a, int b, int c) {
    const int pa = std::abs(b - c), pb = std::abs(a - c), pc = std::abs(a + b - 2 * c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

} // namespace

std::string encodePng(const Bitmap &b) {
    if (b.empty())
        return {};
    const size_t    w = size_t(b.width()), h = size_t(b.height());
    const uint32_t *px     = b.pixels();
    const bool      opaque = std::all_of(px, px + w * h, [](uint32_t p) { return p >> 24 == 255; });
    const size_t    bpp = opaque ? 3 : 4, row = w * bpp;
    std::vector<uint8_t> raw, prev(row), cur(row), best(row), tried(row);
    raw.reserve((row + 1) * h);
    for (size_t y = 0; y < h; ++y) {
        for (size_t x = 0; x < w; ++x) {
            const uint32_t p = px[y * w + x], a = p >> 24;
            for (size_t k = 0; k < 3; ++k) { // R, G, B, no longer premultiplied
                const uint32_t v = (p >> (16 - 8 * k)) & 0xff;
                cur[x * bpp + k] =
                    uint8_t(a == 255 ? v : a ? std::min(255u, (v * 255 + a / 2) / a) : 0);
            }
            if (!opaque)
                cur[x * bpp + 3] = uint8_t(a);
        }
        // Per row the filter with the smallest residuals: Sub, Up or Paeth.
        uint64_t least = UINT64_MAX;
        uint8_t  type  = 0;
        for (const uint8_t f : {uint8_t(1), uint8_t(2), uint8_t(4)}) {
            uint64_t sum = 0;
            for (size_t i = 0; i < row; ++i) {
                const int left = i >= bpp ? cur[i - bpp] : 0, up = prev[i];
                const int corner = i >= bpp ? prev[i - bpp] : 0;
                const int guess  = f == 1 ? left : f == 2 ? up : paeth(left, up, corner);
                tried[i]         = uint8_t(cur[i] - guess);
                sum += uint64_t(std::abs(int(int8_t(tried[i]))));
            }
            if (sum < least) {
                least = sum;
                type  = f;
                best.swap(tried);
            }
        }
        raw.push_back(type);
        raw.insert(raw.end(), best.begin(), best.end());
        prev.swap(cur);
    }
    std::string head;
    put32be(head, uint32_t(w));
    put32be(head, uint32_t(h));
    head += char(8);              // bits a channel
    head += char(opaque ? 2 : 6); // RGB / RGBA
    head.append(3, '\0');         // deflate, adaptive filters, not interlaced
    std::string out("\x89PNG\r\n\x1a\n", 8);
    chunk(out, "IHDR", head);
    chunk(out, "IDAT", zlibCompress(raw));
    chunk(out, "IEND", {});
    return out;
}

std::string encodeBmp(const Bitmap &b) {
    if (b.empty())
        return {};
    const size_t w = size_t(b.width()), h = size_t(b.height());
    const size_t row = (w * 3 + 3) & ~size_t(3), size = row * h;
    std::string  out;
    out.reserve(54 + size);
    const auto put = [&out](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out += char((v >> (8 * i)) & 0xff);
    };
    out += "BM";
    put(uint32_t(54 + size), 4);
    put(0, 4);
    put(54, 4); // where the pixels start
    put(40, 4); // BITMAPINFOHEADER
    put(uint32_t(w), 4);
    put(uint32_t(h), 4);
    put(1, 2);
    put(24, 2);
    put(0, 4); // BI_RGB
    put(uint32_t(size), 4);
    put(2835, 4); // 72 dpi
    put(2835, 4);
    put(0, 4);
    put(0, 4);
    for (size_t y = h; y-- > 0;) {
        for (size_t x = 0; x < w; ++x) {
            const uint32_t p = b.pixels()[y * w + x], white = 255 - (p >> 24);
            for (int k = 0; k < 3; ++k)
                put(std::min(255u, ((p >> (8 * k)) & 0xff) + white), 1);
        }
        out.append(row - w * 3, '\0');
    }
    return out;
}

} // namespace gfx

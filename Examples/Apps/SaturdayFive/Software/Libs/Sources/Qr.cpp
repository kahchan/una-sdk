#include "Qr.hpp"

#include <cstdlib>
#include <cstring>

namespace Five {

namespace {
constexpr int kData = 9, kCheck = 17;     // codewords at level H
constexpr uint32_t kLevelH = 2;           // the level's number in the format bits

uint8_t multiply(uint8_t a, uint8_t b)    // in GF(256) with the QR polynomial
{
    unsigned r = 0;
    for (int i = 7; i >= 0; --i) {
        r = (r << 1) ^ ((r >> 7) * 0x11D);
        r ^= (b >> i & 1) * a;
    }
    return static_cast<uint8_t>(r);
}

bool masked(int mask, int x, int y)
{
    switch (mask) {
        case 0:  return (x + y) % 2 == 0;
        case 1:  return y % 2 == 0;
        case 2:  return x % 3 == 0;
        case 3:  return (x + y) % 3 == 0;
        case 4:  return (x / 3 + y / 2) % 2 == 0;
        case 5:  return x * y % 2 + x * y % 3 == 0;
        case 6:  return (x * y % 2 + x * y % 3) % 2 == 0;
        default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

// Finder patterns with their borders and the format bits, and the timing lines.
bool isFunction(int x, int y)
{
    return (x < 9 && y < 9) || (x > 12 && y < 9) || (x < 9 && y > 12) || x == 6 || y == 6;
}
}

bool Qr::set(const char *text)
{
    static const char kChars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";
    const int n = static_cast<int>(std::strlen(text));
    if (!n || n > kMaxChars) {
        return false;
    }
    uint8_t cw[kData + kCheck] = {};
    int bits = 0;
    const auto put = [&](uint32_t v, int count) {
        for (int i = count - 1; i >= 0; --i, ++bits) {
            cw[bits >> 3] |= (v >> i & 1) << (7 - (bits & 7));
        }
    };
    put(2, 4);          // alphanumeric
    put(n, 9);
    for (int i = 0; i < n; i += 2) {
        const char *a = std::strchr(kChars, text[i]), *b = i + 1 < n ? std::strchr(kChars, text[i + 1]) : nullptr;
        if (!a || (i + 1 < n && !b)) {
            return false;
        }
        b ? put(static_cast<uint32_t>((a - kChars) * 45 + (b - kChars)), 11) : put(static_cast<uint32_t>(a - kChars), 6);
    }
    bits += kData * 8 - bits < 4 ? kData * 8 - bits : 4;   // the end mark is zeros
    for (int i = (bits + 7) / 8, pad = 0xEC; i < kData; ++i, pad ^= 0xEC ^ 0x11) {
        cw[i] = static_cast<uint8_t>(pad);
    }

    uint8_t gen[kCheck] = {};
    gen[kCheck - 1] = 1;
    for (int i = 0, root = 1; i < kCheck; ++i, root = multiply(static_cast<uint8_t>(root), 2)) {
        for (int j = 0; j < kCheck; ++j) {
            gen[j] = multiply(gen[j], static_cast<uint8_t>(root)) ^ (j + 1 < kCheck ? gen[j + 1] : 0);
        }
    }
    uint8_t *check = cw + kData;
    for (int i = 0; i < kData; ++i) {
        const uint8_t f = cw[i] ^ check[0];
        std::memmove(check, check + 1, kCheck - 1);
        check[kCheck - 1] = 0;
        for (int j = 0; j < kCheck; ++j) {
            check[j] ^= multiply(gen[j], f);
        }
    }

    int best = 0, low = 1 << 30;
    for (int mask = 0; mask < 8; ++mask) {
        draw(cw, mask);
        const int p = penalty();
        if (p < low) {
            low = p;
            best = mask;
        }
    }
    draw(cw, best);
    return true;
}

void Qr::draw(const uint8_t *cw, int mask)
{
    std::memset(row, 0, sizeof row);
    const auto put = [this](int x, int y, bool on) { row[y] = (row[y] & ~(1u << x)) | (static_cast<uint32_t>(on) << x); };
    for (int i = 0; i < kSize; ++i) {
        put(i, 6, i % 2 == 0);
        put(6, i, i % 2 == 0);
    }
    const int corner[3][2] = {{3, 3}, {17, 3}, {3, 17}};
    for (const auto &c : corner) {
        for (int y = c[1] - 4; y <= c[1] + 4; ++y) {
            for (int x = c[0] - 4; x <= c[0] + 4; ++x) {
                if (x >= 0 && x < kSize && y >= 0 && y < kSize) {
                    const int d = std::abs(x - c[0]) > std::abs(y - c[1]) ? std::abs(x - c[0]) : std::abs(y - c[1]);
                    put(x, y, d != 2 && d != 4);
                }
            }
        }
    }
    const uint32_t data = kLevelH << 3 | mask;
    uint32_t rem = data;
    for (int i = 0; i < 10; ++i) {
        rem = rem << 1 ^ (rem >> 9) * 0x537;
    }
    const uint32_t format = (data << 10 | rem) ^ 0x5412;
    const auto bit = [format](int i) { return (format >> i & 1) != 0; };
    for (int i = 0; i < 6; ++i) {
        put(8, i, bit(i));
        put(5 - i, 8, bit(9 + i));
    }
    put(8, 7, bit(6));
    put(8, 8, bit(7));
    put(7, 8, bit(8));
    for (int i = 0; i < 8; ++i) {
        put(kSize - 1 - i, 8, bit(i));
    }
    for (int i = 8; i < 15; ++i) {
        put(8, kSize - 15 + i, bit(i));
    }
    put(8, kSize - 8, true);

    int i = 0;
    for (int right = kSize - 1; right >= 1; right -= 2) {
        if (right == 6) {
            right = 5;
        }
        for (int v = 0; v < kSize; ++v) {
            for (int j = 0; j < 2; ++j) {
                const int x = right - j, y = (right + 1) & 2 ? v : kSize - 1 - v;
                if (!isFunction(x, y) && i < (kData + kCheck) * 8) {
                    put(x, y, ((cw[i >> 3] >> (7 - (i & 7)) & 1) != 0) != masked(mask, x, y));
                    ++i;
                }
            }
        }
    }
}

int Qr::penalty() const
{
    int p = 0, dark = 0;
    for (int dir = 0; dir < 2; ++dir) {
        for (int a = 0; a < kSize; ++a) {
            uint32_t line = 0;
            for (int b = 0; b < kSize; ++b) {
                line |= static_cast<uint32_t>(dir ? at(a, b) : at(b, a)) << b;
            }
            for (int b = 0, run = 0; b < kSize; ++b) {
                run = b && (line >> b & 1) == (line >> (b - 1) & 1) ? run + 1 : 1;
                p += run == 5 ? 3 : run > 5 ? 1 : 0;
            }
            for (int b = 0; b + 11 <= kSize; ++b) {
                const uint32_t w = line >> b & 0x7FF;
                p += w == 0x05D || w == 0x5D0 ? 40 : 0;
            }
            dark += dir ? 0 : __builtin_popcount(line);
        }
    }
    for (int y = 0; y + 1 < kSize; ++y) {
        for (int x = 0; x + 1 < kSize; ++x) {
            const int s = at(x, y) + at(x + 1, y) + at(x, y + 1) + at(x + 1, y + 1);
            p += s == 0 || s == 4 ? 3 : 0;
        }
    }
    return p + std::abs(dark * 20 - kSize * kSize * 10) / (kSize * kSize) * 10;
}

} // namespace Five

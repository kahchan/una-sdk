#ifndef QR_HPP
#define QR_HPP

#include <cstdint>

namespace Five {

// A QR code, version 1 (21 modules), error level H, for up to 10 capital letters and digits. No SDK includes.
struct Qr {
    static constexpr int kSize = 21, kMaxChars = 10;
    uint32_t row[kSize] = {};   // bit x: the module is black

    bool at(int x, int y) const { return row[y] >> x & 1; }
    bool set(const char *text);   // false: the text does not fit

private:
    void draw(const uint8_t *codewords, int mask);
    int  penalty() const;
};

} // namespace Five

#endif // QR_HPP

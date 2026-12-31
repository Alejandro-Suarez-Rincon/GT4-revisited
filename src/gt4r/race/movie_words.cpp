#include "gt4r/race/movie_words.h"

namespace gt4r::race {

namespace {

constexpr u64 kSpanishPage = 0x979DDE1A0E8A55A6ull; // the file, FNV-1a (Europe's disc)
constexpr u32 kHeight = 12, kRetryWidth = 110, kExitWidth = 50;

u64 hash_of(ByteSpan b) { // FNV-1a
    u64 h = 0xCBF29CE484222325ull;
    for (const u8 c : b) h = (h ^ c) * 0x100000001B3ull;
    return h;
}

} // namespace

std::optional<MisspeltRetry> misspelt_retry(const StrobeMovie& movie) {
    constexpr size_t kExit = 5, kRetry = 9;
    if (movie.textures.size() != 10 || hash_of(movie.data) != kSpanishPage) return std::nullopt;
    return MisspeltRetry{kRetry, kExit};
}

bool mend_retry(gt3r::Tex1::Image& retry, const gt3r::Tex1::Image& exit) {
    if (retry.width != kRetryWidth || retry.height != kHeight || exit.width != kExitWidth || exit.height != kHeight) return false;
    constexpr u32 kE = 87, kEEnd = 98;      // the last E's columns
    constexpr u32 kA = 11, kAEnd = 24;      // SALIR's A
    constexpr u32 kTo = kE - 2;             // (under the arm of the T before it, as wide as the E and its gaps)
    for (u32 y = 0; y < kHeight; ++y) {
        u32* const row = retry.rgba.data() + size_t(y) * retry.width;
        for (u32 x = kE; x < kEEnd; ++x) row[x] &= 0x00FFFFFFu;
        for (u32 x = kA; x < kAEnd; ++x)
            if (const u32 p = exit.rgba[size_t(y) * exit.width + x]; p >> 24 > row[x - kA + kTo] >> 24) row[x - kA + kTo] = p;
    }
    return true;
}

} // namespace gt4r::race

#include "notedit/hash.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace notedit::hash {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u32 rotl32(u32 x, unsigned n) noexcept { return (x << n) | (x >> (32U - n)); }
constexpr u32 rotr32(u32 x, unsigned n) noexcept { return (x >> n) | (x << (32U - n)); }
constexpr u64 rotr64(u64 x, unsigned n) noexcept { return (x >> n) | (x << (64U - n)); }

constexpr u32 load_be32(const u8* p) noexcept {
    return (static_cast<u32>(p[0]) << 24U) | (static_cast<u32>(p[1]) << 16U) |
           (static_cast<u32>(p[2]) << 8U) | static_cast<u32>(p[3]);
}

constexpr u32 load_le32(const u8* p) noexcept {
    return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8U) |
           (static_cast<u32>(p[2]) << 16U) | (static_cast<u32>(p[3]) << 24U);
}

constexpr u64 load_be64(const u8* p) noexcept {
    u64 v = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        v = (v << 8U) | static_cast<u64>(p[i]);
    }
    return v;
}

constexpr void store_be32(u8* p, u32 v) noexcept {
    p[0] = static_cast<u8>(v >> 24U);
    p[1] = static_cast<u8>(v >> 16U);
    p[2] = static_cast<u8>(v >> 8U);
    p[3] = static_cast<u8>(v);
}

constexpr void store_le32(u8* p, u32 v) noexcept {
    p[0] = static_cast<u8>(v);
    p[1] = static_cast<u8>(v >> 8U);
    p[2] = static_cast<u8>(v >> 16U);
    p[3] = static_cast<u8>(v >> 24U);
}

constexpr void store_be64(u8* p, u64 v) noexcept {
    for (std::size_t i = 0; i < 8; ++i) {
        p[i] = static_cast<u8>(v >> (56U - 8U * i));
    }
}

std::string to_hex(const u8* p, std::size_t n) {
    constexpr const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(n * 2);
    for (std::size_t i = 0; i < n; ++i) {
        out.push_back(digits[static_cast<std::size_t>(p[i] >> 4U)]);
        out.push_back(digits[static_cast<std::size_t>(p[i] & 0x0FU)]);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Algorithm policies. Each provides the block size, the width of the length
// field, the initial state, the block compression function and the digest
// serialisation. Hasher<P> supplies buffering and padding.
// ---------------------------------------------------------------------------

// MD5, RFC 1321.
struct Md5 {
    using State = std::array<u32, 4>;
    static constexpr std::size_t kBlock = 64;
    static constexpr std::size_t kLenField = 8;
    static constexpr bool kLittleEndianLength = true;

    static constexpr std::array<u32, 64> K = {
        0xd76aa478U, 0xe8c7b756U, 0x242070dbU, 0xc1bdceeeU, 0xf57c0fafU, 0x4787c62aU,
        0xa8304613U, 0xfd469501U, 0x698098d8U, 0x8b44f7afU, 0xffff5bb1U, 0x895cd7beU,
        0x6b901122U, 0xfd987193U, 0xa679438eU, 0x49b40821U, 0xf61e2562U, 0xc040b340U,
        0x265e5a51U, 0xe9b6c7aaU, 0xd62f105dU, 0x02441453U, 0xd8a1e681U, 0xe7d3fbc8U,
        0x21e1cde6U, 0xc33707d6U, 0xf4d50d87U, 0x455a14edU, 0xa9e3e905U, 0xfcefa3f8U,
        0x676f02d9U, 0x8d2a4c8aU, 0xfffa3942U, 0x8771f681U, 0x6d9d6122U, 0xfde5380cU,
        0xa4beea44U, 0x4bdecfa9U, 0xf6bb4b60U, 0xbebfbc70U, 0x289b7ec6U, 0xeaa127faU,
        0xd4ef3085U, 0x04881d05U, 0xd9d4d039U, 0xe6db99e5U, 0x1fa27cf8U, 0xc4ac5665U,
        0xf4292244U, 0x432aff97U, 0xab9423a7U, 0xfc93a039U, 0x655b59c3U, 0x8f0ccc92U,
        0xffeff47dU, 0x85845dd1U, 0x6fa87e4fU, 0xfe2ce6e0U, 0xa3014314U, 0x4e0811a1U,
        0xf7537e82U, 0xbd3af235U, 0x2ad7d2bbU, 0xeb86d391U};

    static constexpr std::array<unsigned, 64> S = {
        7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
        5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
        4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
        6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};

    static State init() { return {0x67452301U, 0xefcdab89U, 0x98badcfeU, 0x10325476U}; }

    static void compress(State& st, const u8* blk) {
        std::array<u32, 16> m{};
        for (std::size_t i = 0; i < 16; ++i) {
            m[i] = load_le32(blk + 4 * i);
        }
        u32 a = st[0];
        u32 b = st[1];
        u32 c = st[2];
        u32 d = st[3];
        for (unsigned i = 0; i < 64; ++i) {
            u32 f = 0;
            unsigned g = 0;
            if (i < 16) {
                f = (b & c) | (~b & d);
                g = i;
            } else if (i < 32) {
                f = (d & b) | (~d & c);
                g = (5U * i + 1U) % 16U;
            } else if (i < 48) {
                f = b ^ c ^ d;
                g = (3U * i + 5U) % 16U;
            } else {
                f = c ^ (b | ~d);
                g = (7U * i) % 16U;
            }
            const u32 old_d = d;
            d = c;
            c = b;
            b = b + rotl32(a + f + K[i] + m[g], S[i]);
            a = old_d;
        }
        st[0] += a;
        st[1] += b;
        st[2] += c;
        st[3] += d;
    }

    static std::string digest(const State& st) {
        std::array<u8, 16> out{};
        for (std::size_t i = 0; i < 4; ++i) {
            store_le32(out.data() + 4 * i, st[i]);
        }
        return to_hex(out.data(), out.size());
    }
};

// SHA-1, FIPS 180-4 / RFC 3174.
struct Sha1 {
    using State = std::array<u32, 5>;
    static constexpr std::size_t kBlock = 64;
    static constexpr std::size_t kLenField = 8;
    static constexpr bool kLittleEndianLength = false;

    static State init() {
        return {0x67452301U, 0xEFCDAB89U, 0x98BADCFEU, 0x10325476U, 0xC3D2E1F0U};
    }

    static void compress(State& st, const u8* blk) {
        std::array<u32, 80> w{};
        for (std::size_t i = 0; i < 16; ++i) {
            w[i] = load_be32(blk + 4 * i);
        }
        for (std::size_t i = 16; i < 80; ++i) {
            w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }
        u32 a = st[0];
        u32 b = st[1];
        u32 c = st[2];
        u32 d = st[3];
        u32 e = st[4];
        for (std::size_t i = 0; i < 80; ++i) {
            u32 f = 0;
            u32 k = 0;
            if (i < 20) {
                f = (b & c) | (~b & d);
                k = 0x5A827999U;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1U;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCU;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6U;
            }
            const u32 t = rotl32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl32(b, 30);
            b = a;
            a = t;
        }
        st[0] += a;
        st[1] += b;
        st[2] += c;
        st[3] += d;
        st[4] += e;
    }

    static std::string digest(const State& st) {
        std::array<u8, 20> out{};
        for (std::size_t i = 0; i < 5; ++i) {
            store_be32(out.data() + 4 * i, st[i]);
        }
        return to_hex(out.data(), out.size());
    }
};

// SHA-256, FIPS 180-4.
struct Sha256 {
    using State = std::array<u32, 8>;
    static constexpr std::size_t kBlock = 64;
    static constexpr std::size_t kLenField = 8;
    static constexpr bool kLittleEndianLength = false;

    static constexpr std::array<u32, 64> K = {
        0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U,
        0x923f82a4U, 0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
        0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U,
        0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
        0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U,
        0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
        0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
        0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
        0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU,
        0x5b9cca4fU, 0x682e6ff3U, 0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
        0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U};

    static State init() {
        return {0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};
    }

    static void compress(State& st, const u8* blk) {
        std::array<u32, 64> w{};
        for (std::size_t i = 0; i < 16; ++i) {
            w[i] = load_be32(blk + 4 * i);
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const u32 x = w[i - 15];
            const u32 y = w[i - 2];
            const u32 s0 = rotr32(x, 7) ^ rotr32(x, 18) ^ (x >> 3U);
            const u32 s1 = rotr32(y, 17) ^ rotr32(y, 19) ^ (y >> 10U);
            w[i] = s1 + w[i - 7] + s0 + w[i - 16];
        }
        u32 a = st[0];
        u32 b = st[1];
        u32 c = st[2];
        u32 d = st[3];
        u32 e = st[4];
        u32 f = st[5];
        u32 g = st[6];
        u32 h = st[7];
        for (std::size_t i = 0; i < 64; ++i) {
            const u32 big_s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
            const u32 ch = (e & f) ^ (~e & g);
            const u32 t1 = h + big_s1 + ch + K[i] + w[i];
            const u32 big_s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
            const u32 maj = (a & b) ^ (a & c) ^ (b & c);
            const u32 t2 = big_s0 + maj;
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        st[0] += a;
        st[1] += b;
        st[2] += c;
        st[3] += d;
        st[4] += e;
        st[5] += f;
        st[6] += g;
        st[7] += h;
    }

    static std::string digest(const State& st) {
        std::array<u8, 32> out{};
        for (std::size_t i = 0; i < 8; ++i) {
            store_be32(out.data() + 4 * i, st[i]);
        }
        return to_hex(out.data(), out.size());
    }
};

// SHA-512, FIPS 180-4 (128-byte blocks, 128-bit length field).
struct Sha512 {
    using State = std::array<u64, 8>;
    static constexpr std::size_t kBlock = 128;
    static constexpr std::size_t kLenField = 16;
    static constexpr bool kLittleEndianLength = false;

    static constexpr std::array<u64, 80> K = {
        0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
        0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
        0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
        0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
        0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
        0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
        0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
        0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
        0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
        0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
        0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
        0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
        0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
        0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
        0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
        0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
        0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
        0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
        0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
        0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL};

    static State init() {
        return {0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL,
                0xa54ff53a5f1d36f1ULL, 0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL,
                0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL};
    }

    static void compress(State& st, const u8* blk) {
        std::array<u64, 80> w{};
        for (std::size_t i = 0; i < 16; ++i) {
            w[i] = load_be64(blk + 8 * i);
        }
        for (std::size_t i = 16; i < 80; ++i) {
            const u64 x = w[i - 15];
            const u64 y = w[i - 2];
            const u64 s0 = rotr64(x, 1) ^ rotr64(x, 8) ^ (x >> 7U);
            const u64 s1 = rotr64(y, 19) ^ rotr64(y, 61) ^ (y >> 6U);
            w[i] = s1 + w[i - 7] + s0 + w[i - 16];
        }
        u64 a = st[0];
        u64 b = st[1];
        u64 c = st[2];
        u64 d = st[3];
        u64 e = st[4];
        u64 f = st[5];
        u64 g = st[6];
        u64 h = st[7];
        for (std::size_t i = 0; i < 80; ++i) {
            const u64 big_s1 = rotr64(e, 14) ^ rotr64(e, 18) ^ rotr64(e, 41);
            const u64 ch = (e & f) ^ (~e & g);
            const u64 t1 = h + big_s1 + ch + K[i] + w[i];
            const u64 big_s0 = rotr64(a, 28) ^ rotr64(a, 34) ^ rotr64(a, 39);
            const u64 maj = (a & b) ^ (a & c) ^ (b & c);
            const u64 t2 = big_s0 + maj;
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        st[0] += a;
        st[1] += b;
        st[2] += c;
        st[3] += d;
        st[4] += e;
        st[5] += f;
        st[6] += g;
        st[7] += h;
    }

    static std::string digest(const State& st) {
        std::array<u8, 64> out{};
        for (std::size_t i = 0; i < 8; ++i) {
            store_be64(out.data() + 8 * i, st[i]);
        }
        return to_hex(out.data(), out.size());
    }
};

// Incremental Merkle-Damgard hasher: buffers partial blocks and applies the
// standard 0x80 / zero / bit-length padding in finish().
template <typename P>
class Hasher {
public:
    Hasher() : state_(P::init()) {}

    void update(std::span<const u8> data) {
        total_ += data.size();
        std::size_t off = 0;
        if (used_ > 0) {
            const std::size_t take = std::min(P::kBlock - used_, data.size());
            std::copy_n(data.data(), take, buf_.begin() + static_cast<std::ptrdiff_t>(used_));
            used_ += take;
            off += take;
            if (used_ == P::kBlock) {
                P::compress(state_, buf_.data());
                used_ = 0;
            }
        }
        while (data.size() - off >= P::kBlock) {
            P::compress(state_, data.data() + off);
            off += P::kBlock;
        }
        if (off < data.size()) {
            const std::size_t rest = data.size() - off;
            std::copy_n(data.data() + off, rest, buf_.begin());
            used_ = rest;
        }
    }

    std::string finish() {
        const u64 bit_len = total_ * 8U;
        buf_[used_++] = 0x80;
        if (used_ > P::kBlock - P::kLenField) {
            std::fill(buf_.begin() + static_cast<std::ptrdiff_t>(used_), buf_.end(), u8{0});
            P::compress(state_, buf_.data());
            used_ = 0;
        }
        std::fill(buf_.begin() + static_cast<std::ptrdiff_t>(used_),
                  buf_.begin() + static_cast<std::ptrdiff_t>(P::kBlock - P::kLenField), u8{0});
        // The bit length occupies the final 8 bytes; any wider length field
        // (SHA-512) keeps its high bytes zero, which the fill above already did.
        const std::size_t len_at = P::kBlock - 8;
        for (std::size_t i = 0; i < 8; ++i) {
            const auto shift = P::kLittleEndianLength ? 8U * i : 8U * (7U - i);
            buf_[len_at + i] = static_cast<u8>(bit_len >> shift);
        }
        P::compress(state_, buf_.data());
        return P::digest(state_);
    }

private:
    typename P::State state_;
    std::array<u8, P::kBlock> buf_{};
    std::size_t used_ = 0;
    u64 total_ = 0;
};

template <typename P>
std::string digest_bytes(std::span<const u8> bytes) {
    Hasher<P> h;
    h.update(bytes);
    return h.finish();
}

template <typename P>
std::string digest_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open file for hashing: " + path.string());
    }
    Hasher<P> h;
    std::vector<u8> chunk(64U * 1024U);
    for (;;) {
        in.read(reinterpret_cast<char*>(chunk.data()), static_cast<std::streamsize>(chunk.size()));
        const auto n = static_cast<std::size_t>(in.gcount());
        if (n == 0) {
            break;
        }
        h.update(std::span<const u8>(chunk.data(), n));
    }
    if (in.bad()) {
        throw std::runtime_error("read error while hashing file: " + path.string());
    }
    return h.finish();
}

} // namespace

std::string hex_digest(Algorithm algo, std::span<const u8> bytes) {
    switch (algo) {
    case Algorithm::Md5:
        return digest_bytes<Md5>(bytes);
    case Algorithm::Sha1:
        return digest_bytes<Sha1>(bytes);
    case Algorithm::Sha256:
        return digest_bytes<Sha256>(bytes);
    case Algorithm::Sha512:
        return digest_bytes<Sha512>(bytes);
    }
    throw std::invalid_argument("unknown hash algorithm");
}

std::string hex_digest(Algorithm algo, std::string_view text) {
    return hex_digest(algo, std::span<const u8>(reinterpret_cast<const u8*>(text.data()), text.size()));
}

std::string hex_digest_file(Algorithm algo, const std::filesystem::path& path) {
    switch (algo) {
    case Algorithm::Md5:
        return digest_file<Md5>(path);
    case Algorithm::Sha1:
        return digest_file<Sha1>(path);
    case Algorithm::Sha256:
        return digest_file<Sha256>(path);
    case Algorithm::Sha512:
        return digest_file<Sha512>(path);
    }
    throw std::invalid_argument("unknown hash algorithm");
}

std::string_view algorithm_name(Algorithm algo) noexcept {
    switch (algo) {
    case Algorithm::Md5:
        return "MD5";
    case Algorithm::Sha1:
        return "SHA-1";
    case Algorithm::Sha256:
        return "SHA-256";
    case Algorithm::Sha512:
        return "SHA-512";
    }
    return "";
}

} // namespace notedit::hash

#include "notedit/hash.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using notedit::hash::Algorithm;
using notedit::hash::hex_digest;
using notedit::hash::hex_digest_file;

// Removes the temporary file when the test scope ends, even on failure.
class TempFile {
public:
    explicit TempFile(const std::string& tag)
        : path_(std::filesystem::temp_directory_path() / ("notedit_hash_test_" + tag + ".bin")) {}
    ~TempFile() {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

std::vector<std::uint8_t> pattern_bytes(std::size_t n) {
    std::vector<std::uint8_t> v(n);
    for (std::size_t i = 0; i < n; ++i) {
        v[i] = static_cast<std::uint8_t>((i * 31U + 7U) & 0xFFU);
    }
    return v;
}

} // namespace

TEST(HashTest, AlgorithmNames) {
    EXPECT_EQ(notedit::hash::algorithm_name(Algorithm::Md5), "MD5");
    EXPECT_EQ(notedit::hash::algorithm_name(Algorithm::Sha1), "SHA-1");
    EXPECT_EQ(notedit::hash::algorithm_name(Algorithm::Sha256), "SHA-256");
    EXPECT_EQ(notedit::hash::algorithm_name(Algorithm::Sha512), "SHA-512");
}

TEST(HashTest, EmptyInputVectors) {
    EXPECT_EQ(hex_digest(Algorithm::Md5, std::string_view{}), "d41d8cd98f00b204e9800998ecf8427e");
    EXPECT_EQ(hex_digest(Algorithm::Sha1, std::string_view{}),
              "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    EXPECT_EQ(hex_digest(Algorithm::Sha256, std::string_view{}),
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(hex_digest(Algorithm::Sha512, std::string_view{}),
              "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce"
              "47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e");
}

TEST(HashTest, AbcVectors) {
    EXPECT_EQ(hex_digest(Algorithm::Md5, std::string_view{"abc"}), "900150983cd24fb0d6963f7d28e17f72");
    EXPECT_EQ(hex_digest(Algorithm::Sha1, std::string_view{"abc"}),
              "a9993e364706816aba3e25717850c26c9cd0d89d");
    EXPECT_EQ(hex_digest(Algorithm::Sha256, std::string_view{"abc"}),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(hex_digest(Algorithm::Sha512, std::string_view{"abc"}),
              "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
              "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
}

TEST(HashTest, QuickBrownFoxVectors) {
    const std::string_view text = "The quick brown fox jumps over the lazy dog";
    EXPECT_EQ(hex_digest(Algorithm::Md5, text), "9e107d9d372bb6826bd81d3542a419d6");
    EXPECT_EQ(hex_digest(Algorithm::Sha1, text), "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12");
    EXPECT_EQ(hex_digest(Algorithm::Sha256, text),
              "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");
}

TEST(HashTest, MillionAVectors) {
    const std::string million(1'000'000, 'a');
    EXPECT_EQ(hex_digest(Algorithm::Md5, million), "7707d6ae4e027c70eea2a935c2296f21");
    EXPECT_EQ(hex_digest(Algorithm::Sha1, million), "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
    EXPECT_EQ(hex_digest(Algorithm::Sha256, million),
              "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(HashTest, PaddingBoundaryFileMatchesMemory) {
    const std::vector<std::size_t> lengths = {55, 56, 63, 64, 65, 111, 112, 127, 128, 129};
    const Algorithm algos[] = {Algorithm::Md5, Algorithm::Sha1, Algorithm::Sha256,
                               Algorithm::Sha512};
    for (const std::size_t n : lengths) {
        const auto data = pattern_bytes(n);
        const TempFile file("pad_" + std::to_string(n));
        {
            std::ofstream out(file.path(), std::ios::binary);
            out.write(reinterpret_cast<const char*>(data.data()),
                      static_cast<std::streamsize>(data.size()));
        }
        for (const Algorithm algo : algos) {
            SCOPED_TRACE("length=" + std::to_string(n) + " algo=" +
                         std::string(notedit::hash::algorithm_name(algo)));
            EXPECT_EQ(hex_digest(algo, std::span<const std::uint8_t>(data)),
                      hex_digest_file(algo, file.path()));
        }
    }
}

TEST(HashTest, FileStreamsLargerThanChunk) {
    // Larger than the 64 KiB streaming chunk so multiple reads are exercised.
    const auto data = pattern_bytes(200'001);
    const TempFile file("large");
    {
        std::ofstream out(file.path(), std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()),
                  static_cast<std::streamsize>(data.size()));
    }
    EXPECT_EQ(hex_digest(Algorithm::Sha256, std::span<const std::uint8_t>(data)),
              hex_digest_file(Algorithm::Sha256, file.path()));
}

TEST(HashTest, MissingFileThrows) {
    const auto missing = std::filesystem::temp_directory_path() / "notedit_hash_missing_file.bin";
    EXPECT_THROW(hex_digest_file(Algorithm::Md5, missing), std::runtime_error);
}

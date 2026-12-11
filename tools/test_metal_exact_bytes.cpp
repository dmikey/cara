// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone Apple Silicon CPU correctness gate; no renderer/device context.
#include "video_core/renderer_metal/pica_metal_exact_bytes.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <sys/mman.h>
#include <unistd.h>

extern "C" __attribute__((noinline)) bool cara_test_exact(const void* a, const void* b, std::size_t n) {
    return Cara::ExactMetalTextureBytesEqual(a, b, n);
}
static std::size_t checks = 0;
static void Compare(const void* a, const void* b, std::size_t n) {
    const bool expected = std::memcmp(a, b, n) == 0;
    if (cara_test_exact(a, b, n) != expected)
        throw std::runtime_error("Exact comparison differs from independent memcmp");
    ++checks;
}
struct Guarded {
    std::size_t page = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
    void* mapping = mmap(nullptr, page * 3, PROT_NONE, MAP_ANON | MAP_PRIVATE, -1, 0);
    Guarded() {
        if (mapping == MAP_FAILED) throw std::runtime_error("mmap failed");
        if (mprotect(begin(), page, PROT_READ | PROT_WRITE)) {
            munmap(mapping, page * 3); mapping = MAP_FAILED;
            throw std::runtime_error("mprotect failed");
        }
    }
    ~Guarded() { if (mapping != MAP_FAILED) munmap(mapping, page * 3); }
    std::uint8_t* begin() { return static_cast<std::uint8_t*>(mapping) + page; }
    std::uint8_t* end() { return begin() + page; }
};
int main() {
    std::vector<std::uint8_t> a(65792), b(65792);
    std::uint32_t random = 0x1937abcdu;
    for (auto& v : a) { random ^= random << 13; random ^= random >> 17; random ^= random << 5; v = random; }
    const auto check_case = [&](std::size_t length, std::size_t x, std::size_t y) {
        std::memcpy(b.data() + y, a.data() + x, length);
        Compare(a.data() + x, b.data() + y, length);
        Compare(a.data() + x, a.data() + x, length);
        if (!length) return;
        for (auto at : {std::size_t{0}, length / 2, length - 1}) {
            b[y + at] ^= 0x80;
            Compare(a.data() + x, b.data() + y, length);
            b[y + at] ^= 0x80;
        }
    };
    for (std::size_t n = 0; n <= 513; ++n)
        for (std::size_t x = 0; x != 32; ++x)
            for (std::size_t y = 0; y != 32; y += 3)
                check_case(n, x, y);
    for (auto n : {1023u, 1024u, 1025u, 4095u, 4096u, 4097u, 65535u})
        for (std::size_t x = 0; x != 32; ++x)
            for (std::size_t y = 0; y != 32; ++y)
                check_case(n, x, y);
    std::memcpy(b.data(), a.data(), 513);
    for (std::size_t at = 0; at < 513; ++at)
        for (unsigned bit = 0; bit < 8; ++bit) {
            b[at] ^= std::uint8_t(1u << bit);
            Compare(a.data(), b.data(), 513);
            b[at] ^= std::uint8_t(1u << bit);
        }
    for (std::size_t offset = 0; offset < 64; ++offset)
        Compare(a.data(), a.data() + offset, 4097);
    Guarded left, right;
    for (std::size_t i = 0; i < left.page; ++i) left.begin()[i] = std::uint8_t(i * 37);
    // Exact source end meets inaccessible pages on both inputs: any overread faults.
    for (std::size_t n = 1; n <= left.page; ++n) {
        auto* x = left.end() - n; auto* y = right.end() - n;
        std::memcpy(y, x, n); Compare(x, y, n);
        y[n - 1] ^= 1; Compare(x, y, n); y[n - 1] ^= 1;
    }
    // Inaccessible preceding pages plus independent input offsets.
    std::memcpy(right.begin(), left.begin(), left.page);
    for (std::size_t n = 1; n <= 513; ++n) Compare(left.begin(), right.begin(), n);
    if (!cara_test_exact(nullptr, nullptr, 0)) throw std::runtime_error("Empty input mismatch");
#if defined(__aarch64__) && defined(__ARM_NEON)
    const char* simd = "true";
#else
    const char* simd = "false";
#endif
    std::printf("{\"passed\":true,\"checks\":%zu,\"guard_pages\":true,\"simd_compiled\":%s}\n", checks, simd);
}

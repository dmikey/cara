// SPDX-License-Identifier: GPL-2.0-or-later
// Authored unsigned CIA + AES fixtures; no game, firmware or console data.
#include "common/cia_rom.h"
#include "common/file_util.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cryptopp/aes.h>
#include <cryptopp/modes.h>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

// Path-based metadata helpers are not used by this in-memory production-reader
// fixture. These two stubs avoid linking the unrelated archive/OS I/O stack.
#ifdef CARA_CIA_CRYPTO_STANDALONE_IO_STUBS
namespace FileUtil {
IOFile::IOFile(const std::string &, const char[]) {}
IOFile::~IOFile() = default;
} // namespace FileUtil
#endif
namespace {
constexpr u64 Title = 0x000400000ffac000ULL;
constexpr u16 Index = 0x1234;
const FileUtil::CiaTitleKey Key{0x10, 0x22, 0x34, 0x46, 0x58, 0x6a, 0x7c, 0x8e,
                                0x90, 0xa2, 0xb4, 0xc6, 0xd8, 0xea, 0xfc, 0x0e};
void Put(std::vector<u8> &b, std::size_t at, u64 v, unsigned n,
         bool big = false) {
  for (unsigned i = 0; i < n; ++i)
    b.at(at + i) = static_cast<u8>(v >> (8 * (big ? n - 1 - i : i)));
}
std::size_t Align64(std::size_t n) { return (n + 63) & ~std::size_t(63); }
struct Fixture {
  std::vector<u8> archive, plain;
  std::size_t content, ticket;
};
Fixture Make(bool encrypted, u8 key_tag = 0) {
  Fixture f;
  f.plain.resize(3 * 65536 + 512);
  for (std::size_t i = 0; i < f.plain.size(); ++i)
    f.plain[i] = static_cast<u8>(i * 37 + i / 17);
  std::memcpy(f.plain.data() + 0x100, "NCCH", 4);
  Put(f.plain, 0x104, f.plain.size() / 512, 4);
  Put(f.plain, 0x118, Title, 8);
  f.plain[0x18d] = 2;
  f.plain[0x18e] = 0;
  f.plain[0x18f] = 4;
  const auto ticket = Align64(0x2020), tmd = Align64(ticket + 0x350),
             data = Align64(tmd + 0x140 + 0x9c4 + 3 * 0x30);
  f.ticket = ticket;
  f.content = data + 512;
  f.archive.resize(data + 512 + f.plain.size() + 512);
  Put(f.archive, 0, 0x2020, 4);
  Put(f.archive, 12, 0x350, 4);
  Put(f.archive, 16, 0x140 + 0x9c4 + 3 * 0x30, 4);
  Put(f.archive, 24, 1024 + f.plain.size(), 8);
  Put(f.archive, ticket, 0x10004, 4, true);
  Put(f.archive, ticket + 0x140 + 0x9c, Title, 8, true);
  f.archive[ticket + 0x140 + 0xb1] = key_tag;
  Put(f.archive, tmd, 0x10004, 4, true);
  Put(f.archive, tmd + 0x140 + 0x4c, Title, 8, true);
  Put(f.archive, tmd + 0x140 + 0x9e, 3, 2, true);
  Put(f.archive, tmd + 0x140 + 0xa0, Index, 2, true);
  for (unsigned i = 0; i < 3; ++i) {
    const unsigned index = i == 0 ? 1 : i == 1 ? Index : Index + 1;
    const auto at = tmd + 0x140 + 0x9c4 + i * 0x30;
    f.archive[0x20 + index / 8] |= 0x80 >> (index % 8);
    Put(f.archive, at, 0xabc0 + i, 4, true);
    Put(f.archive, at + 4, index, 2, true);
    Put(f.archive, at + 6, encrypted && i == 1 ? 1 : 0, 2, true);
    Put(f.archive, at + 8, i == 1 ? f.plain.size() : 512, 8, true);
  }
  if (encrypted) {
    std::array<u8, 16> iv{};
    iv[0] = Index >> 8;
    iv[1] = Index & 255;
    CryptoPP::CBC_Mode<CryptoPP::AES>::Encryption cipher(Key.data(), Key.size(),
                                                         iv.data());
    cipher.ProcessData(f.archive.data() + f.content, f.plain.data(),
                       f.plain.size());
  } else
    std::copy(f.plain.begin(), f.plain.end(), f.archive.begin() + f.content);
  return f;
}
struct Stats {
  std::atomic<unsigned> closed{0};
  std::atomic<std::size_t> largest{0};
};
class Memory final : public FileUtil::IOHandler {
public:
  Memory(std::shared_ptr<const std::vector<u8>> bytes,
         std::shared_ptr<Stats> stats, std::size_t unavailable = SIZE_MAX)
      : bytes(std::move(bytes)), stats(std::move(stats)),
        unavailable(unavailable) {}
  ~Memory() { ++stats->closed; }
  std::size_t Read(void *out, std::size_t size, std::size_t count) override {
    if (!size || count > SIZE_MAX / size)
      return 0;
    auto n = std::min<std::size_t>(size * count, bytes->size() - pos);
    if (pos >= unavailable)
      return 0;
    n = std::min(n, unavailable - pos);
    if (n)
      std::memcpy(out, bytes->data() + pos, n);
    pos += n;
    auto old = stats->largest.load();
    while (old < n && !stats->largest.compare_exchange_weak(old, n)) {
    }
    return n / size;
  }
  std::size_t Write(const void *, std::size_t, std::size_t) override {
    assert(false);
    return 0;
  }
  bool Seek(s64 offset, int origin) override {
    const auto base = origin == SEEK_SET   ? 0
                      : origin == SEEK_CUR ? s64(pos)
                      : origin == SEEK_END ? s64(bytes->size())
                                           : -1;
    if (base < 0 || offset < -base || offset > s64(bytes->size()) - base)
      return false;
    pos = base + offset;
    return true;
  }
  u64 Tell() override { return pos; }
  u64 GetSize() override { return bytes->size(); }
  bool Resize(u64) override {
    assert(false);
    return false;
  }
  bool Flush() override { return true; }

private:
  std::shared_ptr<const std::vector<u8>> bytes;
  std::shared_ptr<Stats> stats;
  std::size_t unavailable, pos = 0;
};
std::optional<FileUtil::CiaTitleKey> Resolve(std::span<const u8> ticket) {
  assert(ticket.size() == 0x350);
  if (ticket[0x140 + 0xb1] == 0xff)
    return {};
  auto key = Key;
  if (ticket[0x140 + 0xb1] == 0xfe)
    key[0] ^= 1;
  return key;
}
std::optional<FileUtil::CiaTitleKey> Other(std::span<const u8>) { return {}; }
std::unique_ptr<FileUtil::IOHandler>
Open(const Fixture &f, std::shared_ptr<Stats> stats = std::make_shared<Stats>(),
     std::size_t unavailable = SIZE_MAX) {
  return FileUtil::OpenCiaRom(std::make_unique<Memory>(
      std::make_shared<const std::vector<u8>>(f.archive), std::move(stats),
      unavailable));
}
void Check(FileUtil::IOHandler &file, const Fixture &f, std::size_t at,
           std::size_t count) {
  assert(at <= f.plain.size());
  assert(file.Seek(at, SEEK_SET));
  std::vector<u8> result(count + 8, 0xcd);
  auto n = file.Read(result.data(), 1, count);
  assert(n == std::min(count, f.plain.size() - at));
  assert(std::equal(result.begin(), result.begin() + n, f.plain.begin() + at));
  assert(result[n] == 0xcd);
  assert(file.Tell() == at + n);
}
} // namespace
int main() {
  auto plain = Make(false), encrypted = Make(true);
  const auto original = encrypted.archive;
  {
    auto file = Open(plain);
    assert(file);
    Check(*file, plain, 0, plain.plain.size() + 100);
  }
  assert(!Open(encrypted));
  assert(!FileUtil::RegisterCiaTitleKeyResolver(nullptr));
  assert(FileUtil::RegisterCiaTitleKeyResolver(Resolve));
  assert(FileUtil::RegisterCiaTitleKeyResolver(Resolve));
  assert(!FileUtil::RegisterCiaTitleKeyResolver(Other));
  auto stats = std::make_shared<Stats>();
  auto file = Open(encrypted, stats);
  assert(file && file->GetSize() == encrypted.plain.size());
  for (auto at :
       {0u, 1u, 15u, 16u, 17u, 511u, 512u, 65535u, 65536u, 65537u, 131071u})
    for (auto count :
         {0u, 1u, 15u, 16u, 17u, 511u, 512u, 65535u, 65536u, 65537u})
      Check(*file, encrypted, at, count);
  std::mt19937 random(0x1236a);
  for (unsigned i = 0; i < 1024; ++i)
    Check(*file, encrypted, random() % encrypted.plain.size(), random() % 4096);
  Check(*file, encrypted, encrypted.plain.size() - 3, 300);
  assert(!file->Seek(1, SEEK_END));
  assert(!file->Seek(-1, SEEK_SET));
  assert(!file->Seek(std::numeric_limits<s64>::min(), SEEK_CUR));
  assert(!file->Seek(0, 27));
  assert(file->Seek(7, SEEK_SET));
  std::array<u8, 64> item{};
  assert(file->Read(item.data(), 4, 9) == 9);
  assert(
      std::equal(item.begin(), item.begin() + 36, encrypted.plain.begin() + 7));
  auto before = file->Tell();
  assert(file->Read(item.data(), SIZE_MAX, 2) == 0 && file->Tell() == before);
  assert(file->Read(nullptr, 1, 5) == 0 && file->Tell() == before);
  assert(file->Write(item.data(), 1, item.size()) == 0 && !file->Resize(0));
  file.reset();
  assert(stats->closed == 1 && stats->largest <= 65536);
  assert(encrypted.archive == original);
  assert(!Open(Make(true, 0xff)));
  assert(!Open(Make(true, 0xfe)));
  for (unsigned n : {1u, 15u, 16u, 511u}) {
    auto bad = encrypted;
    bad.archive.resize(bad.archive.size() - n);
    assert(!Open(bad));
  }
  {
    auto bad = encrypted;
    bad.archive[bad.content + 0x100] ^= 1;
    assert(!Open(bad));
  }
  {
    auto bad = encrypted;
    bad.archive[0x20 + Index / 8] = 0;
    assert(!Open(bad));
  }
  {
    auto bad = encrypted;
    Put(bad.archive, 0, 0xffffffff, 4);
    assert(!Open(bad));
  }
  {
    auto truncated =
        Open(encrypted, std::make_shared<Stats>(), encrypted.content + 131072);
    assert(truncated);
    std::vector<u8> out(encrypted.plain.size());
    auto n = truncated->Read(out.data(), 1, out.size());
    assert(n == 131072 &&
           std::equal(out.begin(), out.begin() + n, encrypted.plain.begin()));
    assert(truncated->Read(out.data(), 1, 16) == 0);
  }
  std::vector<std::thread> readers;
  for (unsigned t = 0; t < 4; ++t)
    readers.emplace_back([&, t] {
      auto independent = Open(encrypted);
      assert(independent);
      std::mt19937 rng(123 + t);
      for (unsigned i = 0; i < 128; ++i)
        Check(*independent, encrypted, rng() % encrypted.plain.size(),
              rng() % 1024);
    });
  for (auto &t : readers)
    t.join();
  readers.clear();
  // Shared stream operations serialize individually, just like ordinary file
  // I/O; seek+read is not promised as an atomic pair. Every result must
  // nevertheless be a valid block at some seek position, never broken CBC state
  // from a peer.
  auto shared = Open(encrypted);
  std::set<std::string> expected;
  for (std::size_t at = 0; at < encrypted.plain.size(); at += 32)
    expected.emplace(
        reinterpret_cast<const char *>(encrypted.plain.data() + at), 32);
  for (unsigned t = 0; t < 4; ++t)
    readers.emplace_back([&, t] {
      std::mt19937 rng(765 + t);
      for (unsigned i = 0; i < 128; ++i) {
        auto at = (rng() % (encrypted.plain.size() / 32)) * 32;
        assert(shared->Seek(at, SEEK_SET));
        std::array<char, 32> block{};
        auto n = shared->Read(block.data(), 1, block.size());
        assert(n == 0 || n == 32);
        if (n)
          assert(expected.contains(std::string(block.data(), block.size())));
      }
    });
  for (auto &t : readers)
    t.join();
  std::cout
      << "PASS authored encrypted CIA production reader: "
         "plaintext/no-provider; once-only resolver; nonzero TMD index IV; "
         "1100+ arbitrary byte/block/chunk reads; EOF/fread/seek/overflow; "
         "missing/wrong keys; truncation/ciphertext/bitmap/header corruption; "
         "bounded source reads; independent and shared cursor concurrency; no "
         "source writes, conversion files or background job. Core "
         "NCCH/title-key/platform launch remain separate gates.\\n";
}

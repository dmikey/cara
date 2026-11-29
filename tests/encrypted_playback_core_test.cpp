// SPDX-License-Identifier: GPL-2.0-or-later
// Authored unsigned containers only. No guest code is executed by this test.
#include "common/file_util.h"
#include "core/file_sys/ncch_container.h"
#include "core/file_sys/seed_db.h"
#include "core/frontend/apple/cia_open.h"
#include "core/hw/aes/key.h"
#include "core/hw/aes/retail_crypto_defaults.h"
#include "core/loader/loader.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cryptopp/aes.h>
#include <cryptopp/modes.h>
#include <cryptopp/sha.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>
namespace {
using Bytes = std::vector<u8>;
using Key = HW::AES::AESKey;
constexpr u64 Title = 0x000400000ffac000ULL;
const Key UserX{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
const Key UserY{17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
const Key UserN{33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48};
const Key SeedKey{65, 66, 67, 68, 69, 70, 71, 72,
                  73, 74, 75, 76, 77, 78, 79, 80};
const Key TitleKey{49, 50, 51, 52, 53, 54, 55, 56,
                   57, 58, 59, 60, 61, 62, 63, 64};
std::filesystem::path root;
void Put(Bytes &b, size_t at, u64 v, unsigned n, bool be = false) {
  for (unsigned i = 0; i < n; ++i)
    b.at(at + i) = v >> (8 * (be ? n - 1 - i : i));
}
size_t A64(size_t n) { return (n + 63) & ~size_t(63); }
void Write(const std::filesystem::path &p, const Bytes &b) {
  std::ofstream f(p, std::ios::binary);
  f.write(reinterpret_cast<const char *>(b.data()), b.size());
  assert(f.good());
}
std::string Hex(const Key &k) {
  constexpr char h[] = "0123456789abcdef";
  std::string s;
  for (auto v : k) {
    s += h[v >> 4];
    s += h[v & 15];
  }
  return s;
}
// Separate bytewise reference for the published 128-bit scrambler; no
// production arithmetic helper.
Key Rotate(Key a, unsigned n) {
  while (n--) {
    auto bit = a[0] >> 7;
    for (unsigned i = 0; i < 15; ++i)
      a[i] = (a[i] << 1) | (a[i + 1] >> 7);
    a[15] = (a[15] << 1) | bit;
  }
  return a;
}
Key Derive(Key x, const Key &y) {
  auto a = Rotate(x, 2);
  const Key c{0x1f, 0xf9, 0xe9, 0xaa, 0xc5, 0xfe, 0x04, 0x08,
              0x02, 0x45, 0x91, 0xdc, 0x5d, 0x52, 0x76, 0x8a};
  unsigned carry = 0;
  for (int i = 15; i >= 0; --i) {
    unsigned v = (a[i] ^ y[i]) + c[i] + carry;
    a[i] = v;
    carry = v >> 8;
  }
  return Rotate(a, 87);
}
void Hash(u8 *out, const u8 *data, size_t n) {
  CryptoPP::SHA256{}.CalculateDigest(out, data, n);
}
Key Ctr(unsigned kind) {
  Key iv{};
  for (unsigned i = 0; i < 8; ++i)
    iv[i] = Title >> (8 * (7 - i));
  iv[8] = kind;
  return iv;
}
void Crypt(Bytes &b, size_t at, size_t len, const Key &key, unsigned kind,
           size_t skip = 0) {
  auto iv = Ctr(kind);
  CryptoPP::CTR_Mode<CryptoPP::AES>::Encryption enc(key.data(), key.size(),
                                                    iv.data());
  enc.Seek(skip);
  enc.ProcessData(b.data() + at, b.data() + at, len);
}
Bytes Code() {
  Bytes b(256);
  for (size_t i = 0; i < b.size(); ++i)
    b[i] = (i * 19 + 7) & 255;
  return b;
}
Bytes Rom() {
  Bytes b(4096);
  for (size_t i = 0; i < b.size(); ++i)
    b[i] = (i * 31 + i / 11) & 255;
  return b;
}
Bytes Ncch(unsigned method = 0, bool plaintext = false, bool stripped = false,
           bool seeded = false, bool no_exheader = false) {
  Bytes b(0x4000);
  NCCH_Header h{};
  h.magic = Loader::MakeMagic('N', 'C', 'C', 'H');
  h.content_size = b.size() / 512;
  h.program_id = Title;
  h.version = 2;
  std::memcpy(h.partition_id, &h.program_id, 8);
  h.is_executable.Assign(1);
  h.no_crypto.Assign(plaintext);
  h.seed_crypto.Assign(seeded);
  h.secondary_key_slot = method;
  h.extended_header_size = no_exheader ? 0 : 0x400;
  h.exefs_offset = 6;
  h.exefs_size = 4;
  h.romfs_offset = 16;
  h.romfs_size = 16;
  Key y{};
  for (unsigned i = 0; i < 16; ++i)
    y[i] = h.signature[i] = 0x40 + i;
  ExHeader_Header ex{};
  std::memcpy(ex.codeset_info.name, "AUTHORED", 8);
  ex.system_info.jump_id = Title;
  ex.arm11_system_local_caps.program_id = Title;
  ex.codeset_info.text.address = 0x100000;
  ex.codeset_info.text.code_size = 256;
  std::memcpy(b.data() + 512, &ex, sizeof(ex));
  Hash(h.extended_header_hash, b.data() + 512, h.extended_header_size);
  auto code = Code();
  ExeFs_Header ef{};
  std::memcpy(ef.section[0].name, ".code", 5);
  ef.section[0].size = code.size();
  Hash(ef.hashes[7], code.data(), code.size());
  std::memcpy(b.data() + 0xc00, &ef, sizeof(ef));
  std::copy(code.begin(), code.end(), b.begin() + 0xe00);
  auto rom = Rom();
  std::copy(rom.begin(), rom.end(), b.begin() + 0x3000);
  Key secondary_y = y;
  if (seeded) {
    std::array<u8, 24> check{};
    std::copy(SeedKey.begin(), SeedKey.end(), check.begin());
    std::memcpy(check.data() + 16, &h.program_id, 8);
    std::array<u8, 32> digest{};
    Hash(digest.data(), check.data(), check.size());
    std::copy_n(digest.begin(), 4, h.reserved_0);
    std::array<u8, 32> input{};
    std::copy(y.begin(), y.end(), input.begin());
    std::copy(SeedKey.begin(), SeedKey.end(), input.begin() + 16);
    Hash(digest.data(), input.data(), input.size());
    std::copy_n(digest.begin(), 16, secondary_y.begin());
  }
  unsigned index = method == 0 ? 0 : method == 1 ? 1 : method == 10 ? 2 : 3;
  auto primary = Derive(HW::AES::RetailDefaults::NcchKeyX[0], y),
       secondary =
           Derive(HW::AES::RetailDefaults::NcchKeyX[index], secondary_y);
  if (!plaintext && !stripped) {
    if (!no_exheader)
      Crypt(b, 512, sizeof(ex), primary, 1);
    Crypt(b, 0xc00, sizeof(ef), primary, 2);
    Crypt(b, 0xe00, code.size(), secondary, 2, 512);
    Crypt(b, 0x2000, 0x2000, secondary, 3);
  }
  if (plaintext || stripped)
    h.extended_header_hash[0] ^= 1; // Historically accepted modified/plaintext
                                    // dumps retain stale hashes.
  std::memcpy(b.data(), &h, sizeof(h));
  return b;
}
Bytes Cia(const Bytes &content, bool outer = true, bool retail = true,
          u8 common_index = 0) {
  constexpr u16 index = 0x1234;
  const auto ticket = A64(0x2020), tmd = A64(ticket + 0x350),
             data = A64(tmd + 0x140 + 0x9c4 + 0x30);
  Bytes b(data + content.size());
  Put(b, 0, 0x2020, 4);
  Put(b, 12, 0x350, 4);
  Put(b, 16, 0x140 + 0x9c4 + 0x30, 4);
  Put(b, 24, content.size(), 8);
  b[0x20 + index / 8] |= 0x80 >> (index % 8);
  Put(b, ticket, 0x10004, 4, true);
  std::string issuer =
      retail ? "Root-CA00000003-XS0000000c" : "Root-CA00000004-XS00000009";
  std::copy(issuer.begin(), issuer.end(), b.begin() + ticket + 0x140);
  Put(b, ticket + 0x140 + 0x9c, Title, 8, true);
  b[ticket + 0x140 + 0xb1] = common_index;
  Key iv{};
  for (unsigned i = 0; i < 8; ++i)
    iv[i] = Title >> (8 * (7 - i));
  auto tk = TitleKey;
  auto ck = HW::AES::RetailDefaults::TicketCommonKey[common_index % 6];
  CryptoPP::CBC_Mode<CryptoPP::AES>::Encryption keyenc(ck.data(), ck.size(),
                                                       iv.data());
  keyenc.ProcessData(b.data() + ticket + 0x140 + 0x7f, tk.data(), tk.size());
  Put(b, tmd, 0x10004, 4, true);
  Put(b, tmd + 0x140 + 0x4c, Title, 8, true);
  Put(b, tmd + 0x140 + 0x9e, 1, 2, true);
  Put(b, tmd + 0x140 + 0xa0, index, 2, true);
  auto rec = tmd + 0x140 + 0x9c4;
  Put(b, rec, 0x9876, 4, true);
  Put(b, rec + 4, index, 2, true);
  Put(b, rec + 6, outer ? 1 : 0, 2, true);
  Put(b, rec + 8, content.size(), 8, true);
  Hash(b.data() + rec + 16, content.data(), content.size());
  if (outer) {
    iv = {};
    iv[0] = index >> 8;
    iv[1] = index & 255;
    CryptoPP::CBC_Mode<CryptoPP::AES>::Encryption enc(
        TitleKey.data(), TitleKey.size(), iv.data());
    enc.ProcessData(b.data() + data, content.data(), content.size());
  } else
    std::copy(content.begin(), content.end(), b.begin() + data);
  return b;
}
void Check(const std::string &name, const Bytes &b,
           Loader::ResultStatus expected = Loader::ResultStatus::Success) {
  auto p = root / name;
  Write(p, b);
  auto loader = Loader::GetLoader(p.string());
  assert(loader);
  auto [mode, status] = loader->LoadKernelSystemMode();
  assert(status == expected);
  if (status != Loader::ResultStatus::Success)
    return;
  std::vector<u8> code;
  assert(loader->ReadCode(code) == Loader::ResultStatus::Success &&
         code == Code());
  std::shared_ptr<FileSys::RomFSReader> rom;
  assert(loader->ReadRomFS(rom) == Loader::ResultStatus::Success && rom &&
         rom->GetSize() == 4096);
  auto want = Rom();
  for (size_t at : {0u, 1u, 15u, 16u, 777u, 4000u}) {
    Bytes out(std::min<size_t>(53, 4096 - at));
    assert(rom->ReadFile(at, out.size(), out.data()) == out.size());
    assert(std::equal(out.begin(), out.end(), want.begin() + at));
  }
  if (p.extension() == ".cia")
    assert(Frontend::Apple::InspectCia(p.string()).kind ==
           Frontend::Apple::CiaKind::Game);
}
void KeyMode(const std::string &mode) {
  auto sys = root / "sysdata";
  std::filesystem::create_directories(sys);
  std::string s;
  if (mode == "normal")
    s = "slot0x3DKeyN=" + Hex(UserN);
  if (mode == "xy")
    s = "slot0x3DKeyX=" + Hex(UserX) + "\nslot0x3DKeyY=" + Hex(UserY);
  if (mode == "x")
    s = "slot0x3DKeyX=" + Hex(UserX);
  if (mode == "y")
    s = "slot0x3DKeyY=" + Hex(UserY);
  if (mode == "common")
    s = "slot0x3DKeyX=" + Hex(UserX) + "\ncommon2=" + Hex(UserY);
  if (mode == "common-only")
    s = "common2=" + Hex(UserY);
  if (mode == "invalid")
    s = "slot0x3DKeyZ=" + Hex(UserN);
  if (mode == "ncch-normal")
    s = "slot0x2CKeyN=" + Hex(UserN);
  if (mode == "ncch-x")
    s = "slot0x2CKeyX=" + Hex(UserX);
  if (!s.empty()) {
    std::ofstream f(sys / "aes_keys.txt");
    f << s << '\n';
  }
  if (mode == "early-normal")
    HW::AES::SetNormalKey(HW::AES::NCCHSecure1, UserN);
  std::vector<std::thread> threads;
  for (unsigned i = 0; i < 4; ++i)
    threads.emplace_back([] { HW::AES::InitKeys(); });
  for (auto &t : threads)
    t.join();
  using namespace HW::AES;
  auto k = GetTicketCommonKey(2, true);
  if (mode == "normal")
    assert(k && *k == UserN);
  else if (mode == "xy" || mode == "common")
    assert(k && *k == Derive(UserX, UserY));
  else if (mode == "x" || mode == "y" || mode == "common-only")
    assert(!k);
  else
    assert(k && *k == RetailDefaults::TicketCommonKey[2]);
  assert(!GetTicketCommonKey(6, true));
  if (mode == "defaults" || mode == "invalid")
    assert(!GetTicketCommonKey(2, false));
  auto key = DeriveNormalKey(NCCHSecure1, UserY);
  assert(key);
  assert(*key ==
         ((mode == "ncch-normal" || mode == "early-normal")
              ? UserN
              : Derive(mode == "ncch-x" ? UserX : RetailDefaults::NcchKeyX[0],
                       UserY)));
}
} // namespace
int main(int argc, char **argv) {
  assert(argc == 3);
  root = argv[1];
  std::filesystem::create_directories(root);
  FileUtil::SetUserPath(root.string() + "/");
  const std::string mode = argv[2];
  if (mode != "containers") {
    KeyMode(mode);
    std::cout << "PASS key-policy " << mode << '\n';
    return 0;
  }
  // Exercise provider install at first metadata open, then fresh independent
  // reopens.
  for (unsigned method : {0u, 1u, 10u, 11u})
    Check("encrypted-" + std::to_string(method) + ".cxi", Ncch(method));
  Check("plaintext-homebrew.cxi", Ncch(0, true));
  Check("stripped-stale-hash.cxi", Ncch(0, false, true));
  Check("no-exheader.cxi", Ncch(0, false, false, false, true));
  auto n = Ncch();
  Check("nested.cia", Cia(n));
  Check("outer-only.cia", Cia(Ncch(0, true)));
  Check("inner-only.cia", Cia(n, false));
  for (unsigned i = 1; i < 6; ++i)
    Check("common-" + std::to_string(i) + ".cia", Cia(n, true, true, i));
  auto ncsd = Bytes(512);
  NCSD_Header sh{};
  sh.magic = Loader::MakeMagic('N', 'C', 'S', 'D');
  sh.partitions[0] = {1, u32(n.size() / 512)};
  std::memcpy(ncsd.data(), &sh, sizeof(sh));
  ncsd.insert(ncsd.end(), n.begin(), n.end());
  Check("encrypted.3ds", ncsd);
  auto wrong = n;
  wrong[0x200] ^= 1;
  Check("wrong-exheader.cxi", wrong, Loader::ResultStatus::ErrorEncrypted);
  auto codebad = n;
  codebad[0xe00] ^= 1;
  auto p = root / "wrong-code.cxi";
  Write(p, codebad);
  auto l = Loader::GetLoader(p.string());
  assert(l);
  std::vector<u8> code;
  assert(l->ReadCode(code) == Loader::ResultStatus::ErrorEncrypted);
  Check("missing-seed.cxi", Ncch(0, false, false, true),
        Loader::ResultStatus::ErrorMissingSeed);
  auto dev = root / "dev.cia";
  Write(dev, Cia(n, true, false));
  assert(!Loader::GetLoader(dev.string()));
  auto badindex = root / "badindex.cia";
  Write(badindex, Cia(n, true, true, 6));
  assert(!Loader::GetLoader(badindex.string()));
  FileSys::Seed seed{};
  seed.title_id = Title;
  seed.data = SeedKey;
  assert(FileSys::AddSeed(seed));
  Check("matching-seed.cxi", Ncch(0, false, false, true));
  auto badseed = Ncch(0, false, false, true);
  badseed[0x114] ^= 1;
  Check("mismatched-seed.cxi", badseed, Loader::ResultStatus::ErrorMissingSeed);
  // Concurrent opens keep independent title selectors/cursors.
  std::vector<std::thread> ts;
  for (unsigned i = 0; i < 4; ++i)
    ts.emplace_back(
        [&, i] { Check("concurrent-" + std::to_string(i) + ".cia", Cia(n)); });
  for (auto &t : ts)
    t.join();
  std::cout << "PASS authored core metadata/code/RomFS encrypted "
               "NCCH/NCSD/CIA; retail defaults, independent reopen, wrong "
               "key/hash, missing seed, plaintext stale hash and concurrency. "
               "No GPU/guest execution/platform launch proof.\n";
}

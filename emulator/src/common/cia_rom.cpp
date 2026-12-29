// SPDX-License-Identifier: GPL-2.0-or-later
#include "common/cia_rom.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <limits>
#include <mutex>
#include <optional>
#include <vector>
#ifdef __APPLE__
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <cryptopp/aes.h>
#include <cryptopp/modes.h>
#include "common/file_util.h"
#include "common/scope_exit.h"

namespace FileUtil {
namespace {
std::atomic<CiaTitleKeyResolver> title_key_resolver{nullptr};

constexpr u64 Align64(u64 n) {
    return (n + 63) & ~u64(63);
}

u64 Little(const u8* p, unsigned bytes) {
    u64 result = 0;
    for (unsigned i = 0; i < bytes; ++i)
        result |= u64(p[i]) << (8 * i);
    return result;
}

u64 Big(const u8* p, unsigned bytes) {
    u64 result = 0;
    for (unsigned i = 0; i < bytes; ++i)
        result = (result << 8) | p[i];
    return result;
}

u64 SignedBodyOffset(const u8* signature) {
    switch (Big(signature, 4)) {
    case 0x10000:
    case 0x10003:
        return 0x240;
    case 0x10001:
    case 0x10004:
        return 0x140;
    case 0x10002:
    case 0x10005:
        return 0x40;
    default:
        return 0;
    }
}

struct Region {
    u64 offset, length;
};

struct Package {
    u64 title;
    Region main;
    bool encrypted;
    Region ticket;
    u16 main_index;
};

template <typename Read>
std::optional<Package> ReadPackage(u64 physical, Read read) {
    if (physical > u64(std::numeric_limits<s64>::max()))
        return {};
    // CIA header, signed TMD body and content-chunk layouts correspond to
    // FileSys::CIAContainer and FileSys::TitleMetadata in the installer.
    std::array<u8, 0x2020> header;
    if (!read(0, header) || Little(header.data(), 4) != header.size() ||
        Little(header.data() + 4, 4) != 0)
        return {};
    const auto ticket = Align64(Align64(header.size()) + Little(&header[8], 4));
    const auto tmd = Align64(ticket + Little(&header[12], 4));
    const auto tmd_size = Little(&header[16], 4);
    // Cap signed metadata reads, including the installer’s subsequent ticket and TMD reads.
    if (Little(&header[8], 4) > (1 << 20) || Little(&header[12], 4) > (1 << 20) ||
        tmd_size > 0x240 + 0x9c4 + 0xffff * 0x30)
        return {};
    const auto data = Align64(tmd + tmd_size);
    const auto total = Little(&header[24], 8);
    if (data > physical || total > physical - data)
        return {};
    const auto meta_size = Little(&header[20], 4);
    if (meta_size && (meta_size < 0x400 || Align64(data + total) > physical ||
                      meta_size > physical - Align64(data + total)))
        return {};

    std::array<u8, 4> signature;
    if (!read(ticket, signature))
        return {};
    const auto ticket_body = SignedBodyOffset(signature.data());
    std::array<u8, 8> ticket_title;
    if (!ticket_body || ticket_body + 0x210 > Little(&header[12], 4) ||
        !read(ticket + ticket_body + 0x9c, ticket_title) || !read(tmd, signature))
        return {};
    const auto body_offset = SignedBodyOffset(signature.data());
    if (!body_offset)
        return {};
    std::array<u8, 0x9c4> body;
    if (tmd_size < body_offset + body.size() || !read(tmd + body_offset, body))
        return {};
    const auto title = Big(&body[0x4c], 8);
    const auto count = Big(&body[0x9e], 2);
    const auto boot_index = Big(&body[0xa0], 2);
    if (!title || title != Big(ticket_title.data(), 8) || count == 0 ||
        count * 0x30 > tmd_size - body_offset - body.size())
        return {};
    std::vector<u8> chunks(count * 0x30);
    if (!read(tmd + body_offset + body.size(), chunks))
        return {};
    std::vector<u32> update_ids;
    Region main{};
    bool encrypted = false;
    u64 consumed = 0;
    int previous_index = -1;
    for (unsigned i = 0; i < count; ++i) {
        const auto* chunk = chunks.data() + i * 0x30;
        const auto index = static_cast<unsigned>(Big(chunk + 4, 2));
        if (((title >> 32) == 0x0004000e && index != i) ||
            static_cast<int>(index) <= previous_index)
            return {};
        previous_index = static_cast<int>(index);
        if ((title >> 32) == 0x0004000e)
            update_ids.push_back(static_cast<u32>(Big(chunk, 4)));
        auto& present = header[0x20 + index / 8];
        const auto bit = 0x80u >> (index % 8);
        if (!(present & bit))
            continue;
        present &= ~bit;
        const u64 size = Big(chunk + 8, 8);
        if (!size || ((Big(chunk + 6, 2) & 1) && size % 16 != 0) || size > total - consumed)
            return {};
        if (index == boot_index) {
            encrypted = (Big(chunk + 6, 2) & 1) != 0;
            main = {data + consumed, size};
        }
        consumed += size;
    }
    std::sort(update_ids.begin(), update_ids.end());
    if (std::adjacent_find(update_ids.begin(), update_ids.end()) != update_ids.end())
        return {};
    if (!consumed || ((title >> 32) == 0x0004000e && !main.length) || consumed != total ||
        std::any_of(header.begin() + 0x20, header.end(), [](u8 mask) { return mask != 0; }))
        return {};
    return Package{
        title, main, encrypted, {ticket, Little(&header[12], 4)}, static_cast<u16>(boot_index)};
}

bool ExecutableHeader(std::span<const u8> ncch, const Package& package) {
    return ncch.size() == 0x200 && std::memcmp(ncch.data() + 0x100, "NCCH", 4) == 0 &&
           (ncch[0x18d] & 2) && Little(ncch.data() + 0x118, 8) == package.title &&
           ncch[0x18e] == 0 && Little(ncch.data() + 0x104, 4) * 0x200 == package.main.length;
}

// CBC permits independent reads when each request starts at a block boundary
// with the preceding ciphertext block as its IV. The content's first block uses
// the TMD content index (big endian, NOT the ordinal or content ID) followed by zeros.
// Each reader owns its source, cipher, cursor and bounded scratch allocation.
class EncryptedCiaReader final : public IOHandler {
public:
    EncryptedCiaReader(std::unique_ptr<IOHandler> file, const Package& package,
                       const CiaTitleKey& key)
        : source(std::move(file)), region(package.main) {
        first_iv[0] = static_cast<u8>(package.main_index >> 8);
        first_iv[1] = static_cast<u8>(package.main_index);
        cipher.SetKeyWithIV(key.data(), key.size(), first_iv.data());
    }
    std::size_t Read(void* buffer, std::size_t size, std::size_t count) override {
        std::lock_guard lock(mutex);
        if (!buffer || !size || count > std::numeric_limits<std::size_t>::max() / size)
            return 0;
        const u64 wanted = std::min<u64>(region.length - position, size * count);
        auto* destination = static_cast<u8*>(buffer);
        u64 done = 0;
        while (done < wanted) {
            const u64 block = position & ~u64(15);
            const auto skip = static_cast<std::size_t>(position - block);
            const auto bytes =
                static_cast<std::size_t>(std::min<u64>(wanted - done, scratch.size() - skip));
            const auto encrypted_bytes = (skip + bytes + 15) & ~std::size_t(15);
            auto iv = first_iv;
            if (block && !ReadAt(region.offset + block - iv.size(), iv.data(), iv.size()))
                break;
            if (encrypted_bytes > region.length - block ||
                !ReadAt(region.offset + block, scratch.data(), encrypted_bytes))
                break;
            cipher.Resynchronize(iv.data());
            cipher.ProcessData(scratch.data(), scratch.data(), encrypted_bytes);
            std::memcpy(destination + done, scratch.data() + skip, bytes);
            position += bytes;
            done += bytes;
        }
        return static_cast<std::size_t>(done) / size;
    }
    bool Seek(s64 offset, int whence) override {
        std::lock_guard lock(mutex);
        s64 origin = 0;
        switch (whence) {
        case SEEK_SET:
            break;
        case SEEK_CUR:
            origin = static_cast<s64>(position);
            break;
        case SEEK_END:
            origin = static_cast<s64>(region.length);
            break;
        default:
            return false;
        }
        if (offset < -origin || offset > static_cast<s64>(region.length) - origin)
            return false;
        position = static_cast<u64>(origin + offset);
        return true;
    }
    u64 Tell() override {
        std::lock_guard lock(mutex);
        return position;
    }
    u64 GetSize() override {
        return region.length;
    }
    std::size_t Write(const void*, std::size_t, std::size_t) override {
        return 0;
    }
    bool Resize(u64) override {
        return false;
    }
    bool Flush() override {
        return true;
    }

private:
    bool ReadAt(u64 offset, u8* buffer, std::size_t bytes) {
        return source->Seek(static_cast<s64>(offset), SEEK_SET) &&
               source->Read(buffer, 1, bytes) == bytes;
    }
    std::unique_ptr<IOHandler> source;
    const Region region;
    std::array<u8, 16> first_iv{};
    std::array<u8, 64 * 1024> scratch{};
    CryptoPP::CBC_Mode<CryptoPP::AES>::Decryption cipher;
    std::mutex mutex;
    u64 position = 0;
};

class CiaReader final : public IOHandler {
public:
    CiaReader(std::unique_ptr<IOHandler> file, Region region)
        : source(std::move(file)), region(region) {}
    std::size_t Read(void* buffer, std::size_t size, std::size_t count) override {
        if (!size || count > std::numeric_limits<std::size_t>::max() / size)
            return 0;
        const auto wanted = std::min<u64>(region.length - position, size * count);
        if (!wanted)
            return 0;
        const auto bytes = source->Read(buffer, 1, wanted);
        position += bytes;
        return bytes / size;
    }
    bool Seek(s64 offset, int whence) override {
        s64 origin = 0;
        switch (whence) {
        case SEEK_SET:
            break;
        case SEEK_CUR:
            origin = static_cast<s64>(position);
            break;
        case SEEK_END:
            origin = static_cast<s64>(region.length);
            break;
        default:
            return false;
        }
        if (offset < -origin || offset > static_cast<s64>(region.length) - origin)
            return false;
        const u64 next = origin + offset;
        if (!source->Seek(static_cast<s64>(region.offset + next), SEEK_SET))
            return false;
        position = next;
        return true;
    }
    u64 Tell() override {
        return position;
    }
    u64 GetSize() override {
        return region.length;
    }
    std::size_t Write(const void*, std::size_t, std::size_t) override {
        return 0;
    }
    bool Resize(u64) override {
        return false;
    }
    bool Flush() override {
        return true;
    }

private:
    std::unique_ptr<IOHandler> source;
    Region region;
    u64 position = 0;
};
} // namespace

template <typename Read>
static bool CheckPlainChild(u64 size, u64 expected, Read read) {
    const auto package = ReadPackage(size, read);
    std::array<u8, 0x200> ncch{};
    return (expected >> 32) == 0x00040001 && package && package->title == expected &&
           !package->encrypted && package->main.length >= ncch.size() &&
           read(package->main.offset, ncch) && ExecutableHeader(ncch, *package) &&
           (ncch[0x18f] & 4);
}

bool IsPlainDlpChild(std::span<const u8> data, u64 expected_title) {
    return CheckPlainChild(data.size(), expected_title, [&](u64 pos, auto& bytes) {
        if (pos > data.size() || bytes.size() > data.size() - pos)
            return false;
        std::copy_n(data.data() + pos, bytes.size(), bytes.begin());
        return true;
    });
}

static std::optional<Package> InspectPackage(const std::string& path) {
    IOFile file(path, "rb");
    if (!file.IsOpen())
        return {};
    const auto physical = file.GetSize();
    return ReadPackage(physical, [&](u64 offset, auto& buffer) {
        return offset <= physical && buffer.size() <= physical - offset &&
               file.Seek(static_cast<s64>(offset), SEEK_SET) &&
               file.ReadBytes(buffer.data(), buffer.size()) == buffer.size();
    });
}

std::optional<u64> GetCiaTitleId(const std::string& path) {
    const auto package = InspectPackage(path);
    return package ? std::optional<u64>{package->title} : std::nullopt;
}

bool IsEncryptedCia(const std::string& path) {
    const auto package = InspectPackage(path);
    return package && package->encrypted;
}

bool RegisterCiaTitleKeyResolver(CiaTitleKeyResolver resolver) {
    if (!resolver)
        return false;
    CiaTitleKeyResolver expected = nullptr;
    return title_key_resolver.compare_exchange_strong(expected, resolver, std::memory_order_release,
                                                      std::memory_order_acquire) ||
           expected == resolver;
}

static std::unique_ptr<IOHandler> OpenPackage(std::unique_ptr<IOHandler> source,
                                               std::optional<u64> child_title) {
    if (!source)
        return {};
    const auto physical = source->GetSize();
    const auto read = [&](u64 offset, auto& buffer) {
        return offset <= physical && buffer.size() <= physical - offset &&
               source->Seek(static_cast<s64>(offset), SEEK_SET) &&
               source->Read(buffer.data(), 1, buffer.size()) == buffer.size();
    };
    const auto package = ReadPackage(physical, read);
    if (!package || package->main.length < 0x200)
        return {};
    if (child_title ? package->title != *child_title || package->encrypted
                    : (package->title >> 32) != 0x00040000)
        return {};
    std::array<u8, 0x200> ncch;
    if (!package->encrypted) {
        if (!read(package->main.offset, ncch) || !ExecutableHeader(ncch, *package) ||
            (child_title && !(ncch[0x18f] & 4)) || // NCCH must also be plaintext.
            !source->Seek(static_cast<s64>(package->main.offset), SEEK_SET))
            return {};
        return std::make_unique<CiaReader>(std::move(source), package->main);
    }
    const auto resolver = title_key_resolver.load(std::memory_order_acquire);
    if (!resolver)
        return {};
    std::vector<u8> ticket(static_cast<std::size_t>(package->ticket.length));
    if (!read(package->ticket.offset, ticket))
        return {};
    auto key = resolver(ticket);
    if (!key)
        return {};
    SCOPE_EXIT({ CryptoPP::SecureWipeBuffer(key->data(), key->size()); });
    try {
        auto result = std::make_unique<EncryptedCiaReader>(std::move(source), *package, *key);
        if (result->Read(ncch.data(), 1, ncch.size()) != ncch.size() ||
            !ExecutableHeader(ncch, *package) || !result->Seek(0, SEEK_SET))
            return {};
        return result;
    } catch (const CryptoPP::Exception&) {
        return {};
    }
}

std::unique_ptr<IOHandler> OpenCiaRom(std::unique_ptr<IOHandler> source) {
    return OpenPackage(std::move(source), std::nullopt);
}

#ifdef __APPLE__
static thread_local const ScopedDlpChildLaunch* child_launch;

static bool PrivateFile(int fd, struct stat& info) {
    return fd >= 0 && fstat(fd, &info) == 0 && S_ISREG(info.st_mode) &&
           info.st_uid == geteuid() && !(info.st_mode & 0077) && info.st_nlink == 1;
}
#endif

ScopedDlpChildLaunch::ScopedDlpChildLaunch(const std::string& path, u64 expected_title)
    : filename(path), title(expected_title) {
#ifdef __APPLE__
    if (child_launch || (title >> 32) != 0x00040001 || filename.empty() ||
        filename.front() != '/' || filename.find('\0') != std::string::npos)
        return;
    const auto slash = filename.rfind('/');
    struct stat parent{};
    if (lstat(filename.substr(0, slash).c_str(), &parent) != 0 || !S_ISDIR(parent.st_mode) ||
        parent.st_uid != geteuid() || (parent.st_mode & 0077))
        return;
    const int fd = open(filename.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0)
        return;
    SCOPE_EXIT({ if (pinned < 0) close(fd); });
    struct stat file{};
    if (!PrivateFile(fd, file))
        return;
    const auto read = [&](u64 pos, auto& bytes) {
        return pread(fd, bytes.data(), bytes.size(), pos) == static_cast<ssize_t>(bytes.size());
    };
    if (!CheckPlainChild(file.st_size, title, read))
        return;
    pinned = fd;
    child_launch = this;
#endif
}

ScopedDlpChildLaunch::~ScopedDlpChildLaunch() {
#ifdef __APPLE__
    if (pinned >= 0) {
        child_launch = nullptr;
        close(pinned);
    }
#endif
}

std::unique_ptr<IOHandler> ScopedDlpChildLaunch::Open(std::unique_ptr<IOHandler> source,
                                                     const std::string& path, int fd) {
#ifdef __APPLE__
    if (child_launch && child_launch->filename == path) {
        struct stat current{}, original{};
        if (!PrivateFile(fd, current) || !PrivateFile(child_launch->pinned, original) ||
            current.st_dev != original.st_dev || current.st_ino != original.st_ino)
            return {};
        return OpenPackage(std::move(source), child_launch->title);
    }
#endif
    return OpenCiaRom(std::move(source));
}
} // namespace FileUtil

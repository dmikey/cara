// Modified for Cara on 2026-11-12; see NOTICE for attribution.
// Copyright 2013 Dolphin Emulator Project / 2014 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <array>
#include <limits>
#include <memory>
#include <sstream>
#include <unordered_map>
#include "common/assert.h"
#include "common/common_funcs.h"
#include "common/common_paths.h"
#include "common/file_util.h"
#include "common/cia_rom.h"
#include "common/zip_rom.h"
#include "common/z3ds_rom.h"
#include "common/sevenzip_rom.h"
#include "common/string_util.h"
#include "common/logging/log.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#include "common/rom_read_ahead.h"
#endif
#endif

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <direct.h>
#include <filesystem>
#include <io.h>
#include <windows.h>
#else
#include <dirent.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <utility>
#include <sys/stat.h>

// This namespace has various generic functions related to files and paths.
// The code still needs a ton of cleanup.
// REMEMBER: strdup considered harmful!
namespace FileUtil {

static std::unique_ptr<IOFactory> s_io_factory;
void RegisterIOFactory(std::unique_ptr<IOFactory> factory) {
    s_io_factory = std::move(factory);
}

bool IsSafPath(const std::string& path) {
    std::string_view prefix{"content://"};
    bool is_saf = true;
    if (path.size() > prefix.size()) {
        for (int i = 0; i < prefix.size(); ++i) {
            if (path[i] != prefix[i]) {
                is_saf = false;
                break;
            }
        }
    } else {
        is_saf = false;
    }
    return is_saf;
}

// Remove any ending forward slashes from directory paths
// Modifies argument.
#ifdef _WIN32
using FileStat = struct _stat64;
static int PlatformStat(const std::string& filename, FileStat* stat_buffer) {
    return _wstat64(Common::UTF8ToUTF16W(filename).c_str(), stat_buffer);
}
#else
using FileStat = struct stat;
static int PlatformStat(const std::string& filename, FileStat* stat_buffer) {
    return stat(filename.c_str(), stat_buffer);
}
#endif

static int GetFileStat(const std::string& filename, FileStat* buf) {
    std::size_t i = filename.length();
    if (i > 1 && filename[i - 1] == DIR_SEP_CHR) {
        while (i > 0 && filename[i - 1] == DIR_SEP_CHR) {
            --i;
        }
#ifdef _WIN32
        // Keep the slash on a drive root.
        if (i == 2 && filename[1] == ':')
            ++i;
#endif
        return PlatformStat(filename.substr(0, i), buf);
    } else {
        return PlatformStat(filename, buf);
    }
}

bool Exists(const std::string& filename) {
    FileStat file_info;
    return (GetFileStat(filename, &file_info) == 0);
}

bool IsDirectory(const std::string& filename) {
    FileStat file_info;
    if (GetFileStat(filename.c_str(), &file_info) != 0) {
        return false;
    }
#ifdef _WIN32
    return (file_info.st_mode & _S_IFMT) == _S_IFDIR;
#else
    return S_ISDIR(file_info.st_mode);
#endif
}

u64 GetSize(const std::string& filename) {
    FileStat file_info;
    if (GetFileStat(filename, &file_info) != 0) {
        LOG_ERROR(Common_Filesystem, "failed {}: No such file", filename);
        return false;
    }
    return file_info.st_size;
}

u64 GetFileModificationTimestamp(const std::string& filename) {
    FileStat file_info;
    if (GetFileStat(filename, &file_info) != 0) {
        LOG_ERROR(Common_Filesystem, "failed {}: No such file", filename);
        return 0;
    }
#if defined(_WIN32)
    return static_cast<u64>(file_info.st_mtime);
#elif defined(__APPLE__)
    return static_cast<u64>(file_info.st_mtimespec.tv_sec);
#else
    return static_cast<u64>(file_info.st_mtim.tv_sec);
#endif
}

bool Delete(const std::string& filename) {
    LOG_TRACE(Common_Filesystem, "file {}", filename);

    // Return true because we care about the file no
    // being there, not the actual delete.
    if (!Exists(filename)) {
        LOG_DEBUG(Common_Filesystem, "{} does not exist", filename);
        return true;
    }

    // We can't delete a directory
    if (IsDirectory(filename)) {
        LOG_ERROR(Common_Filesystem, "Failed: {} is a directory", filename);
        return false;
    }

#ifdef _WIN32
    const int result = _wunlink(Common::UTF8ToUTF16W(filename).c_str());
#else
    const int result = unlink(filename.c_str());
#endif
    if (result == -1) {
        LOG_ERROR(Common_Filesystem, "unlink failed on {}: {}", filename, GetLastErrorMsg());
        return false;
    }

    return true;
}

bool CreateDir(const std::string& path) {
    LOG_TRACE(Common_Filesystem, "directory {}", path);
#ifdef _WIN32
    const int result = _wmkdir(Common::UTF8ToUTF16W(path).c_str());
#else
    const int result = mkdir(path.c_str(), 0755);
#endif
    if (result == 0)
        return true;

    int err = errno;

    if (err == EEXIST) {
        LOG_DEBUG(Common_Filesystem, "mkdir failed on {}: already exists", path);
        return true;
    }

    LOG_ERROR(Common_Filesystem, "mkdir failed on {}: {}", path, strerror(err));
    return false;
}

bool CreateFullPath(const std::string& fullPath) {
    int panicCounter = 100;
    LOG_TRACE(Common_Filesystem, "path {}", fullPath);

    if (FileUtil::Exists(fullPath)) {
        LOG_DEBUG(Common_Filesystem, "path exists {}", fullPath);
        return true;
    }

    std::size_t position = 0;
    while (true) {
        // Find next sub path
        position = fullPath.find(DIR_SEP_CHR, position);

        // we're done, yay!
        if (position == fullPath.npos)
            return true;

        // Include the '/' so the first call is CreateDir("/") rather than CreateDir("")
        std::string const subPath(fullPath.substr(0, position + 1));
        if (!FileUtil::IsDirectory(subPath) && !FileUtil::CreateDir(subPath)) {
            LOG_ERROR(Common, "CreateFullPath: directory creation failed");
            return false;
        }

        // A safety check
        panicCounter--;
        if (panicCounter <= 0) {
            LOG_ERROR(Common, "CreateFullPath: directory structure is too deep");
            return false;
        }
        position++;
    }
}

bool DeleteDir(const std::string& filename) {
    LOG_TRACE(Common_Filesystem, "directory {}", filename);

    // check if a directory
    if (!FileUtil::IsDirectory(filename)) {
        LOG_ERROR(Common_Filesystem, "Not a directory {}", filename);
        return false;
    }

#ifdef _WIN32
    const int result = _wrmdir(Common::UTF8ToUTF16W(filename).c_str());
#else
    const int result = rmdir(filename.c_str());
#endif
    if (result == 0)
        return true;

    LOG_ERROR(Common_Filesystem, "failed {}: {}", filename, GetLastErrorMsg());

    return false;
}

bool Rename(const std::string& srcFilename, const std::string& destFilename) {
    LOG_TRACE(Common_Filesystem, "{} --> {}", srcFilename, destFilename);
#ifdef _WIN32
    if (MoveFileExW(Common::UTF8ToUTF16W(srcFilename).c_str(),
                    Common::UTF8ToUTF16W(destFilename).c_str(), MOVEFILE_REPLACE_EXISTING))
#else
    if (rename(srcFilename.c_str(), destFilename.c_str()) == 0)
#endif
        return true;
    LOG_ERROR(Common_Filesystem, "failed {} --> {}: {}", srcFilename, destFilename,
              GetLastErrorMsg());
    return false;
}

static FILE* OpenNativeFile(const std::string& path, const char* mode) {
#ifdef _WIN32
    return _wfopen(Common::UTF8ToUTF16W(path).c_str(), Common::UTF8ToUTF16W(mode).c_str());
#else
    return std::fopen(path.c_str(), mode);
#endif
}

bool Copy(const std::string& srcFilename, const std::string& destFilename) {
    LOG_TRACE(Common_Filesystem, "{} --> {}", srcFilename, destFilename);
    using CFilePointer = std::unique_ptr<FILE, decltype(&std::fclose)>;

    // Open input file
    CFilePointer input{OpenNativeFile(srcFilename, "rb"), std::fclose};
    if (!input) {
        LOG_ERROR(Common_Filesystem, "opening input failed {} --> {}: {}", srcFilename,
                  destFilename, GetLastErrorMsg());
        return false;
    }

    // open output file
    CFilePointer output{OpenNativeFile(destFilename, "wb"), std::fclose};
    if (!output) {
        LOG_ERROR(Common_Filesystem, "opening output failed {} --> {}: {}", srcFilename,
                  destFilename, GetLastErrorMsg());
        return false;
    }

    // copy loop
    std::array<char, 1024> buffer;
    while (!feof(input.get())) {
        // read input
        std::size_t rnum = fread(buffer.data(), sizeof(char), buffer.size(), input.get());
        if (rnum != buffer.size()) {
            if (ferror(input.get()) != 0) {
                LOG_ERROR(Common_Filesystem, "failed reading from source, {} --> {}: {}",
                          srcFilename, destFilename, GetLastErrorMsg());
                return false;
            }
        }

        // write output
        std::size_t wnum = fwrite(buffer.data(), sizeof(char), rnum, output.get());
        if (wnum != rnum) {
            LOG_ERROR(Common_Filesystem, "failed writing to output, {} --> {}: {}", srcFilename,
                      destFilename, GetLastErrorMsg());
            return false;
        }
    }

    return true;
}

bool CreateEmptyFile(const std::string& filename) {
    LOG_TRACE(Common_Filesystem, "{}", filename);

    if (!FileUtil::IOFile(filename, "wb").IsOpen()) {
        LOG_ERROR(Common_Filesystem, "failed {}: {}", filename, GetLastErrorMsg());
        return false;
    }

    return true;
}

bool ForeachDirectoryEntry(u64* num_entries_out, const std::string& directory,
                           const DirectoryEntryCallable& callback) {
    LOG_TRACE(Common_Filesystem, "directory {}", directory);

    // How many files + directories we found
    u64 found_entries = 0;

#ifdef _WIN32
    std::error_code error;
    for (std::filesystem::directory_iterator it(Common::UTF8ToUTF16W(directory), error), end;
         !error && it != end; it.increment(error)) {
        u64 entries = 0;
        if (!callback(&entries, directory, Common::UTF16ToUTF8(it->path().filename().wstring())))
            return false;
        found_entries += entries;
    }
    if (error)
        return false;
#else
    bool callback_error = false;
    DIR* dirp = opendir(directory.c_str());
    if (!dirp)
        return false;
    while (struct dirent* result = readdir(dirp)) {
        const std::string virtual_name(result->d_name);
        if (virtual_name == "." || virtual_name == "..")
            continue;
        u64 entries = 0;
        if (!callback(&entries, directory, virtual_name)) {
            callback_error = true;
            break;
        }
        found_entries += entries;
    }
    closedir(dirp);
    if (callback_error)
        return false;
#endif

    // num_entries_out is allowed to be specified nullptr, in which case we shouldn't try to set it
    if (num_entries_out != nullptr)
        *num_entries_out = found_entries;
    return true;
}

u64 ScanDirectoryTree(const std::string& directory, FSTEntry& parent_entry,
                      unsigned int recursion) {
    const auto callback = [recursion, &parent_entry](u64* num_entries_out,
                                                     const std::string& directory,
                                                     const std::string& virtual_name) -> bool {
        FSTEntry entry;
        entry.virtualName = virtual_name;
        entry.physicalName = directory + DIR_SEP + virtual_name;

        if (IsDirectory(entry.physicalName)) {
            entry.isDirectory = true;
            // is a directory, lets go inside if we didn't recurse to often
            if (recursion > 0) {
                entry.size = ScanDirectoryTree(entry.physicalName, entry, recursion - 1);
                *num_entries_out += entry.size;
            } else {
                entry.size = 0;
            }
        } else { // is a file
            entry.isDirectory = false;
            entry.size = GetSize(entry.physicalName);
        }
        (*num_entries_out)++;

        // Push into the tree
        parent_entry.children.push_back(std::move(entry));
        return true;
    };

    u64 num_entries;
    return ForeachDirectoryEntry(&num_entries, directory, callback) ? num_entries : 0;
}

void GetAllFilesFromNestedEntries(FSTEntry& directory, std::vector<FSTEntry>& output) {
    std::vector<FSTEntry> files;
    for (auto& entry : directory.children) {
        if (entry.isDirectory) {
            GetAllFilesFromNestedEntries(entry, output);
        } else {
            output.push_back(entry);
        }
    }
}

bool DeleteDirRecursively(const std::string& directory, unsigned int recursion) {
    const auto callback = [recursion](u64* num_entries_out, const std::string& directory,
                                      const std::string& virtual_name) -> bool {
        std::string new_path = directory + DIR_SEP_CHR + virtual_name;

        if (IsDirectory(new_path)) {
            if (recursion == 0)
                return false;
            return DeleteDirRecursively(new_path, recursion - 1);
        }
        return Delete(new_path);
    };

    if (!ForeachDirectoryEntry(nullptr, directory, callback))
        return false;

    // Delete the outermost directory
    FileUtil::DeleteDir(directory);
    return true;
}

void CopyDir(const std::string& source_path, const std::string& dest_path) {
    if (source_path == dest_path)
        return;
    if (!FileUtil::Exists(source_path))
        return;
    if (!FileUtil::Exists(dest_path))
        FileUtil::CreateFullPath(dest_path);

    ForeachDirectoryEntry(nullptr, source_path, [&](u64*, const auto&, const std::string& name) {
        auto source = source_path + name;
        auto dest = dest_path + name;
        if (IsDirectory(source)) {
            source += '/';
            dest += '/';
            if (!FileUtil::Exists(dest))
                FileUtil::CreateFullPath(dest);
            CopyDir(source, dest);
        } else if (!FileUtil::Exists(dest)) {
            FileUtil::Copy(source, dest);
        }
        return true;
    });
}

namespace {
std::unordered_map<UserPath, std::string> g_paths;
}

void SetUserPath(const std::string& path) {
    std::string& user_path = g_paths[UserPath::UserDir];

    if (!path.empty() && CreateFullPath(path)) {
        LOG_INFO(Common_Filesystem, "Using {} as the user directory", path);
        user_path = path;
        g_paths.emplace(UserPath::ConfigDir, user_path + CONFIG_DIR DIR_SEP);
        g_paths.emplace(UserPath::CacheDir, user_path + CACHE_DIR DIR_SEP);
    } else {
#ifdef ANDROID
        if (FileUtil::Exists(ROOT_DIR DIR_SEP SDCARD_DIR)) {
            user_path = ROOT_DIR DIR_SEP SDCARD_DIR DIR_SEP EMU_DATA_DIR DIR_SEP;
#ifndef USER_DIR
            // Keep existing upstream user data reachable when no Cara directory exists yet.
            constexpr const char* legacy_user_path =
                ROOT_DIR DIR_SEP SDCARD_DIR DIR_SEP "citra-emu" DIR_SEP;
            if (!FileUtil::Exists(user_path) && FileUtil::IsDirectory(legacy_user_path)) {
                user_path = legacy_user_path;
            }
#endif
            g_paths.emplace(UserPath::ConfigDir, user_path + CONFIG_DIR DIR_SEP);
            g_paths.emplace(UserPath::CacheDir, user_path + CACHE_DIR DIR_SEP);
        }
#else
        user_path = ROOT_DIR DIR_SEP USERDATA_DIR DIR_SEP;
        CreateFullPath(user_path);
        g_paths.emplace(UserPath::ConfigDir, user_path + CONFIG_DIR DIR_SEP);
        g_paths.emplace(UserPath::CacheDir, user_path + CACHE_DIR DIR_SEP);
#endif
    }
    g_paths.emplace(UserPath::SDMCDir, user_path + SDMC_DIR DIR_SEP);
    g_paths.emplace(UserPath::NANDDir, user_path + NAND_DIR DIR_SEP);
    g_paths.emplace(UserPath::SysDataDir, user_path + SYSDATA_DIR DIR_SEP);
    // TODO: Put the logs in a better location for each OS
    g_paths.emplace(UserPath::LogDir, user_path + LOG_DIR DIR_SEP);
    g_paths.emplace(UserPath::CheatsDir, user_path + CHEATS_DIR DIR_SEP);
    g_paths.emplace(UserPath::DLLDir, user_path + DLL_DIR DIR_SEP);
    g_paths.emplace(UserPath::ShaderDir, user_path + SHADER_DIR DIR_SEP);
    g_paths.emplace(UserPath::DumpDir, user_path + DUMP_DIR DIR_SEP);
    g_paths.emplace(UserPath::LoadDir, user_path + LOAD_DIR DIR_SEP);
    g_paths.emplace(UserPath::StatesDir, user_path + STATES_DIR DIR_SEP);
}

std::string g_currentRomPath{};

void SetCurrentRomPath(const std::string& path) {
    g_currentRomPath = path;
}

bool StringReplace(std::string& haystack, const std::string& a, const std::string& b, bool swap) {
    const auto& needle = swap ? b : a;
    const auto& replacement = swap ? a : b;
    if (needle.empty()) {
        return false;
    }
    auto index = haystack.find(needle, 0);
    if (index == std::string::npos) {
        return false;
    }
    haystack.replace(index, needle.size(), replacement);
    return true;
}

std::string SerializePath(const std::string& input, bool is_saving) {
    auto result = input;
    StringReplace(result, "%CARA_ROM_FILE%", g_currentRomPath, is_saving);
    StringReplace(result, "%CARA_USER_DIR%", GetUserPath(UserPath::UserDir), is_saving);
    return result;
}

const std::string& GetUserPath(UserPath path) {
    // Set up all paths and files on the first run
    if (g_paths.empty())
        SetUserPath("");
    return g_paths[path];
}
std::size_t WriteStringToFile(bool text_file, const std::string& filename, std::string_view str) {
    return IOFile(filename, text_file ? "w" : "wb").WriteString(str);
}

std::size_t ReadFileToString(bool text_file, const std::string& filename, std::string& str) {
    IOFile file(filename, text_file ? "r" : "rb");

    if (!file.IsOpen())
        return 0;

    str.resize(static_cast<u32>(file.GetSize()));
    return file.ReadArray(&str[0], str.size());
}

void SplitFilename83(const std::string& filename, std::array<char, 9>& short_name,
                     std::array<char, 4>& extension) {
    const std::string forbidden_characters = ".\"/\\[]:;=, ";

    // On a FAT32 partition, 8.3 names are stored as a 11 bytes array, filled with spaces.
    short_name = {{' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', '\0'}};
    extension = {{' ', ' ', ' ', '\0'}};

    std::string::size_type point = filename.rfind('.');
    if (point == filename.size() - 1)
        point = filename.rfind('.', point);

    // Get short name.
    int j = 0;
    for (char letter : filename.substr(0, point)) {
        if (forbidden_characters.find(letter, 0) != std::string::npos)
            continue;
        if (j == 8) {
            // TODO(Link Mauve): also do that for filenames containing a space.
            // TODO(Link Mauve): handle multiple files having the same short name.
            short_name[6] = '~';
            short_name[7] = '1';
            break;
        }
        short_name[j++] = toupper(letter);
    }

    // Get extension.
    if (point != std::string::npos) {
        j = 0;
        for (char letter : filename.substr(point + 1, 3))
            extension[j++] = toupper(letter);
    }
}

std::vector<std::string> SplitPathComponents(std::string_view filename) {
    std::string copy(filename);
    std::replace(copy.begin(), copy.end(), '\\', '/');
    std::vector<std::string> out;

    std::stringstream stream(copy);
    std::string item;
    while (std::getline(stream, item, '/')) {
        out.push_back(std::move(item));
    }

    return out;
}

std::string_view GetParentPath(std::string_view path) {
    const auto name_bck_index = path.rfind('\\');
    const auto name_fwd_index = path.rfind('/');
    std::size_t name_index;

    if (name_bck_index == std::string_view::npos || name_fwd_index == std::string_view::npos) {
        name_index = std::min(name_bck_index, name_fwd_index);
    } else {
        name_index = std::max(name_bck_index, name_fwd_index);
    }

    return path.substr(0, name_index);
}

std::string_view GetFilename(std::string_view path) {
    const auto name_index = path.find_last_of("\\/");

    if (name_index == std::string_view::npos) {
        return {};
    }

    return path.substr(name_index + 1);
}

namespace {
class NativeIOHandler final : public IOHandler {
public:
#if defined(__APPLE__) && TARGET_OS_OSX
    std::unique_ptr<RomReadAhead> ahead;
    void EnableReadAhead() {
        if (!ahead)
            ahead = RomReadAhead::Start(fileno(file), GetUserPath(UserPath::CacheDir));
    }
#endif
    explicit NativeIOHandler(std::FILE* handle) : file(handle) {}
    ~NativeIOHandler() override { std::fclose(file); }
    std::size_t Read(void* p, std::size_t size, std::size_t count) override {
#if defined(__APPLE__) && TARGET_OS_OSX
        if (ahead)
            return ahead->Read(file, p, size, count);
#endif
        return std::fread(p, size, count, file);
    }
    std::size_t Write(const void* p, std::size_t size, std::size_t count) override {
        return std::fwrite(p, size, count, file);
    }
#ifdef _WIN32
    bool Seek(s64 offset, int whence) override { return _fseeki64(file, offset, whence) == 0; }
    u64 Tell() override { const auto offset = _ftelli64(file); return offset < 0 ? 0 : offset; }
    u64 GetSize() override {
        FileStat info{};
        return _fstat64(_fileno(file), &info) == 0 ? info.st_size : 0;
    }
    bool Resize(u64 size) override {
        return size <= static_cast<u64>(std::numeric_limits<s64>::max()) &&
               _chsize_s(_fileno(file), static_cast<s64>(size)) == 0;
    }
#else
    bool Seek(s64 offset, int whence) override {
#if defined(__APPLE__) && TARGET_OS_OSX
        if (ahead)
            return ahead->Seek(file, offset, whence);
#endif
        return fseeko(file, offset, whence) == 0;
    }
    u64 Tell() override { const auto offset = ftello(file); return offset < 0 ? 0 : offset; }
    u64 GetSize() override {
        struct stat info{};
        return fstat(fileno(file), &info) == 0 ? info.st_size : 0;
    }
    bool Resize(u64 size) override {
        return size <= static_cast<u64>(std::numeric_limits<off_t>::max()) &&
               ftruncate(fileno(file), static_cast<off_t>(size)) == 0;
    }
#endif
    bool Flush() override { return std::fflush(file) == 0; }
private:
    std::FILE* file;
};
}

void IOFile::EnableRomReadAhead() {
#if defined(__APPLE__) && TARGET_OS_OSX
    const auto* flag = std::getenv("CARA_ROM_READ_AHEAD");
    if (state_mode == "rb" && (!flag || std::strcmp(flag, "0") != 0)) {
        if (auto* native = dynamic_cast<NativeIOHandler*>(m_file.get()))
            native->EnableReadAhead();
    }
#endif
}

IOFile::IOFile(const std::string& filename, const char openmode[]) {
    Open(filename, openmode);
}

IOFile::~IOFile() {
    Close();
}

IOFile::IOFile(IOFile&& other) noexcept {
    std::swap(m_file, other.m_file);
    std::swap(m_good, other.m_good);
    std::swap(m_open_error, other.m_open_error);
    std::swap(state_filename, other.state_filename);
    std::swap(state_mode, other.state_mode);
}

// Keep the compressed source kind in the existing serialized mode field so old
// native I/O save states continue to reopen with their original modes.
static constexpr const char* SevenZipRomMode = "rb:7z";
static constexpr const char* CiaRomMode = "rb:cxi";
static constexpr const char* Z3dsRomMode = "rb:z3ds";
static constexpr const char* ZipRomMode = "rb:zip";

bool IOFile::OpenRom(const std::string& filename) {
    if (filename.size() >= 3 && Common::ToLower(filename.substr(filename.size() - 3)) == ".7z")
        return Open(filename, SevenZipRomMode);
    if (filename.size() >= 4 && Common::ToLower(filename.substr(filename.size() - 4)) == ".cia")
        return Open(filename, CiaRomMode);
    if (filename.size() >= 5) {
        const auto suffix = Common::ToLower(filename.substr(filename.size() - 5));
        if (suffix == ".z3ds" || suffix == ".zcci")
            return Open(filename, Z3dsRomMode);
    }
    return Open(filename, IsZipRomPath(filename) ? ZipRomMode : "rb");
}

bool IOFile::Open(const std::string& filename, const char openmode[]) {
    state_filename = filename;
    state_mode = openmode;
    const bool zip_rom = state_mode == ZipRomMode;
    const bool z3ds_rom = state_mode == Z3dsRomMode;
    const bool seven_zip = state_mode == SevenZipRomMode;
    const bool cia_rom = state_mode == CiaRomMode;
    const char* native_mode = seven_zip || cia_rom || zip_rom || z3ds_rom ? "rb" : openmode;
    std::unique_ptr<IOHandler> source;
    if (!zip_rom && !seven_zip && !s_io_factory)
        m_file.reset();
    errno = 0;
    int cia_fd = -1;
    if (s_io_factory) {
        source = s_io_factory->Open(filename, native_mode);
    } else if (auto* handle = OpenNativeFile(filename, native_mode)) {
        source = std::make_unique<NativeIOHandler>(handle);
#ifdef __APPLE__
        if (cia_rom)
            cia_fd = fileno(handle);
#endif
    }
    const int open_error = source ? 0 : errno;
    // Keep the previous handle alive until we open the successor. It can
    // already own the shared ZIP index when a loader reopens the same path.
    if (seven_zip && source)
        source = OpenSevenZipRom(filename, std::move(source));
    if (cia_rom && source)
        source = ScopedDlpChildLaunch::Open(std::move(source), filename, cia_fd);
    if (z3ds_rom && source)
        source = OpenZ3dsRom(std::move(source));
    if (zip_rom && source)
        source = OpenIndexedZipRom(filename, std::move(source));
    m_file = std::move(source);
    m_good = m_file != nullptr;
    m_open_error = m_good ? 0 : open_error;
    return m_good;
}

void IOFile::ReadAllLines(std::vector<std::string>& lines) {
    if (!IsGood()) {
        return;
    }

    std::size_t total = GetSize();
    std::vector<char> content(total);
    std::size_t length = ReadArray(content.data(), total);
    if (length != total) {
        return;
    }

    std::size_t idx = 0;
    for (std::size_t j = 0; j < total; ++j) {
        if (content[j] == '\n') {
            lines.emplace_back(content.data() + idx, j - idx);
            idx = j + 1;
        }
    }
    if (idx < total) {
        lines.emplace_back(content.data() + idx, total - idx);
    }
}

} // namespace FileUtil

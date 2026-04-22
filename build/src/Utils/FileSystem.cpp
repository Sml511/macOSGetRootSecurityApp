#include "FileSystem.hpp"
#include "Logger.hpp"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <sys/stat.h>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <dirent.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <fnmatch.h>
#include <ctime>

bool FileSystem::ensureDirectory(const std::string& path) {
    try {
        if (path.empty()) return false;
        
        std::error_code ec;
        bool created = std::filesystem::create_directories(path, ec);
        
        if (ec) {
            LOG_ERROR("Failed to create directory {}: {}", path, ec.message());
            return false;
        }
        
        LOG_DEBUG("Directory ensured: {}", path);
        return true;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in ensureDirectory for {}: {}", path, e.what());
        return false;
    }
}

bool FileSystem::createDirectories(const std::string& path) {
    return ensureDirectory(path);
}

bool FileSystem::removeDirectory(const std::string& path, bool recursive) {
    try {
        if (!std::filesystem::exists(path)) {
            LOG_WARN("Directory does not exist: {}", path);
            return true;
        }
        
        std::error_code ec;
        if (recursive) {
            std::filesystem::remove_all(path, ec);
        } else {
            std::filesystem::remove(path, ec);
        }
        
        if (ec) {
            LOG_ERROR("Failed to remove directory {}: {}", path, ec.message());
            return false;
        }
        
        LOG_DEBUG("Directory removed: {}", path);
        return true;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in removeDirectory for {}: {}", path, e.what());
        return false;
    }
}

bool FileSystem::fileExists(const std::string& path) {
    try {
        return std::filesystem::exists(path);
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in fileExists for {}: {}", path, e.what());
        return false;
    }
}

size_t FileSystem::getFileSize(const std::string& path) {
    try {
        if (!std::filesystem::exists(path)) {
            LOG_WARN("File does not exist: {}", path);
            return 0;
        }
        
        std::error_code ec;
        auto size = std::filesystem::file_size(path, ec);
        
        if (ec) {
            LOG_ERROR("Failed to get file size for {}: {}", path, ec.message());
            return 0;
        }
        
        return static_cast<size_t>(size);
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getFileSize for {}: {}", path, e.what());
        return 0;
    }
}

std::string FileSystem::readFile(const std::string& path) {
    try {
        if (!fileExists(path)) {
            LOG_WARN("File does not exist: {}", path);
            return "";
        }
        
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open()) {
            LOG_ERROR("Failed to open file for reading: {}", path);
            return "";
        }
        
        std::stringstream buffer;
        buffer << file.rdbuf();
        
        LOG_DEBUG("File read: {} ({} bytes)", path, buffer.str().size());
        return buffer.str();
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in readFile for {}: {}", path, e.what());
        return "";
    }
}

bool FileSystem::writeFile(const std::string& path, const std::string& content) {
    try {
        // 确保目录存在
        std::string dir = getParentDirectory(path);
        if (!dir.empty() && !ensureDirectory(dir)) {
            LOG_ERROR("Failed to create parent directory for: {}", path);
            return false;
        }
        
        std::ofstream file(path, std::ios::binary);
        if (!file.is_open()) {
            LOG_ERROR("Failed to open file for writing: {}", path);
            return false;
        }
        
        file << content;
        file.close();
        
        LOG_DEBUG("File written: {} ({} bytes)", path, content.size());
        return true;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in writeFile for {}: {}", path, e.what());
        return false;
    }
}

bool FileSystem::appendToFile(const std::string& path, const std::string& content) {
    try {
        // 确保目录存在
        std::string dir = getParentDirectory(path);
        if (!dir.empty() && !ensureDirectory(dir)) {
            LOG_ERROR("Failed to create parent directory for: {}", path);
            return false;
        }
        
        std::ofstream file(path, std::ios::binary | std::ios::app);
        if (!file.is_open()) {
            LOG_ERROR("Failed to open file for appending: {}", path);
            return false;
        }
        
        file << content;
        file.close();
        
        LOG_DEBUG("Content appended to: {} ({} bytes)", path, content.size());
        return true;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in appendToFile for {}: {}", path, e.what());
        return false;
    }
}

bool FileSystem::deleteFile(const std::string& path) {
    try {
        if (!std::filesystem::exists(path)) {
            LOG_WARN("File does not exist: {}", path);
            return true;
        }
        
        std::error_code ec;
        bool removed = std::filesystem::remove(path, ec);
        
        if (ec) {
            LOG_ERROR("Failed to delete file {}: {}", path, ec.message());
            return false;
        }
        
        LOG_DEBUG("File deleted: {}", path);
        return removed;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in deleteFile for {}: {}", path, e.what());
        return false;
    }
}

std::vector<std::string> FileSystem::listFiles(const std::string& path, 
                                               const std::string& pattern) {
    std::vector<std::string> files;
    
    try {
        if (!std::filesystem::exists(path)) {
            LOG_WARN("Directory does not exist: {}", path);
            return files;
        }
        
        for (const auto& entry : std::filesystem::directory_iterator(path)) {
            if (entry.is_regular_file()) {
                std::string filename = entry.path().filename().string();
                
                if (pattern == "*" || pattern.empty()) {
                    files.push_back(entry.path().string());
                } else if (fnmatch(pattern.c_str(), filename.c_str(), 0) == 0) {
                    files.push_back(entry.path().string());
                }
            }
        }
        
        LOG_DEBUG("Listed {} files from: {}", files.size(), path);
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in listFiles for {}: {}", path, e.what());
    }
    
    return files;
}

std::vector<std::string> FileSystem::listDirectories(const std::string& path) {
    std::vector<std::string> directories;
    
    try {
        if (!std::filesystem::exists(path)) {
            LOG_WARN("Directory does not exist: {}", path);
            return directories;
        }
        
        for (const auto& entry : std::filesystem::directory_iterator(path)) {
            if (entry.is_directory()) {
                directories.push_back(entry.path().string());
            }
        }
        
        LOG_DEBUG("Listed {} directories from: {}", directories.size(), path);
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in listDirectories for {}: {}", path, e.what());
    }
    
    return directories;
}

std::string FileSystem::getAbsolutePath(const std::string& path) {
    try {
        std::error_code ec;
        auto absolutePath = std::filesystem::absolute(path, ec);
        
        if (ec) {
            LOG_ERROR("Failed to get absolute path for {}: {}", path, ec.message());
            return "";
        }
        
        return absolutePath.string();
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getAbsolutePath for {}: {}", path, e.what());
        return "";
    }
}

std::string FileSystem::getParentDirectory(const std::string& path) {
    try {
        std::filesystem::path fsPath(path);
        if (fsPath.has_parent_path()) {
            return fsPath.parent_path().string();
        }
        return "";
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getParentDirectory for {}: {}", path, e.what());
        return "";
    }
}

std::string FileSystem::getFileName(const std::string& path) {
    try {
        std::filesystem::path fsPath(path);
        return fsPath.filename().string();
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getFileName for {}: {}", path, e.what());
        return "";
    }
}

std::string FileSystem::getFileExtension(const std::string& path) {
    try {
        std::filesystem::path fsPath(path);
        return fsPath.extension().string();
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getFileExtension for {}: {}", path, e.what());
        return "";
    }
}

std::string FileSystem::joinPaths(const std::string& path1, 
                                 const std::string& path2) {
    try {
        std::filesystem::path fsPath1(path1);
        std::filesystem::path fsPath2(path2);
        return (fsPath1 / fsPath2).string();
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in joinPaths for {} and {}: {}", 
                 path1, path2, e.what());
        return "";
    }
}

FileSystem::DiskSpaceInfo FileSystem::getDiskSpace(const std::string& path) {
    DiskSpaceInfo info;
    
    try {
        struct statvfs stat;
        if (statvfs(path.c_str(), &stat) == 0) {
            info.totalBytes = stat.f_blocks * stat.f_frsize;
            info.freeBytes = stat.f_bfree * stat.f_frsize;
            info.availableBytes = stat.f_bavail * stat.f_frsize;
            info.usedBytes = info.totalBytes - info.freeBytes;
            
            if (info.totalBytes > 0) {
                info.usedPercentage = (static_cast<double>(info.usedBytes) / 
                                      info.totalBytes) * 100.0;
            }
        } else {
            LOG_ERROR("Failed to get disk space for {}: {}", path, strerror(errno));
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getDiskSpace for {}: {}", path, e.what());
    }
    
    return info;
}

nlohmann::json FileSystem::getDiskUsage(const std::string& path) {
    DiskSpaceInfo info = getDiskSpace(path);
    
    nlohmann::json result = {
        {"path", path},
        {"total_bytes", info.totalBytes},
        {"free_bytes", info.freeBytes},
        {"available_bytes", info.availableBytes},
        {"used_bytes", info.usedBytes},
        {"used_percentage", info.usedPercentage}
    };
    
    // 添加可读格式
    auto formatBytes = [](uint64_t bytes) -> std::string {
        const char* units[] = {"B", "KB", "MB", "GB", "TB"};
        int unitIndex = 0;
        double size = static_cast<double>(bytes);
        
        while (size >= 1024.0 && unitIndex < 4) {
            size /= 1024.0;
            unitIndex++;
        }
        
        std::stringstream ss;
        ss << std::fixed << std::setprecision(2) << size << " " << units[unitIndex];
        return ss.str();
    };
    
    result["total_human"] = formatBytes(info.totalBytes);
    result["free_human"] = formatBytes(info.freeBytes);
    result["available_human"] = formatBytes(info.availableBytes);
    result["used_human"] = formatBytes(info.usedBytes);
    
    return result;
}

std::string FileSystem::getHostname() {
    try {
        char hostname[256];
        if (gethostname(hostname, sizeof(hostname)) == 0) {
            return std::string(hostname);
        }
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getHostname: {}", e.what());
    }
    return "unknown";
}

std::string FileSystem::getOSVersion() {
    try {
        std::array<char, 256> buffer;
        std::string result;
        
        FILE* pipe = popen("sw_vers -productVersion 2>/dev/null", "r");
        if (pipe) {
            while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
                result += buffer.data();
            }
            pclose(pipe);
            
            // 移除换行符
            if (!result.empty() && result.back() == '\n') {
                result.pop_back();
            }
            return result;
        }
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getOSVersion: {}", e.what());
    }
    return "unknown";
}

std::string FileSystem::getCurrentUser() {
    try {
        struct passwd* pw = getpwuid(getuid());
        if (pw) {
            return std::string(pw->pw_name);
        }
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getCurrentUser: {}", e.what());
    }
    return "unknown";
}

std::string FileSystem::getHomeDirectory() {
    try {
        const char* home = getenv("HOME");
        if (home) {
            return std::string(home);
        }
        
        struct passwd* pw = getpwuid(getuid());
        if (pw) {
            return std::string(pw->pw_dir);
        }
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getHomeDirectory: {}", e.what());
    }
    return "";
}

bool FileSystem::hasReadPermission(const std::string& path) {
    return access(path.c_str(), R_OK) == 0;
}

bool FileSystem::hasWritePermission(const std::string& path) {
    return access(path.c_str(), W_OK) == 0;
}

bool FileSystem::hasExecutePermission(const std::string& path) {
    return access(path.c_str(), X_OK) == 0;
}

FileSystem::FileInfo FileSystem::getFileInfo(const std::string& path) {
    FileInfo info;
    info.path = path;
    info.name = getFileName(path);
    info.extension = getFileExtension(path);
    
    try {
        if (!std::filesystem::exists(path)) {
            LOG_WARN("File does not exist: {}", path);
            return info;
        }
        
        std::error_code ec;
        auto status = std::filesystem::status(path, ec);
        
        if (ec) {
            LOG_ERROR("Failed to get file status for {}: {}", path, ec.message());
            return info;
        }
        
        info.isDirectory = std::filesystem::is_directory(status);
        info.isRegularFile = std::filesystem::is_regular_file(status);
        info.isSymlink = std::filesystem::is_symlink(status);
        
        // 获取文件大小
        if (info.isRegularFile) {
            info.size = getFileSize(path);
        }
        
        // 获取时间信息
        auto ftime = std::filesystem::last_write_time(path);
        auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            ftime - std::filesystem::file_time_type::clock::now() + 
            std::chrono::system_clock::now());
        info.lastModified = std::chrono::system_clock::to_time_t(sctp);
        
        // 获取权限
        info.permissions = std::filesystem::is_symlink(path) ? "l" : 
                          (info.isDirectory ? "d" : "-");
        
        auto perms = status.permissions();
        info.permissions += (perms & std::filesystem::perms::owner_read) ? "r" : "-";
        info.permissions += (perms & std::filesystem::perms::owner_write) ? "w" : "-";
        info.permissions += (perms & std::filesystem::perms::owner_exec) ? "x" : "-";
        info.permissions += (perms & std::filesystem::perms::group_read) ? "r" : "-";
        info.permissions += (perms & std::filesystem::perms::group_write) ? "w" : "-";
        info.permissions += (perms & std::filesystem::perms::group_exec) ? "x" : "-";
        info.permissions += (perms & std::filesystem::perms::others_read) ? "r" : "-";
        info.permissions += (perms & std::filesystem::perms::others_write) ? "w" : "-";
        info.permissions += (perms & std::filesystem::perms::others_exec) ? "x" : "-";
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in getFileInfo for {}: {}", path, e.what());
    }
    
    return info;
}

nlohmann::json FileSystem::getFileInfoJSON(const std::string& path) {
    FileInfo info = getFileInfo(path);
    
    nlohmann::json result = {
        {"path", info.path},
        {"name", info.name},
        {"extension", info.extension},
        {"size", info.size},
        {"last_modified", info.lastModified},
        {"is_directory", info.isDirectory},
        {"is_regular_file", info.isRegularFile},
        {"is_symlink", info.isSymlink},
        {"permissions", info.permissions},
        {"readable", hasReadPermission(path)},
        {"writable", hasWritePermission(path)},
        {"executable", hasExecutePermission(path)}
    };
    
    // 添加可读格式
    auto formatBytes = [](size_t bytes) -> std::string {
        const char* units[] = {"B", "KB", "MB", "GB", "TB"};
        int unitIndex = 0;
        double size = static_cast<double>(bytes);
        
        while (size >= 1024.0 && unitIndex < 4) {
            size /= 1024.0;
            unitIndex++;
        }
        
        std::stringstream ss;
        ss << std::fixed << std::setprecision(2) << size << " " << units[unitIndex];
        return ss.str();
    };
    
    result["size_human"] = formatBytes(info.size);
    
    // 格式化时间
    if (info.lastModified > 0) {
        char timeStr[64];
        std::strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", 
                      std::localtime(&info.lastModified));
        result["last_modified_human"] = std::string(timeStr);
    }
    
    return result;
}

std::vector<std::string> FileSystem::findFiles(const std::string& rootPath,
                                              const std::string& pattern,
                                              bool recursive) {
    std::vector<std::string> foundFiles;
    
    try {
        if (!std::filesystem::exists(rootPath)) {
            LOG_WARN("Root path does not exist: {}", rootPath);
            return foundFiles;
        }
        
        if (recursive) {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(rootPath)) {
                if (entry.is_regular_file()) {
                    std::string filename = entry.path().filename().string();
                    
                    if (pattern == "*" || pattern.empty() || 
                        fnmatch(pattern.c_str(), filename.c_str(), 0) == 0) {
                        foundFiles.push_back(entry.path().string());
                    }
                }
            }
        } else {
            for (const auto& entry : std::filesystem::directory_iterator(rootPath)) {
                if (entry.is_regular_file()) {
                    std::string filename = entry.path().filename().string();
                    
                    if (pattern == "*" || pattern.empty() || 
                        fnmatch(pattern.c_str(), filename.c_str(), 0) == 0) {
                        foundFiles.push_back(entry.path().string());
                    }
                }
            }
        }
        
        LOG_DEBUG("Found {} files in {} with pattern {}", 
                 foundFiles.size(), rootPath, pattern);
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in findFiles for {}: {}", rootPath, e.what());
    }
    
    return foundFiles;
}

std::string FileSystem::createTempFile(const std::string& prefix,
                                      const std::string& suffix) {
    try {
        char tmpPath[256];
        std::string pattern = prefix + "XXXXXX" + suffix;
        
        // 复制模式字符串到临时缓冲区
        strncpy(tmpPath, pattern.c_str(), sizeof(tmpPath) - 1);
        tmpPath[sizeof(tmpPath) - 1] = '\0';
        
        int fd = mkstemps(tmpPath, suffix.length());
        if (fd == -1) {
            LOG_ERROR("Failed to create temp file: {}", strerror(errno));
            return "";
        }
        
        close(fd);
        
        LOG_DEBUG("Temp file created: {}", tmpPath);
        return std::string(tmpPath);
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in createTempFile: {}", e.what());
        return "";
    }
}

std::string FileSystem::createTempDirectory(const std::string& prefix) {
    try {
        char tmpPath[256];
        std::string pattern = prefix + "XXXXXX";
        
        // 复制模式字符串到临时缓冲区
        strncpy(tmpPath, pattern.c_str(), sizeof(tmpPath) - 1);
        tmpPath[sizeof(tmpPath) - 1] = '\0';
        
        if (mkdtemp(tmpPath) == nullptr) {
            LOG_ERROR("Failed to create temp directory: {}", strerror(errno));
            return "";
        }
        
        LOG_DEBUG("Temp directory created: {}", tmpPath);
        return std::string(tmpPath);
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception in createTempDirectory: {}", e.what());
        return "";
    }
}

bool FileSystem::monitorFileChanges(const std::string& path,
                                   std::function<void(const std::string&)> callback) {
    LOG_WARN("File monitoring is not implemented in this version");
    return false;
}
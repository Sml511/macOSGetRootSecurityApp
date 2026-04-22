#pragma once
#ifndef FILE_SYSTEM_UTILS_HPP
#define FILE_SYSTEM_UTILS_HPP

#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include <filesystem>

class FileSystem {
public:
    // 目录操作
    static bool ensureDirectory(const std::string& path);
    static bool createDirectories(const std::string& path);
    static bool removeDirectory(const std::string& path, bool recursive = false);
    
    // 文件操作
    static bool fileExists(const std::string& path);
    static size_t getFileSize(const std::string& path);
    static std::string readFile(const std::string& path);
    static bool writeFile(const std::string& path, const std::string& content);
    static bool appendToFile(const std::string& path, const std::string& content);
    static bool deleteFile(const std::string& path);
    
    // 文件和目录列表
    static std::vector<std::string> listFiles(const std::string& path, 
                                             const std::string& pattern = "*");
    static std::vector<std::string> listDirectories(const std::string& path);
    
    // 路径操作
    static std::string getAbsolutePath(const std::string& path);
    static std::string getParentDirectory(const std::string& path);
    static std::string getFileName(const std::string& path);
    static std::string getFileExtension(const std::string& path);
    static std::string joinPaths(const std::string& path1, const std::string& path2);
    
    // 磁盘信息
    struct DiskSpaceInfo {
        uint64_t totalBytes = 0;
        uint64_t freeBytes = 0;
        uint64_t availableBytes = 0;
        uint64_t usedBytes = 0;
        double usedPercentage = 0.0;
    };
    
    static DiskSpaceInfo getDiskSpace(const std::string& path);
    static nlohmann::json getDiskUsage(const std::string& path);
    
    // 系统信息
    static std::string getHostname();
    static std::string getOSVersion();
    static std::string getCurrentUser();
    static std::string getHomeDirectory();
    
    // 权限检查
    static bool hasReadPermission(const std::string& path);
    static bool hasWritePermission(const std::string& path);
    static bool hasExecutePermission(const std::string& path);
    
    // 文件信息
    struct FileInfo {
        std::string path;
        std::string name;
        std::string extension;
        size_t size = 0;
        std::time_t lastModified = 0;
        std::time_t lastAccessed = 0;
        std::time_t created = 0;
        bool isDirectory = false;
        bool isRegularFile = false;
        bool isSymlink = false;
        std::string permissions;
    };
    
    static FileInfo getFileInfo(const std::string& path);
    static nlohmann::json getFileInfoJSON(const std::string& path);
    
    // 文件查找
    static std::vector<std::string> findFiles(const std::string& rootPath,
                                             const std::string& pattern,
                                             bool recursive = true);
    
    // 临时文件
    static std::string createTempFile(const std::string& prefix = "tmp_",
                                     const std::string& suffix = "");
    static std::string createTempDirectory(const std::string& prefix = "tmp_");
    
    // 文件系统监控（简化版本）
    static bool monitorFileChanges(const std::string& path,
                                  std::function<void(const std::string&)> callback);
};

#endif // FILE_SYSTEM_UTILS_HPP
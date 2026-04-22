#pragma once
#ifndef APPLE_DATA_HARVESTER_COLLECTOR_HPP
#define APPLE_DATA_HARVESTER_COLLECTOR_HPP

#include <string>
#include <vector>
#include <memory>
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <nlohmann/json.hpp>

// 前向声明
class UnifiedLogCollector;
class ProcessMonitor;
class NetworkSniffer;
class DataEncryptor;

class DataCollector {
public:
    struct Config {
        std::string configDir = "./config";
        std::string outputDir = "./collected_data";
        int collectionInterval = 300;          // 采集间隔（秒）
        bool enableEncryption = true;          // 是否加密数据
        size_t maxDataSizeMB = 1024;           // 最大数据大小（MB）
        int retentionDays = 30;                // 数据保留天数
        std::vector<std::string> whitelistedApps;  // 白名单应用
        std::vector<std::string> monitoredProcesses; // 监控的进程
        bool enableNetworkCapture = true;      // 是否捕获网络数据
        bool enableProcessMonitoring = true;    // 是否监控进程
        bool enableLogCollection = true;       // 是否收集日志
    };
    
    // 单例模式访问
    static DataCollector& getInstance(const Config& config);
    static DataCollector& getInstance();
    
    // 禁止复制和移动
    DataCollector(const DataCollector&) = delete;
    DataCollector& operator=(const DataCollector&) = delete;
    
    ~DataCollector();
    
    bool start();
    void stop();
    bool isRunning() const;
    
    // 获取统计信息
    struct Statistics {
        size_t totalCollections = 0;
        size_t successfulCollections = 0;
        size_t failedCollections = 0;
        size_t totalDataSize = 0;
        std::chrono::system_clock::time_point lastCollectionTime;
        std::chrono::system_clock::time_point startTime;
    };
    
    Statistics getStatistics() const;
    
    // 手动触发采集
    bool triggerCollection();
    
    // 配置管理
    bool reloadConfig();
    void updateConfig(const Config& newConfig);
    Config getCurrentConfig() const;

private:
    DataCollector(const Config& config);
    
    // 私有方法
    void collectionLoop();
    void performCollection();
    bool initializeCollectors();
    void cleanupCollectors();
    
    bool loadConfiguration();
    bool saveConfiguration() const;
    
    void manageStorage();
    bool checkStorageLimit() const;
    void cleanupOldData();
    
    nlohmann::json collectData();
    bool saveData(const nlohmann::json& data);
    bool encryptAndSave(const std::string& data, const std::string& filename);
    
    // 成员变量
    Config config_;
    std::atomic<bool> running_{false};
    std::atomic<bool> shutdownRequested_{false};
    
    std::thread collectionThread_;
    std::mutex collectionMutex_;
    std::condition_variable collectionCV_;
    
    // 数据采集器
    std::unique_ptr<UnifiedLogCollector> logCollector_;
    std::unique_ptr<ProcessMonitor> processMonitor_;
    std::unique_ptr<NetworkSniffer> networkSniffer_;
    std::unique_ptr<DataEncryptor> encryptor_;
    
    // 统计信息
    mutable std::mutex statsMutex_;
    Statistics statistics_;
    
    // 内部状态
    std::chrono::system_clock::time_point lastCollectionTime_;
    std::chrono::system_clock::time_point startupTime_;
    
    // 单例实例
    static std::unique_ptr<DataCollector> instance_;
    static std::once_flag initFlag_;
};

#endif // APPLE_DATA_HARVESTER_COLLECTOR_HPP
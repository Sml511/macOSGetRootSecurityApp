#include "Collector.hpp"
#include "LogSource/UnifiedLogCollector.hpp"
#include "LogSource/ProcessMonitor.hpp"
#include "LogSource/NetworkSniffer.hpp"
#include "Utils/Crypto.hpp"
#include "Utils/FileSystem.hpp"
#include "Utils/Logger.hpp"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <iomanip>
#include <sys/stat.h>
#include <dirent.h>

// 初始化静态成员
std::unique_ptr<DataCollector> DataCollector::instance_ = nullptr;
std::once_flag DataCollector::initFlag_;

DataCollector::DataCollector(const Config& config) 
    : config_(config)
    , lastCollectionTime_(std::chrono::system_clock::now())
    , startupTime_(std::chrono::system_clock::now()) {
    
    statistics_.startTime = startupTime_;
    LOG_INFO("DataCollector initialized");
}

DataCollector::~DataCollector() {
    stop();
    LOG_INFO("DataCollector destroyed");
}

DataCollector& DataCollector::getInstance(const Config& config) {
    std::call_once(initFlag_, [&config]() {
        instance_ = std::unique_ptr<DataCollector>(new DataCollector(config));
    });
    return *instance_;
}

DataCollector& DataCollector::getInstance() {
    if (!instance_) {
        throw std::runtime_error("DataCollector not initialized");
    }
    return *instance_;
}

bool DataCollector::start() {
    if (running_) {
        LOG_WARN("Collector is already running");
        return false;
    }
    
    try {
        // 加载配置
        if (!loadConfiguration()) {
            LOG_ERROR("Failed to load configuration");
            return false;
        }
        
        // 初始化采集器
        if (!initializeCollectors()) {
            LOG_ERROR("Failed to initialize collectors");
            return false;
        }
        
        // 确保输出目录存在
        if (!FileSystem::ensureDirectory(config_.outputDir)) {
            LOG_ERROR("Failed to create output directory: {}", config_.outputDir);
            return false;
        }
        
        // 启动采集线程
        running_ = true;
        collectionThread_ = std::thread(&DataCollector::collectionLoop, this);
        
        LOG_INFO("Data collector started successfully");
        return true;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to start collector: {}", e.what());
        cleanupCollectors();
        return false;
    }
}

void DataCollector::stop() {
    if (!running_) return;
    
    LOG_INFO("Stopping data collector...");
    
    shutdownRequested_ = true;
    running_ = false;
    
    // 通知采集线程
    {
        std::lock_guard<std::mutex> lock(collectionMutex_);
        collectionCV_.notify_all();
    }
    
    // 等待线程结束
    if (collectionThread_.joinable()) {
        collectionThread_.join();
    }
    
    // 清理采集器
    cleanupCollectors();
    
    // 保存配置
    saveConfiguration();
    
    LOG_INFO("Data collector stopped");
}

bool DataCollector::isRunning() const {
    return running_;
}

bool DataCollector::initializeCollectors() {
    try {
        // 初始化日志采集器
        if (config_.enableLogCollection) {
            logCollector_ = std::make_unique<UnifiedLogCollector>();
            LOG_INFO("Log collector initialized");
        }
        
        // 初始化进程监控器
        if (config_.enableProcessMonitoring) {
            processMonitor_ = std::make_unique<ProcessMonitor>(config_.monitoredProcesses);
            LOG_INFO("Process monitor initialized");
        }
        
        // 初始化网络嗅探器
        if (config_.enableNetworkCapture) {
            networkSniffer_ = std::make_unique<NetworkSniffer>();
            LOG_INFO("Network sniffer initialized");
        }
        
        // 初始化加密器
        if (config_.enableEncryption) {
            encryptor_ = std::make_unique<DataEncryptor>();
            LOG_INFO("Data encryptor initialized");
        }
        
        return true;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to initialize collectors: {}", e.what());
        cleanupCollectors();
        return false;
    }
}

void DataCollector::cleanupCollectors() {
    logCollector_.reset();
    processMonitor_.reset();
    networkSniffer_.reset();
    encryptor_.reset();
}

void DataCollector::collectionLoop() {
    LOG_INFO("Collection loop started");
    
    while (running_) {
        try {
            // 等待下一个采集周期
            std::unique_lock<std::mutex> lock(collectionMutex_);
            if (collectionCV_.wait_for(lock, 
                std::chrono::seconds(config_.collectionInterval), 
                [this] { return shutdownRequested_; })) {
                break;
            }
            
            // 执行采集
            performCollection();
            
            // 管理存储空间
            manageStorage();
            
        } catch (const std::exception& e) {
            LOG_ERROR("Error in collection loop: {}", e.what());
            std::this_thread::sleep_for(std::chrono::seconds(5));
        }
    }
    
    LOG_INFO("Collection loop ended");
}

void DataCollector::performCollection() {
    auto startTime = std::chrono::steady_clock::now();
    
    try {
        // 收集数据
        nlohmann::json data = collectData();
        
        // 保存数据
        if (saveData(data)) {
            std::lock_guard<std::mutex> lock(statsMutex_);
            statistics_.successfulCollections++;
            statistics_.totalDataSize += data.dump().size();
            LOG_INFO("Collection #{} completed successfully", 
                     statistics_.totalCollections);
        } else {
            std::lock_guard<std::mutex> lock(statsMutex_);
            statistics_.failedCollections++;
            LOG_ERROR("Collection #{} failed to save", 
                      statistics_.totalCollections);
        }
        
        std::lock_guard<std::mutex> lock(statsMutex_);
        statistics_.totalCollections++;
        statistics_.lastCollectionTime = std::chrono::system_clock::now();
        
    } catch (const std::exception& e) {
        std::lock_guard<std::mutex> lock(statsMutex_);
        statistics_.failedCollections++;
        LOG_ERROR("Collection failed: {}", e.what());
    }
    
    auto endTime = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        endTime - startTime).count();
    
    LOG_DEBUG("Collection completed in {} ms", duration);
}

nlohmann::json DataCollector::collectData() {
    nlohmann::json data;
    
    // 收集系统信息
    data["system_info"] = {
        {"hostname", FileSystem::getHostname()},
        {"os_version", FileSystem::getOSVersion()},
        {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count()}
    };
    
    // 收集日志
    if (logCollector_ && config_.enableLogCollection) {
        try {
            auto logs = logCollector_->collectLogs();
            data["system_logs"] = logs;
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to collect logs: {}", e.what());
        }
    }
    
    // 收集进程信息
    if (processMonitor_ && config_.enableProcessMonitoring) {
        try {
            auto processes = processMonitor_->collectProcesses();
            data["processes"] = processes;
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to collect process info: {}", e.what());
        }
    }
    
    // 收集网络信息
    if (networkSniffer_ && config_.enableNetworkCapture) {
        try {
            auto networkData = networkSniffer_->collectConnections();
            data["network_connections"] = networkData;
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to collect network data: {}", e.what());
        }
    }
    
    // 收集磁盘信息
    try {
        auto diskInfo = FileSystem::getDiskUsage(config_.outputDir);
        data["disk_info"] = diskInfo;
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to collect disk info: {}", e.what());
    }
    
    // 添加元数据
    data["metadata"] = {
        {"collection_id", statistics_.totalCollections},
        {"collector_version", "1.0.0"},
        {"encryption_enabled", config_.enableEncryption}
    };
    
    return data;
}

bool DataCollector::saveData(const nlohmann::json& data) {
    try {
        // 生成文件名
        auto now = std::chrono::system_clock::now();
        auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count();
        
        std::string filename = config_.outputDir + "/collection_" + 
                              std::to_string(timestamp) + ".json";
        
        // 转换为字符串
        std::string jsonStr = data.dump(2);
        
        // 加密并保存
        if (config_.enableEncryption && encryptor_) {
            return encryptor_->encryptAndSave(jsonStr, filename);
        } else {
            // 直接保存
            std::ofstream file(filename, std::ios::binary);
            if (!file.is_open()) {
                LOG_ERROR("Failed to open file: {}", filename);
                return false;
            }
            file << jsonStr;
            file.close();
            
            LOG_INFO("Data saved to: {}", filename);
            return true;
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to save data: {}", e.what());
        return false;
    }
}

bool DataCollector::loadConfiguration() {
    std::string configFile = config_.configDir + "/config.json";
    
    if (!std::filesystem::exists(configFile)) {
        LOG_WARN("Configuration file not found: {}", configFile);
        return createDefaultConfig();
    }
    
    try {
        std::ifstream file(configFile);
        if (!file.is_open()) {
            LOG_ERROR("Failed to open config file: {}", configFile);
            return false;
        }
        
        nlohmann::json j;
        file >> j;
        
        // 加载基本配置
        if (j.contains("collection_interval")) {
            config_.collectionInterval = j["collection_interval"];
        }
        
        if (j.contains("enable_encryption")) {
            config_.enableEncryption = j["enable_encryption"];
        }
        
        if (j.contains("max_data_size_mb")) {
            config_.maxDataSizeMB = j["max_data_size_mb"];
        }
        
        if (j.contains("retention_days")) {
            config_.retentionDays = j["retention_days"];
        }
        
        // 加载应用白名单
        if (j.contains("whitelisted_applications")) {
            config_.whitelistedApps = j["whitelisted_applications"]
                .get<std::vector<std::string>>();
        }
        
        // 加载监控的进程
        if (j.contains("monitored_processes")) {
            config_.monitoredProcesses = j["monitored_processes"]
                .get<std::vector<std::string>>();
        }
        
        LOG_INFO("Configuration loaded from: {}", configFile);
        return true;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to load configuration: {}", e.what());
        return false;
    }
}

bool DataCollector::createDefaultConfig() {
    try {
        nlohmann::json defaultConfig = {
            {"collection_interval", 300},
            {"enable_encryption", true},
            {"max_data_size_mb", 1024},
            {"retention_days", 30},
            {"whitelisted_applications", {
                "Safari", "Chrome", "Firefox", "Terminal", 
                "iTerm", "VSCode", "Xcode", "Mail"
            }},
            {"monitored_processes", {"*"}}
        };
        
        std::filesystem::create_directories(config_.configDir);
        
        std::string configFile = config_.configDir + "/config.json";
        std::ofstream file(configFile);
        
        if (!file.is_open()) {
            LOG_ERROR("Failed to create config file: {}", configFile);
            return false;
        }
        
        file << defaultConfig.dump(2);
        file.close();
        
        LOG_INFO("Default configuration created: {}", configFile);
        return true;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to create default config: {}", e.what());
        return false;
    }
}

bool DataCollector::saveConfiguration() const {
    try {
        nlohmann::json j;
        
        j["collection_interval"] = config_.collectionInterval;
        j["enable_encryption"] = config_.enableEncryption;
        j["max_data_size_mb"] = config_.maxDataSizeMB;
        j["retention_days"] = config_.retentionDays;
        j["whitelisted_applications"] = config_.whitelistedApps;
        j["monitored_processes"] = config_.monitoredProcesses;
        
        std::string configFile = config_.configDir + "/config.json";
        std::ofstream file(configFile);
        
        if (!file.is_open()) {
            LOG_ERROR("Failed to open config file for writing: {}", configFile);
            return false;
        }
        
        file << j.dump(2);
        file.close();
        
        return true;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to save configuration: {}", e.what());
        return false;
    }
}

void DataCollector::manageStorage() {
    try {
        // 检查存储限制
        if (checkStorageLimit()) {
            cleanupOldData();
        }
        
        // 检查数据保留时间
        cleanupOldData();
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to manage storage: {}", e.what());
    }
}

bool DataCollector::checkStorageLimit() const {
    try {
        size_t totalSize = 0;
        
        for (const auto& entry : std::filesystem::directory_iterator(config_.outputDir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                totalSize += entry.file_size();
            }
        }
        
        size_t limitBytes = config_.maxDataSizeMB * 1024 * 1024;
        return totalSize > limitBytes;
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to check storage limit: {}", e.what());
        return false;
    }
}

void DataCollector::cleanupOldData() {
    try {
        auto now = std::filesystem::file_time_type::clock::now();
        auto cutoffTime = now - std::chrono::hours(24 * config_.retentionDays);
        
        for (const auto& entry : std::filesystem::directory_iterator(config_.outputDir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                auto lastWriteTime = std::filesystem::last_write_time(entry);
                
                if (lastWriteTime < cutoffTime) {
                    std::filesystem::remove(entry.path());
                    LOG_INFO("Removed old data file: {}", entry.path().string());
                }
            }
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to cleanup old data: {}", e.what());
    }
}

DataCollector::Statistics DataCollector::getStatistics() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    return statistics_;
}

bool DataCollector::triggerCollection() {
    if (!running_) {
        LOG_WARN("Cannot trigger collection - collector is not running");
        return false;
    }
    
    LOG_INFO("Manual collection triggered");
    
    {
        std::lock_guard<std::mutex> lock(collectionMutex_);
        collectionCV_.notify_one();
    }
    
    return true;
}

bool DataCollector::reloadConfig() {
    LOG_INFO("Reloading configuration...");
    return loadConfiguration();
}

void DataCollector::updateConfig(const Config& newConfig) {
    std::lock_guard<std::mutex> lock(collectionMutex_);
    config_ = newConfig;
    LOG_INFO("Configuration updated");
}

DataCollector::Config DataCollector::getCurrentConfig() const {
    return config_;
}
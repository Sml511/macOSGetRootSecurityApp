#pragma once
#ifndef UNIFIED_LOG_COLLECTOR_HPP
#define UNIFIED_LOG_COLLECTOR_HPP

#include <vector>
#include <string>
#include <nlohmann/json.hpp>
#include <memory>

class UnifiedLogCollector {
public:
    UnifiedLogCollector();
    ~UnifiedLogCollector();
    
    // 禁用复制和移动
    UnifiedLogCollector(const UnifiedLogCollector&) = delete;
    UnifiedLogCollector& operator=(const UnifiedLogCollector&) = delete;
    
    // 收集系统日志
    std::vector<nlohmann::json> collectLogs();
    
    // 收集特定进程的日志
    std::vector<nlohmann::json> collectProcessLogs(const std::string& processName);
    
    // 收集特定子系统的日志
    std::vector<nlohmann::json> collectSubsystemLogs(const std::string& subsystem);
    
    // 设置过滤条件
    void setFilter(const std::string& filter);
    void setTimeRange(int minutesAgo);
    void setMaxEntries(int maxEntries);
    
    // 获取统计信息
    struct LogStats {
        size_t totalEntries = 0;
        size_t errorEntries = 0;
        size_t warningEntries = 0;
        size_t infoEntries = 0;
        std::chrono::system_clock::time_point lastCollectionTime;
    };
    
    LogStats getStats() const;

private:
    // 执行log命令
    std::string executeLogCommand(const std::string& predicate = "", 
                                  const std::string& options = "");
    
    // 解析日志行
    nlohmann::json parseLogLine(const std::string& line);
    
    // 解析时间戳
    std::string parseTimestamp(const std::string& timestampStr);
    
    // 提取日志级别
    std::string extractLogLevel(const std::string& message);
    
    // 成员变量
    class Impl;
    std::unique_ptr<Impl> pImpl_;
    
    std::string filterPredicate_;
    int timeRangeMinutes_ = 5;
    int maxEntries_ = 1000;
    mutable LogStats stats_;
};

#endif // UNIFIED_LOG_COLLECTOR_HPP
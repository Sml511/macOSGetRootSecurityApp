#include "UnifiedLogCollector.hpp"
#include "Utils/Logger.hpp"
#include <array>
#include <memory>
#include <cstdio>
#include <ctime>
#include <regex>
#include <sstream>
#include <iomanip>

class UnifiedLogCollector::Impl {
public:
    Impl() = default;
    ~Impl() = default;
};

UnifiedLogCollector::UnifiedLogCollector() 
    : pImpl_(std::make_unique<Impl>()) {
    LOG_INFO("UnifiedLogCollector initialized");
}

UnifiedLogCollector::~UnifiedLogCollector() {
    LOG_INFO("UnifiedLogCollector destroyed");
}

std::vector<nlohmann::json> UnifiedLogCollector::collectLogs() {
    std::vector<nlohmann::json> logs;
    
    try {
        LOG_DEBUG("Starting log collection");
        
        // 构建log命令
        std::string options = "--last " + std::to_string(timeRangeMinutes_) + "m";
        if (!filterPredicate_.empty()) {
            options += " --predicate '" + filterPredicate_ + "'";
        }
        
        // 执行命令
        std::string command = "log show " + options + 
                             " --style json --info --debug --error --fault";
        
        std::string output = executeLogCommand();
        
        // 解析输出
        std::istringstream stream(output);
        std::string line;
        size_t entryCount = 0;
        
        while (std::getline(stream, line) && entryCount < maxEntries_) {
            if (!line.empty() && line.find('{') != std::string::npos) {
                try {
                    auto logEntry = nlohmann::json::parse(line);
                    logs.push_back(logEntry);
                    entryCount++;
                    
                    // 更新统计
                    updateStats(logEntry);
                    
                } catch (const nlohmann::json::parse_error& e) {
                    LOG_WARN("Failed to parse log line: {}", line);
                }
            }
        }
        
        stats_.totalEntries += logs.size();
        stats_.lastCollectionTime = std::chrono::system_clock::now();
        
        LOG_INFO("Collected {} log entries", logs.size());
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to collect logs: {}", e.what());
    }
    
    return logs;
}

std::vector<nlohmann::json> UnifiedLogCollector::collectProcessLogs(
    const std::string& processName) {
    
    std::string oldFilter = filterPredicate_;
    setFilter("process == \"" + processName + "\"");
    
    auto logs = collectLogs();
    
    filterPredicate_ = oldFilter;
    return logs;
}

std::vector<nlohmann::json> UnifiedLogCollector::collectSubsystemLogs(
    const std::string& subsystem) {
    
    std::string oldFilter = filterPredicate_;
    setFilter("subsystem == \"" + subsystem + "\"");
    
    auto logs = collectLogs();
    
    filterPredicate_ = oldFilter;
    return logs;
}

void UnifiedLogCollector::setFilter(const std::string& filter) {
    filterPredicate_ = filter;
    LOG_DEBUG("Log filter set to: {}", filter);
}

void UnifiedLogCollector::setTimeRange(int minutesAgo) {
    if (minutesAgo > 0 && minutesAgo <= 1440) { // 最多24小时
        timeRangeMinutes_ = minutesAgo;
        LOG_DEBUG("Time range set to last {} minutes", minutesAgo);
    }
}

void UnifiedLogCollector::setMaxEntries(int maxEntries) {
    if (maxEntries > 0 && maxEntries <= 10000) {
        maxEntries_ = maxEntries;
        LOG_DEBUG("Max entries set to {}", maxEntries);
    }
}

std::string UnifiedLogCollector::executeLogCommand(
    const std::string& predicate, 
    const std::string& options) {
    
    std::string command = "log show";
    
    if (!options.empty()) {
        command += " " + options;
    } else {
        command += " --last " + std::to_string(timeRangeMinutes_) + "m";
    }
    
    if (!predicate.empty()) {
        command += " --predicate '" + predicate + "'";
    } else if (!filterPredicate_.empty()) {
        command += " --predicate '" + filterPredicate_ + "'";
    }
    
    command += " 2>/dev/null";
    
    LOG_DEBUG("Executing command: {}", command);
    
    std::array<char, 128> buffer;
    std::string result;
    
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        LOG_ERROR("Failed to execute log command");
        return "";
    }
    
    try {
        while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
            result += buffer.data();
        }
    } catch (...) {
        pclose(pipe);
        throw;
    }
    
    int status = pclose(pipe);
    if (status != 0) {
        LOG_WARN("Log command exited with status {}", status);
    }
    
    return result;
}

nlohmann::json UnifiedLogCollector::parseLogLine(const std::string& line) {
    nlohmann::json entry;
    
    try {
        // 尝试解析为JSON
        entry = nlohmann::json::parse(line);
    } catch (const nlohmann::json::parse_error&) {
        // 如果不是JSON，创建简单条目
        entry = {
            {"raw_message", line},
            {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count()},
            {"source", "unifiedlog"}
        };
    }
    
    return entry;
}

void UnifiedLogCollector::updateStats(const nlohmann::json& entry) {
    if (entry.contains("eventType")) {
        std::string eventType = entry["eventType"];
        
        if (eventType == "errorEvent" || eventType == "faultEvent") {
            stats_.errorEntries++;
        } else if (eventType == "debugEvent") {
            stats_.warningEntries++;
        } else if (eventType == "logEvent") {
            stats_.infoEntries++;
        }
    }
}

UnifiedLogCollector::LogStats UnifiedLogCollector::getStats() const {
    return stats_;
}
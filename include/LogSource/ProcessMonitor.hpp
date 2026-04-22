#pragma once
#ifndef PROCESS_MONITOR_HPP
#define PROCESS_MONITOR_HPP

#include <vector>
#include <string>
#include <map>
#include <nlohmann/json.hpp>
#include <memory>

class ProcessMonitor {
public:
    ProcessMonitor(const std::vector<std::string>& monitoredProcesses = {});
    ~ProcessMonitor();
    
    // 收集进程信息
    std::vector<nlohmann::json> collectProcesses();
    
    // 获取特定进程信息
    nlohmann::json getProcessInfo(pid_t pid);
    std::vector<nlohmann::json> getProcessesByName(const std::string& name);
    
    // 监控控制
    void startMonitoring(const std::string& processName);
    void stopMonitoring(const std::string& processName);
    bool isMonitoring(const std::string& processName) const;
    
    // 获取统计信息
    struct ProcessStats {
        size_t totalProcesses = 0;
        size_t monitoredProcesses = 0;
        size_t activeProcesses = 0;
        size_t zombieProcesses = 0;
        std::map<std::string, size_t> processCountByUser;
    };
    
    ProcessStats getStats() const;

private:
    // 执行ps命令
    std::string executePSCommand(const std::string& options = "") const;
    
    // 解析ps输出
    std::vector<nlohmann::json> parsePSOutput(const std::string& output) const;
    
    // 获取进程详细信息
    nlohmann::json getDetailedProcessInfo(pid_t pid) const;
    
    // 检查进程是否在监控列表中
    bool shouldMonitorProcess(const std::string& processName) const;
    
    // 更新统计信息
    void updateStats(const std::vector<nlohmann::json>& processes);
    
    // 成员变量
    class Impl;
    std::unique_ptr<Impl> pImpl_;
    
    std::vector<std::string> monitoredProcesses_;
    mutable ProcessStats stats_;
    mutable std::map<pid_t, nlohmann::json> processCache_;
    
    // 配置
    bool includeAllProcesses_ = false;
    bool includeThreadInfo_ = false;
    bool includeMemoryInfo_ = true;
    bool includeNetworkInfo_ = true;
};

#endif // PROCESS_MONITOR_HPP
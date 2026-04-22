#include "ProcessMonitor.hpp"
#include "Utils/Logger.hpp"
#include <array>
#include <memory>
#include <cstdio>
#include <sys/sysctl.h>
#include <libproc.h>
#include <pwd.h>
#include <grp.h>
#include <regex>
#include <sstream>
#include <fstream>

class ProcessMonitor::Impl {
public:
    Impl() = default;
    ~Impl() = default;
};

ProcessMonitor::ProcessMonitor(const std::vector<std::string>& monitoredProcesses)
    : pImpl_(std::make_unique<Impl>())
    , monitoredProcesses_(monitoredProcesses) {
    
    if (monitoredProcesses.empty() || 
        (monitoredProcesses.size() == 1 && monitoredProcesses[0] == "*")) {
        includeAllProcesses_ = true;
        LOG_INFO("ProcessMonitor initialized - monitoring all processes");
    } else {
        LOG_INFO("ProcessMonitor initialized - monitoring {} processes", 
                 monitoredProcesses.size());
    }
}

ProcessMonitor::~ProcessMonitor() {
    LOG_INFO("ProcessMonitor destroyed");
}

std::vector<nlohmann::json> ProcessMonitor::collectProcesses() {
    std::vector<nlohmann::json> processes;
    
    try {
        LOG_DEBUG("Starting process collection");
        
        // 执行ps命令获取进程列表
        std::string psOutput = executePSCommand("-eo pid,ppid,user,%cpu,%mem,command");
        
        // 解析输出
        processes = parsePSOutput(psOutput);
        
        // 更新统计信息
        updateStats(processes);
        
        LOG_INFO("Collected {} processes", processes.size());
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to collect processes: {}", e.what());
    }
    
    return processes;
}

std::string ProcessMonitor::executePSCommand(const std::string& options) const {
    std::string command = "ps " + options + " 2>/dev/null";
    
    LOG_DEBUG("Executing command: {}", command);
    
    std::array<char, 128> buffer;
    std::string result;
    
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        LOG_ERROR("Failed to execute ps command");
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
        LOG_WARN("PS command exited with status {}", status);
    }
    
    return result;
}

std::vector<nlohmann::json> ProcessMonitor::parsePSOutput(const std::string& output) const {
    std::vector<nlohmann::json> processes;
    
    std::istringstream stream(output);
    std::string line;
    bool isFirstLine = true;
    
    while (std::getline(stream, line)) {
        if (isFirstLine) {
            isFirstLine = false;
            continue; // 跳过标题行
        }
        
        if (line.empty()) continue;
        
        try {
            std::istringstream lineStream(line);
            std::string pidStr, ppidStr, user, cpuStr, memStr, command;
            
            lineStream >> pidStr >> ppidStr >> user >> cpuStr >> memStr;
            
            // 获取命令（可能包含空格）
            std::getline(lineStream, command);
            
            // 去除命令前后的空格
            size_t start = command.find_first_not_of(" ");
            size_t end = command.find_last_not_of(" ");
            if (start != std::string::npos && end != std::string::npos) {
                command = command.substr(start, end - start + 1);
            }
            
            pid_t pid = std::stoi(pidStr);
            pid_t ppid = std::stoi(ppidStr);
            float cpu = std::stof(cpuStr);
            float mem = std::stof(memStr);
            
            // 提取进程名
            std::string processName = command;
            size_t spacePos = command.find(' ');
            if (spacePos != std::string::npos) {
                processName = command.substr(0, spacePos);
            }
            
            // 提取基本名称（去掉路径）
            size_t slashPos = processName.find_last_of('/');
            if (slashPos != std::string::npos) {
                processName = processName.substr(slashPos + 1);
            }
            
            // 检查是否应该监控此进程
            if (!shouldMonitorProcess(processName)) {
                continue;
            }
            
            // 获取详细信息
            nlohmann::json processInfo = getDetailedProcessInfo(pid);
            
            // 添加基本信息
            processInfo["pid"] = pid;
            processInfo["ppid"] = ppid;
            processInfo["user"] = user;
            processInfo["cpu_percent"] = cpu;
            processInfo["memory_percent"] = mem;
            processInfo["command"] = command;
            processInfo["name"] = processName;
            
            processes.push_back(processInfo);
            
        } catch (const std::exception& e) {
            LOG_WARN("Failed to parse process line: {} - {}", line, e.what());
        }
    }
    
    return processes;
}

nlohmann::json ProcessMonitor::getDetailedProcessInfo(pid_t pid) const {
    nlohmann::json info;
    
    try {
        // 使用proc_pidinfo获取更多信息
        struct proc_bsdinfo procInfo;
        int ret = proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &procInfo, sizeof(procInfo));
        
        if (ret > 0) {
            info["start_time"] = procInfo.pbi_start_tvsec;
            info["status"] = std::string(1, procInfo.pbi_status);
            info["nice"] = procInfo.pbi_nice;
            info["flags"] = procInfo.pbi_flags;
        }
        
        // 获取打开文件数
        int fds[4] = {CTL_KERN, KERN_PROC, KERN_PROC_NFDS, pid};
        int numFds = 0;
        size_t len = sizeof(numFds);
        
        if (sysctl(fds, 4, &numFds, &len, NULL, 0) == 0) {
            info["open_files"] = numFds;
        }
        
        // 获取进程参数
        char pathbuf[PROC_PIDPATHINFO_MAXSIZE];
        if (proc_pidpath(pid, pathbuf, sizeof(pathbuf)) > 0) {
            info["executable_path"] = std::string(pathbuf);
        }
        
        // 获取进程参数
        char args[ARG_MAX];
        int mib[3] = {CTL_KERN, KERN_PROCARGS2, pid};
        size_t argsSize = sizeof(args);
        
        if (sysctl(mib, 3, args, &argsSize, NULL, 0) == 0) {
            info["arguments"] = std::string(args, argsSize);
        }
        
        // 获取进程环境
        char env[4096];
        size_t envSize = sizeof(env);
        int mibEnv[3] = {CTL_KERN, KERN_PROCENV, pid};
        
        if (sysctl(mibEnv, 3, env, &envSize, NULL, 0) == 0) {
            info["environment_size"] = envSize;
        }
        
    } catch (const std::exception& e) {
        LOG_WARN("Failed to get detailed info for PID {}: {}", pid, e.what());
    }
    
    return info;
}

bool ProcessMonitor::shouldMonitorProcess(const std::string& processName) const {
    if (includeAllProcesses_) {
        return true;
    }
    
    for (const auto& monitored : monitoredProcesses_) {
        if (monitored == "*" || monitored == processName) {
            return true;
        }
        
        // 支持通配符匹配
        if (monitored.find('*') != std::string::npos) {
            std::string pattern = std::regex_replace(monitored, 
                std::regex("\\*"), ".*");
            std::regex regexPattern(pattern);
            if (std::regex_match(processName, regexPattern)) {
                return true;
            }
        }
    }
    
    return false;
}

void ProcessMonitor::updateStats(const std::vector<nlohmann::json>& processes) {
    stats_.totalProcesses = processes.size();
    stats_.monitoredProcesses = processes.size(); // 简化处理
    
    stats_.processCountByUser.clear();
    stats_.activeProcesses = 0;
    stats_.zombieProcesses = 0;
    
    for (const auto& process : processes) {
        std::string user = process.value("user", "unknown");
        stats_.processCountByUser[user]++;
        
        std::string status = process.value("status", "?");
        if (status == "Z") {
            stats_.zombieProcesses++;
        } else {
            stats_.activeProcesses++;
        }
    }
}

nlohmann::json ProcessMonitor::getProcessInfo(pid_t pid) {
    // 首先尝试从缓存获取
    auto it = processCache_.find(pid);
    if (it != processCache_.end()) {
        return it->second;
    }
    
    // 重新获取信息
    nlohmann::json info = getDetailedProcessInfo(pid);
    
    // 更新缓存
    processCache_[pid] = info;
    
    return info;
}

std::vector<nlohmann::json> ProcessMonitor::getProcessesByName(
    const std::string& name) {
    
    std::vector<nlohmann::json> processes;
    auto allProcesses = collectProcesses();
    
    for (const auto& process : allProcesses) {
        std::string processName = process.value("name", "");
        if (processName.find(name) != std::string::npos) {
            processes.push_back(process);
        }
    }
    
    return processes;
}

void ProcessMonitor::startMonitoring(const std::string& processName) {
    if (std::find(monitoredProcesses_.begin(), monitoredProcesses_.end(), 
                  processName) == monitoredProcesses_.end()) {
        monitoredProcesses_.push_back(processName);
        LOG_INFO("Started monitoring process: {}", processName);
    }
}

void ProcessMonitor::stopMonitoring(const std::string& processName) {
    auto it = std::find(monitoredProcesses_.begin(), monitoredProcesses_.end(), 
                       processName);
    if (it != monitoredProcesses_.end()) {
        monitoredProcesses_.erase(it);
        LOG_INFO("Stopped monitoring process: {}", processName);
    }
}

bool ProcessMonitor::isMonitoring(const std::string& processName) const {
    return std::find(monitoredProcesses_.begin(), monitoredProcesses_.end(), 
                     processName) != monitoredProcesses_.end();
}

ProcessMonitor::ProcessStats ProcessMonitor::getStats() const {
    return stats_;
}
#include "NetworkSniffer.hpp"
#include "Utils/Logger.hpp"
#include <array>
#include <memory>
#include <cstdio>
#include <net/if.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <regex>
#include <sstream>
#include <iomanip>

class NetworkSniffer::Impl {
public:
    Impl() = default;
    ~Impl() = default;
};

NetworkSniffer::NetworkSniffer() 
    : pImpl_(std::make_unique<Impl>()) {
    LOG_INFO("NetworkSniffer initialized");
}

NetworkSniffer::~NetworkSniffer() {
    stopCapture();
    LOG_INFO("NetworkSniffer destroyed");
}

std::vector<nlohmann::json> NetworkSniffer::collectConnections() {
    std::vector<nlohmann::json> connections;
    
    try {
        LOG_DEBUG("Starting network connection collection");
        
        std::vector<nlohmann::json> netstatConnections;
        std::vector<nlohmann::json> lsofConnections;
        
        // 使用netstat收集连接信息
        if (useNetstat_) {
            try {
                std::string netstatOutput = executeNetstatCommand("-an");
                netstatConnections = parseNetstatOutput(netstatOutput);
                LOG_DEBUG("Collected {} connections from netstat", 
                         netstatConnections.size());
            } catch (const std::exception& e) {
                LOG_WARN("Failed to collect netstat data: {}", e.what());
            }
        }
        
        // 使用lsof收集连接信息
        if (useLsof_) {
            try {
                std::string lsofOutput = executeLsofCommand("-i");
                lsofConnections = parseLsofOutput(lsofOutput);
                LOG_DEBUG("Collected {} connections from lsof", 
                         lsofConnections.size());
            } catch (const std::exception& e) {
                LOG_WARN("Failed to collect lsof data: {}", e.what());
            }
        }
        
        // 合并连接信息
        std::map<std::string, nlohmann::json> connectionMap;
        
        for (const auto& conn : netstatConnections) {
            std::string key = conn.value("local_addr", "") + ":" + 
                            conn.value("local_port", "") + "-" + 
                            conn.value("remote_addr", "") + ":" + 
                            conn.value("remote_port", "");
            
            if (!key.empty()) {
                connectionMap[key] = conn;
            }
        }
        
        for (const auto& conn : lsofConnections) {
            std::string key = conn.value("local_addr", "") + ":" + 
                            conn.value("local_port", "") + "-" + 
                            conn.value("remote_addr", "") + ":" + 
                            conn.value("remote_port", "");
            
            if (!key.empty()) {
                // 合并信息
                if (connectionMap.find(key) != connectionMap.end()) {
                    auto& existing = connectionMap[key];
                    for (auto& el : conn.items()) {
                        if (!existing.contains(el.key())) {
                            existing[el.key()] = el.value();
                        }
                    }
                } else {
                    connectionMap[key] = conn;
                }
            }
        }
        
        // 转换为vector
        for (const auto& pair : connectionMap) {
            connections.push_back(pair.second);
        }
        
        // 更新统计信息
        updateStats(connections);
        
        LOG_INFO("Collected {} unique network connections", connections.size());
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to collect network connections: {}", e.what());
    }
    
    return connections;
}

std::string NetworkSniffer::executeNetstatCommand(const std::string& options) const {
    std::string command = "netstat " + options + " 2>/dev/null";
    
    LOG_DEBUG("Executing command: {}", command);
    
    std::array<char, 128> buffer;
    std::string result;
    
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        LOG_ERROR("Failed to execute netstat command");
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
        LOG_WARN("Netstat command exited with status {}", status);
    }
    
    return result;
}

std::vector<nlohmann::json> NetworkSniffer::parseNetstatOutput(
    const std::string& output) const {
    
    std::vector<nlohmann::json> connections;
    
    std::istringstream stream(output);
    std::string line;
    bool foundHeader = false;
    
    while (std::getline(stream, line)) {
        // 跳过空行
        if (line.empty()) continue;
        
        // 查找表头
        if (!foundHeader) {
            if (line.find("Proto") != std::string::npos && 
                line.find("Local Address") != std::string::npos) {
                foundHeader = true;
            }
            continue;
        }
        
        try {
            std::istringstream lineStream(line);
            std::string proto, localAddress, foreignAddress, state;
            
            lineStream >> proto >> localAddress >> foreignAddress >> state;
            
            // 如果还有更多字段，继续读取
            std::string extra;
            std::getline(lineStream, extra);
            
            // 解析本地地址和端口
            size_t colonPos = localAddress.find_last_of(':');
            std::string localAddr = localAddress.substr(0, colonPos);
            std::string localPort = colonPos != std::string::npos ? 
                                   localAddress.substr(colonPos + 1) : "";
            
            // 解析远程地址和端口
            colonPos = foreignAddress.find_last_of(':');
            std::string remoteAddr = foreignAddress.substr(0, colonPos);
            std::string remotePort = colonPos != std::string::npos ? 
                                    foreignAddress.substr(colonPos + 1) : "";
            
            // 处理特殊地址
            if (localAddr == "*") localAddr = "0.0.0.0";
            if (remoteAddr == "*") remoteAddr = "0.0.0.0";
            
            nlohmann::json connection = {
                {"protocol", proto},
                {"local_address", localAddr},
                {"local_port", localPort},
                {"remote_address", remoteAddr},
                {"remote_port", remotePort},
                {"state", state},
                {"source", "netstat"}
            };
            
            // 添加额外信息
            if (!extra.empty()) {
                connection["extra_info"] = extra;
            }
            
            connections.push_back(connection);
            
        } catch (const std::exception& e) {
            LOG_WARN("Failed to parse netstat line: {} - {}", line, e.what());
        }
    }
    
    return connections;
}

std::string NetworkSniffer::executeLsofCommand(const std::string& options) const {
    std::string command = "lsof " + options + " 2>/dev/null";
    
    LOG_DEBUG("Executing command: {}", command);
    
    std::array<char, 128> buffer;
    std::string result;
    
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        LOG_ERROR("Failed to execute lsof command");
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
        LOG_WARN("Lsof command exited with status {}", status);
    }
    
    return result;
}

std::vector<nlohmann::json> NetworkSniffer::parseLsofOutput(
    const std::string& output) const {
    
    std::vector<nlohmann::json> connections;
    
    std::istringstream stream(output);
    std::string line;
    bool foundHeader = false;
    
    while (std::getline(stream, line)) {
        // 跳过空行
        if (line.empty()) continue;
        
        // 查找表头
        if (!foundHeader) {
            if (line.find("COMMAND") != std::string::npos && 
                line.find("PID") != std::string::npos) {
                foundHeader = true;
            }
            continue;
        }
        
        try {
            std::istringstream lineStream(line);
            std::string command, pid, user, fd, type, device, size, node, name;
            
            lineStream >> command >> pid >> user >> fd >> type >> device >> size >> node >> name;
            
            // 检查是否为网络连接
            if (type != "IPv4" && type != "IPv6" && type != "UDP" && type != "TCP") {
                continue;
            }
            
            // 解析连接信息
            size_t arrowPos = name.find("->");
            size_t colonPos = name.find(':');
            
            nlohmann::json connection;
            
            if (arrowPos != std::string::npos) {
                // 有远程连接
                std::string localPart = name.substr(0, arrowPos);
                std::string remotePart = name.substr(arrowPos + 2);
                
                size_t localColon = localPart.find_last_of(':');
                size_t remoteColon = remotePart.find_last_of(':');
                
                connection = {
                    {"protocol", type},
                    {"local_address", localColon != std::string::npos ? 
                                     localPart.substr(0, localColon) : localPart},
                    {"local_port", localColon != std::string::npos ? 
                                  localPart.substr(localColon + 1) : ""},
                    {"remote_address", remoteColon != std::string::npos ? 
                                      remotePart.substr(0, remoteColon) : remotePart},
                    {"remote_port", remoteColon != std::string::npos ? 
                                   remotePart.substr(remoteColon + 1) : ""},
                    {"command", command},
                    {"pid", std::stoi(pid)},
                    {"user", user},
                    {"fd", fd},
                    {"source", "lsof"}
                };
            } else if (colonPos != std::string::npos) {
                // 监听端口
                connection = {
                    {"protocol", type},
                    {"local_address", name.substr(0, colonPos)},
                    {"local_port", name.substr(colonPos + 1)},
                    {"state", "LISTEN"},
                    {"command", command},
                    {"pid", std::stoi(pid)},
                    {"user", user},
                    {"fd", fd},
                    {"source", "lsof"}
                };
            }
            
            if (!connection.empty()) {
                connections.push_back(connection);
            }
            
        } catch (const std::exception& e) {
            LOG_WARN("Failed to parse lsof line: {} - {}", line, e.what());
        }
    }
    
    return connections;
}

std::vector<nlohmann::json> NetworkSniffer::getNetworkInterfaces() const {
    std::vector<nlohmann::json> interfaces;
    
    try {
        std::string ifconfigOutput = executeIfconfigCommand();
        interfaces = parseIfconfigOutput(ifconfigOutput);
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to get network interfaces: {}", e.what());
    }
    
    return interfaces;
}

std::string NetworkSniffer::executeIfconfigCommand() const {
    std::string command = "ifconfig -a 2>/dev/null";
    
    LOG_DEBUG("Executing command: {}", command);
    
    std::array<char, 128> buffer;
    std::string result;
    
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        LOG_ERROR("Failed to execute ifconfig command");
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
        LOG_WARN("Ifconfig command exited with status {}", status);
    }
    
    return result;
}

std::vector<nlohmann::json> NetworkSniffer::parseIfconfigOutput(
    const std::string& output) const {
    
    std::vector<nlohmann::json> interfaces;
    nlohmann::json currentInterface;
    std::string currentName;
    
    std::istringstream stream(output);
    std::string line;
    
    while (std::getline(stream, line)) {
        // 跳过空行
        if (line.empty()) continue;
        
        // 检查是否为新的接口
        if (line[0] != ' ' && line[0] != '\t') {
            // 保存前一个接口
            if (!currentName.empty()) {
                interfaces.push_back(currentInterface);
            }
            
            // 开始新的接口
            size_t colonPos = line.find(':');
            if (colonPos != std::string::npos) {
                currentName = line.substr(0, colonPos);
                currentInterface = {
                    {"name", currentName},
                    {"flags", ""},
                    {"mtu", 0},
                    {"inet", ""},
                    {"netmask", ""},
                    {"broadcast", ""},
                    {"ether", ""}
                };
            }
            continue;
        }
        
        // 解析接口信息
        if (line.find("flags=") != std::string::npos) {
            size_t start = line.find("flags=") + 6;
            size_t end = line.find(' ', start);
            if (end == std::string::npos) end = line.length();
            currentInterface["flags"] = line.substr(start, end - start);
        }
        
        if (line.find("mtu ") != std::string::npos) {
            size_t start = line.find("mtu ") + 4;
            size_t end = line.find(' ', start);
            if (end == std::string::npos) end = line.length();
            try {
                currentInterface["mtu"] = std::stoi(line.substr(start, end - start));
            } catch (...) {}
        }
        
        if (line.find("inet ") != std::string::npos) {
            size_t start = line.find("inet ") + 5;
            size_t end = line.find(' ', start);
            if (end == std::string::npos) end = line.length();
            currentInterface["inet"] = line.substr(start, end - start);
        }
        
        if (line.find("netmask ") != std::string::npos) {
            size_t start = line.find("netmask ") + 8;
            size_t end = line.find(' ', start);
            if (end == std::string::npos) end = line.length();
            currentInterface["netmask"] = line.substr(start, end - start);
        }
        
        if (line.find("broadcast ") != std::string::npos) {
            size_t start = line.find("broadcast ") + 10;
            size_t end = line.find(' ', start);
            if (end == std::string::npos) end = line.length();
            currentInterface["broadcast"] = line.substr(start, end - start);
        }
        
        if (line.find("ether ") != std::string::npos) {
            size_t start = line.find("ether ") + 6;
            size_t end = line.find(' ', start);
            if (end == std::string::npos) end = line.length();
            currentInterface["ether"] = line.substr(start, end - start);
        }
    }
    
    // 保存最后一个接口
    if (!currentName.empty()) {
        interfaces.push_back(currentInterface);
    }
    
    return interfaces;
}

void NetworkSniffer::updateStats(const std::vector<nlohmann::json>& connections) {
    stats_.totalConnections = connections.size();
    stats_.tcpConnections = 0;
    stats_.udpConnections = 0;
    stats_.listeningPorts = 0;
    stats_.establishedConnections = 0;
    
    stats_.connectionsByState.clear();
    stats_.connectionsByPort.clear();
    
    for (const auto& conn : connections) {
        std::string protocol = conn.value("protocol", "");
        std::string state = conn.value("state", "");
        std::string localPort = conn.value("local_port", "");
        
        if (protocol == "tcp" || protocol == "TCP") {
            stats_.tcpConnections++;
        } else if (protocol == "udp" || protocol == "UDP") {
            stats_.udpConnections++;
        }
        
        if (state == "LISTEN") {
            stats_.listeningPorts++;
        } else if (state == "ESTABLISHED") {
            stats_.establishedConnections++;
        }
        
        // 统计状态
        stats_.connectionsByState[state]++;
        
        // 统计端口使用
        if (!localPort.empty()) {
            try {
                uint16_t port = static_cast<uint16_t>(std::stoi(localPort));
                stats_.connectionsByPort[port]++;
            } catch (...) {}
        }
    }
}

bool NetworkSniffer::startCapture(const std::string& interface, 
                                 const std::string& filter) {
    if (capturing_) {
        LOG_WARN("Capture is already running");
        return false;
    }
    
    if (!captureEnabled_) {
        LOG_WARN("Packet capture is not enabled");
        return false;
    }
    
    capturing_ = true;
    captureThread_ = std::thread(&NetworkSniffer::packetCaptureThread, 
                                this, interface, filter);
    
    LOG_INFO("Packet capture started on interface: {}", 
             interface.empty() ? "default" : interface);
    return true;
}

void NetworkSniffer::stopCapture() {
    if (!capturing_) return;
    
    capturing_ = false;
    if (captureThread_.joinable()) {
        captureThread_.join();
    }
    
    LOG_INFO("Packet capture stopped");
}

bool NetworkSniffer::isCapturing() const {
    return capturing_;
}

void NetworkSniffer::packetCaptureThread(const std::string& interface, 
                                        const std::string& filter) {
    LOG_INFO("Packet capture thread started");
    
    try {
        // 这里应该使用libpcap进行实际的数据包捕获
        // 由于libpcap需要特定权限，这里只实现框架
        
        while (capturing_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            
            // 模拟数据包捕获
            if (capturedPackets_.size() < maxCapturedPackets_) {
                std::lock_guard<std::mutex> lock(packetsMutex_);
                
                nlohmann::json packet = {
                    {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch()).count()},
                    {"source", "127.0.0.1"},
                    {"destination", "8.8.8.8"},
                    {"protocol", "TCP"},
                    {"size", 64},
                    {"info", "Simulated packet"}
                };
                
                capturedPackets_.push_back(packet);
            }
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR("Packet capture thread error: {}", e.what());
    }
    
    LOG_INFO("Packet capture thread ended");
}

std::vector<nlohmann::json> NetworkSniffer::getCapturedPackets() {
    std::lock_guard<std::mutex> lock(packetsMutex_);
    return capturedPackets_;
}

void NetworkSniffer::clearCapturedPackets() {
    std::lock_guard<std::mutex> lock(packetsMutex_);
    capturedPackets_.clear();
    LOG_INFO("Cleared captured packets");
}

NetworkSniffer::NetworkStats NetworkSniffer::getStats() const {
    return stats_;
}
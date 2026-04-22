#pragma once
#ifndef NETWORK_SNIFFER_HPP
#define NETWORK_SNIFFER_HPP

#include <vector>
#include <string>
#include <map>
#include <nlohmann/json.hpp>
#include <memory>
#include <atomic>

class NetworkSniffer {
public:
    NetworkSniffer();
    ~NetworkSniffer();
    
    // 收集网络连接信息
    std::vector<nlohmann::json> collectConnections();
    
    // 开始实时捕获
    bool startCapture(const std::string& interface = "", 
                      const std::string& filter = "");
    void stopCapture();
    bool isCapturing() const;
    
    // 获取捕获的数据
    std::vector<nlohmann::json> getCapturedPackets();
    void clearCapturedPackets();
    
    // 获取网络接口信息
    std::vector<nlohmann::json> getNetworkInterfaces() const;
    
    // 获取统计信息
    struct NetworkStats {
        size_t totalConnections = 0;
        size_t tcpConnections = 0;
        size_t udpConnections = 0;
        size_t listeningPorts = 0;
        size_t establishedConnections = 0;
        std::map<std::string, size_t> connectionsByState;
        std::map<uint16_t, size_t> connectionsByPort;
    };
    
    NetworkStats getStats() const;

private:
    // 执行netstat命令
    std::string executeNetstatCommand(const std::string& options = "") const;
    
    // 解析netstat输出
    std::vector<nlohmann::json> parseNetstatOutput(const std::string& output) const;
    
    // 执行lsof命令
    std::string executeLsofCommand(const std::string& options = "") const;
    
    // 解析lsof输出
    std::vector<nlohmann::json> parseLsofOutput(const std::string& output) const;
    
    // 执行ifconfig命令
    std::string executeIfconfigCommand() const;
    
    // 解析ifconfig输出
    std::vector<nlohmann::json> parseIfconfigOutput(const std::string& output) const;
    
    // 更新统计信息
    void updateStats(const std::vector<nlohmann::json>& connections);
    
    // 数据包捕获线程函数
    void packetCaptureThread(const std::string& interface, 
                            const std::string& filter);
    
    // 成员变量
    class Impl;
    std::unique_ptr<Impl> pImpl_;
    
    std::atomic<bool> capturing_{false};
    std::thread captureThread_;
    mutable NetworkStats stats_;
    
    std::vector<nlohmann::json> capturedPackets_;
    mutable std::mutex packetsMutex_;
    
    // 配置
    bool useNetstat_ = true;
    bool useLsof_ = true;
    bool captureEnabled_ = false;
    size_t maxCapturedPackets_ = 10000;
};

#endif // NETWORK_SNIFFER_HPP
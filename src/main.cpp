#include "Collector.hpp"
#include "Utils/Logger.hpp"
#include <iostream>
#include <csignal>
#include <cstdlib>
#include <unistd.h>

std::atomic<bool> g_running{true};

void signalHandler(int signal) {
    LOG_WARN("Received signal {}, shutting down...", signal);
    g_running = false;
}

void printUsage(const char* programName) {
    std::cout << "Usage: " << programName << " [options]\n"
              << "Options:\n"
              << "  -c <config_dir>    Configuration directory (default: ./config)\n"
              << "  -o <output_dir>    Output directory (default: ./collected_data)\n"
              << "  -i <interval>      Collection interval in seconds (default: 300)\n"
              << "  -d                 Daemon mode (run in background)\n"
              << "  -h                 Show this help message\n";
}

int main(int argc, char* argv[]) {
    // 命令行参数解析
    std::string configDir = "./config";
    std::string outputDir = "./collected_data";
    int interval = 300;
    bool daemonMode = false;
    
    int opt;
    while ((opt = getopt(argc, argv, "c:o:i:dh")) != -1) {
        switch (opt) {
            case 'c':
                configDir = optarg;
                break;
            case 'o':
                outputDir = optarg;
                break;
            case 'i':
                interval = std::atoi(optarg);
                if (interval < 10) {
                    LOG_ERROR("Interval must be at least 10 seconds");
                    return 1;
                }
                break;
            case 'd':
                daemonMode = true;
                break;
            case 'h':
                printUsage(argv[0]);
                return 0;
            default:
                printUsage(argv[0]);
                return 1;
        }
    }
    
    // 切换到守护进程模式
    if (daemonMode) {
        if (daemon(0, 0) < 0) {
            LOG_ERROR("Failed to daemonize process");
            return 1;
        }
    }
    
    // 初始化日志系统
    Logger::initialize(outputDir + "/harvester.log");
    
    LOG_INFO("AppleDataHarvester starting...");
    LOG_INFO("Config directory: {}", configDir);
    LOG_INFO("Output directory: {}", outputDir);
    LOG_INFO("Collection interval: {} seconds", interval);
    
    // 注册信号处理
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    std::signal(SIGUSR1, signalHandler);
    
    // 配置采集器
    DataCollector::Config config;
    config.configDir = configDir;
    config.outputDir = outputDir;
    config.collectionInterval = interval;
    config.enableEncryption = true;
    config.maxDataSizeMB = 1024;
    config.retentionDays = 30;
    
    try {
        // 创建采集器
        DataCollector collector(config);
        
        // 启动采集
        if (!collector.start()) {
            LOG_ERROR("Failed to start collector");
            return 1;
        }
        
        LOG_INFO("Collector started successfully");
        
        // 主循环
        while (g_running) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            
            // 检查采集器状态
            if (!collector.isRunning()) {
                LOG_ERROR("Collector stopped unexpectedly");
                break;
            }
        }
        
        // 停止采集
        collector.stop();
        LOG_INFO("Collector stopped");
        
    } catch (const std::exception& e) {
        LOG_ERROR("Exception occurred: {}", e.what());
        return 1;
    }
    
    LOG_INFO("AppleDataHarvester shutting down");
    return 0;
}
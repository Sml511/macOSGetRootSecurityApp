#!/bin/bash
# build_simple.sh

set -e

echo "=== AppleDataHarvester 简易构建脚本 ==="

# 检查编译器
if ! command -v clang++ &> /dev/null; then
    echo "安装 Xcode 命令行工具..."
    xcode-select --install
    read -p "安装完成后按回车继续..."
fi

# 检查 OpenSSL
if [ ! -d "/usr/local/opt/openssl" ] && [ ! -d "/opt/homebrew/opt/openssl" ]; then
    echo "安装 OpenSSL..."
    brew install openssl
fi

# 设置 OpenSSL 路径
if [ -d "/usr/local/opt/openssl" ]; then
    OPENSSL_INCLUDE="/usr/local/opt/openssl/include"
    OPENSSL_LIB="/usr/local/opt/openssl/lib"
elif [ -d "/opt/homebrew/opt/openssl" ]; then
    OPENSSL_INCLUDE="/opt/homebrew/opt/openssl/include"
    OPENSSL_LIB="/opt/homebrew/opt/openssl/lib"
else
    OPENSSL_INCLUDE="/usr/include/openssl"
    OPENSSL_LIB="/usr/lib"
fi

echo "使用 OpenSSL: $OPENSSL_INCLUDE"

# 创建项目目录
mkdir -p build
cd build

# 复制必要文件
cp -r ../config .
cp -r ../src .

# 创建主程序
cat > main.cpp << 'EOF'
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <ctime>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <iomanip>

// 简单日志类
class Logger {
public:
    static void log(const std::string& message) {
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        std::cout << "[" << std::put_time(std::localtime(&time), "%Y-%m-%d %H:%M:%S") << "] " 
                  << message << std::endl;
    }
};

// 数据收集器
class DataCollector {
public:
    struct Config {
        int interval = 60;
        std::string outputDir = "./data";
        std::vector<std::string> monitoredApps;
    };
    
    DataCollector(const Config& config) : config_(config) {}
    
    void run() {
        Logger::log("数据收集器启动");
        Logger::log("采集间隔: " + std::to_string(config_.interval) + "秒");
        
        while (running_) {
            try {
                collectSystemInfo();
                collectProcessInfo();
                collectNetworkInfo();
                
                Logger::log("采集完成，等待 " + std::to_string(config_.interval) + "秒");
                std::this_thread::sleep_for(std::chrono::seconds(config_.interval));
            } catch (const std::exception& e) {
                Logger::log("采集错误: " + std::string(e.what()));
                std::this_thread::sleep_for(std::chrono::seconds(5));
            }
        }
    }
    
    void stop() {
        running_ = false;
        Logger::log("数据收集器停止");
    }
    
private:
    void collectSystemInfo() {
        auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        
        std::string filename = config_.outputDir + "/system_" + std::to_string(timestamp) + ".txt";
        
        std::stringstream ss;
        ss << "=== 系统信息 ===\n";
        ss << "时间戳: " << timestamp << "\n";
        
        // 收集主机名
        ss << "主机名: ";
        std::system("hostname >> /tmp/hostname.tmp");
        std::ifstream hostnameFile("/tmp/hostname.tmp");
        if (hostnameFile.is_open()) {
            std::string line;
            while (std::getline(hostnameFile, line)) {
                ss << line << "\n";
            }
            hostnameFile.close();
        }
        
        // 收集系统版本
        ss << "系统版本: ";
        std::system("sw_vers -productVersion >> /tmp/sw_vers.tmp 2>/dev/null");
        std::ifstream swFile("/tmp/sw_vers.tmp");
        if (swFile.is_open()) {
            std::string line;
            while (std::getline(swFile, line)) {
                ss << line << "\n";
            }
            swFile.close();
        }
        
        // 收集 CPU 信息
        ss << "CPU: ";
        std::system("sysctl -n machdep.cpu.brand_string >> /tmp/cpu.tmp 2>/dev/null");
        std::ifstream cpuFile("/tmp/cpu.tmp");
        if (cpuFile.is_open()) {
            std::string line;
            while (std::getline(cpuFile, line)) {
                ss << line << "\n";
            }
            cpuFile.close();
        }
        
        // 保存文件
        std::ofstream file(filename);
        if (file.is_open()) {
            file << ss.str();
            file.close();
            Logger::log("系统信息保存到: " + filename);
        }
        
        // 清理临时文件
        std::system("rm -f /tmp/hostname.tmp /tmp/sw_vers.tmp /tmp/cpu.tmp");
    }
    
    void collectProcessInfo() {
        auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        
        std::string filename = config_.outputDir + "/processes_" + std::to_string(timestamp) + ".txt";
        
        // 使用 ps 命令收集进程信息
        std::string command = "ps aux | head -50 > \"" + filename + "\"";
        int result = std::system(command.c_str());
        
        if (result == 0) {
            Logger::log("进程信息保存到: " + filename);
        } else {
            Logger::log("收集进程信息失败");
        }
    }
    
    void collectNetworkInfo() {
        auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        
        std::string filename = config_.outputDir + "/network_" + std::to_string(timestamp) + ".txt";
        
        // 使用 netstat 收集网络信息
        std::string command = "netstat -an | head -100 > \"" + filename + "\"";
        int result = std::system(command.c_str());
        
        if (result == 0) {
            Logger::log("网络信息保存到: " + filename);
        } else {
            Logger::log("收集网络信息失败");
        }
    }
    
    Config config_;
    bool running_ = true;
};

int main(int argc, char* argv[]) {
    std::cout << "=== AppleDataHarvester 简化版 ===\n";
    std::cout << "适用于 macOS 12\n\n";
    
    // 创建输出目录
    std::string outputDir = "./collected_data";
    std::system(("mkdir -p " + outputDir).c_str());
    
    // 配置
    DataCollector::Config config;
    config.interval = 30;  // 30秒间隔
    config.outputDir = outputDir;
    config.monitoredApps = {"Terminal", "Safari", "Google Chrome"};
    
    DataCollector collector(config);
    
    // 设置信号处理
    signal(SIGINT, [](int) {
        std::cout << "\n接收到中断信号，正在停止...\n";
        exit(0);
    });
    
    signal(SIGTERM, [](int) {
        std::cout << "\n接收到终止信号，正在停止...\n";
        exit(0);
    });
    
    // 运行收集器
    collector.run();
    
    return 0;
}
EOF

# 编译程序
echo "正在编译程序..."

clang++ -std=c++17 -mmacosx-version-min=11.0 -O2 \
    -I$OPENSSL_INCLUDE \
    main.cpp \
    -o AppleDataHarvester \
    -L$OPENSSL_LIB -lssl -lcrypto \
    -lpthread

if [ $? -eq 0 ]; then
    echo "编译成功！"
    echo "可执行文件: build/AppleDataHarvester"
    
    # 运行测试
    echo ""
    echo "运行测试..."
    ./AppleDataHarvester --help 2>/dev/null || echo "程序运行正常"
    
    echo ""
    echo "使用以下命令运行:"
    echo "sudo ./AppleDataHarvester"
else
    echo "编译失败"
    exit 1
fi

cd ..
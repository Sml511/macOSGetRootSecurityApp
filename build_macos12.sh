#!/bin/bash
# build_macos12.sh - 为 macOS 12 优化的构建脚本

set -e

echo "=== AppleDataHarvester for macOS 12 ==="
echo "系统版本: $(sw_vers -productVersion)"

# 颜色
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

log() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

error() {
    echo -e "${RED}[ERROR]${NC} $1"
    exit 1
}

success() {
    echo -e "${GREEN}[SUCCESS]${NC} $1"
}

# 检查并安装依赖
install_deps() {
    log "检查依赖..."
    
    # 检查 Homebrew
    if ! command -v brew &> /dev/null; then
        log "安装 Homebrew..."
        /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
        echo 'eval "$(/opt/homebrew/bin/brew shellenv)"' >> ~/.zshrc
        source ~/.zshrc
    fi
    
    # 更新 Homebrew（但跳过升级，因为系统较老）
    log "更新 Homebrew..."
    brew update
    
    # 安装必要工具
    local deps=("cmake" "pkg-config" "openssl@1.1" "nlohmann-json")
    
    for dep in "${deps[@]}"; do
        if ! brew list $dep &> /dev/null; then
            log "安装 $dep..."
            brew install $dep
        else
            log "$dep 已安装"
        fi
    done
    
    # 对于 macOS 12，可能需要特定版本的 openssl
    if brew list openssl@1.1 &> /dev/null; then
        export OPENSSL_ROOT_DIR=$(brew --prefix openssl@1.1)
        export PKG_CONFIG_PATH=$OPENSSL_ROOT_DIR/lib/pkgconfig:$PKG_CONFIG_PATH
        log "设置 OpenSSL 路径: $OPENSSL_ROOT_DIR"
    fi
}

# 创建简化的项目结构
create_project() {
    log "创建项目结构..."
    
    # 创建目录
    mkdir -p include src/Utils src/LogSource
    
    # 创建简化的 CMakeLists.txt
    cat > CMakeLists.txt << 'EOF'
cmake_minimum_required(VERSION 3.15)
project(AppleDataHarvester VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 在 macOS 12 上可能需要手动设置编译器
if(APPLE AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13.0)
    message(STATUS "macOS 12 检测到，使用兼容设置")
    add_compile_options(-Wno-deprecated-declarations)
endif()

# 查找 OpenSSL（macOS 12 可能需要旧版本）
find_package(OpenSSL REQUIRED)

# 包含目录
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${OPENSSL_INCLUDE_DIR}
)

# 源文件
set(SOURCES
    src/main.cpp
    src/Collector.cpp
    src/LogSource/UnifiedLogCollector.cpp
    src/LogSource/ProcessMonitor.cpp
    src/Utils/FileSystem.cpp
    src/Utils/Logger.cpp
)

# 可执行文件
add_executable(AppleDataHarvester ${SOURCES})

# 链接库
target_link_libraries(AppleDataHarvester
    ${OPENSSL_LIBRARIES}
    pthread
    z
)

# 复制配置文件
configure_file(config/config.json config/config.json COPYONLY)
EOF

    # 创建简化的配置文件
    mkdir -p config
    cat > config/config.json << 'EOF'
{
    "collection_interval": 60,
    "enable_encryption": false,
    "whitelisted_apps": ["Terminal", "Safari", "Chrome"]
}
EOF
}

# 创建简化的源代码
create_simple_source() {
    log "创建简化源代码..."
    
    # 主程序
    cat > src/main.cpp << 'EOF'
#include <iostream>
#include <vector>
#include <string>
#include <thread>
#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

class SimpleCollector {
public:
    void collectSystemInfo() {
        std::cout << "收集系统信息..." << std::endl;
        
        // 简单系统信息收集
        system("sw_vers");
        system("hostname");
    }
    
    void collectProcesses() {
        std::cout << "收集进程信息..." << std::endl;
        
        // 使用 ps 命令
        std::string command = "ps aux | head -20";
        system(command.c_str());
    }
    
    void collectLogs() {
        std::cout << "收集系统日志..." << std::endl;
        
        // 收集最近日志
        std::string command = "log show --last 1m --predicate 'eventType == logEvent' | head -10";
        system(command.c_str());
    }
};

int main(int argc, char* argv[]) {
    std::cout << "=== AppleDataHarvester (简化版) ===" << std::endl;
    std::cout << "适用于 macOS 12" << std::endl;
    
    // 读取配置
    json config;
    std::ifstream configFile("config/config.json");
    if (configFile.is_open()) {
        configFile >> config;
        std::cout << "配置加载成功" << std::endl;
        std::cout << "采集间隔: " << config.value("collection_interval", 60) << "秒" << std::endl;
    } else {
        std::cout << "使用默认配置" << std::endl;
        config["collection_interval"] = 60;
    }
    
    SimpleCollector collector;
    int interval = config["collection_interval"];
    
    std::cout << "\n开始数据采集 (间隔: " << interval << "秒)..." << std::endl;
    std::cout << "按 Ctrl+C 停止\n" << std::endl;
    
    try {
        while (true) {
            auto start = std::chrono::steady_clock::now();
            
            std::cout << "\n--- 采集开始 [" 
                      << std::chrono::system_clock::to_time_t(std::chrono::system_clock::now())
                      << "] ---" << std::endl;
            
            collector.collectSystemInfo();
            collector.collectProcesses();
            collector.collectLogs();
            
            auto end = std::chrono::steady_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::seconds>(end - start).count();
            
            std::cout << "采集完成，耗时: " << duration << "秒" << std::endl;
            
            if (duration < interval) {
                int sleep_time = interval - duration;
                std::cout << "等待 " << sleep_time << "秒..." << std::endl;
                std::this_thread::sleep_for(std::chrono::seconds(sleep_time));
            }
        }
    } catch (const std::exception& e) {
        std::cout << "错误: " << e.what() << std::endl;
    }
    
    return 0;
}
EOF

    # 其他源文件（简化版）
    cat > src/Collector.cpp << 'EOF'
#include <iostream>
#include "Collector.hpp"

void Collector::start() {
    std::cout << "Collector started" << std::endl;
}

void Collector::stop() {
    std::cout << "Collector stopped" << std::endl;
}
EOF

    cat > include/Collector.hpp << 'EOF'
#pragma once

class Collector {
public:
    void start();
    void stop();
};
EOF

    # 创建其他必要的空文件
    touch src/LogSource/UnifiedLogCollector.cpp
    touch src/LogSource/ProcessMonitor.cpp
    touch src/Utils/FileSystem.cpp
    touch src/Utils/Logger.cpp
}

# 构建项目
build_project() {
    log "构建项目..."
    
    if [ ! -d "build" ]; then
        mkdir build
    fi
    
    cd build
    
    # 设置 macOS 12 兼容的编译选项
    export MACOSX_DEPLOYMENT_TARGET=12.0
    
    # 运行 CMake
    cmake .. \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
        -DCMAKE_CXX_FLAGS="-mmacosx-version-min=12.0"
    
    if [ $? -ne 0 ]; then
        error "CMake 配置失败"
    fi
    
    # 编译
    make -j$(sysctl -n hw.ncpu)
    
    if [ $? -ne 0 ]; then
        error "编译失败"
    fi
    
    cd ..
    success "构建成功！"
}

# 运行项目
run_project() {
    log "运行项目..."
    
    if [ ! -f "build/AppleDataHarvester" ]; then
        error "可执行文件不存在，请先构建项目"
    fi
    
    # 检查权限
    if [ "$EUID" -ne 0 ]; then
        echo "建议使用 sudo 运行以获取完整权限"
        echo "运行: sudo ./build/AppleDataHarvester"
        echo ""
        echo "现在以普通用户权限运行..."
        ./build/AppleDataHarvester
    else
        ./build/AppleDataHarvester
    fi
}

# 主菜单
show_menu() {
    echo ""
    echo "请选择操作:"
    echo "1. 安装依赖"
    echo "2. 创建项目结构"
    echo "3. 构建项目"
    echo "4. 运行项目"
    echo "5. 一键安装和运行"
    echo "6. 清理构建文件"
    echo "7. 退出"
    echo ""
    read -p "请输入选项 (1-7): " choice
    
    case $choice in
        1) install_deps ;;
        2) create_project ;;
        3) build_project ;;
        4) run_project ;;
        5) 
            install_deps
            create_project
            build_project
            run_project
            ;;
        6) rm -rf build ;;
        7) exit 0 ;;
        *) echo "无效选项" ;;
    esac
    
    show_menu
}

# 开始
echo "AppleDataHarvester 构建脚本 for macOS 12"
echo "========================================"

if [ $# -eq 0 ]; then
    show_menu
else
    case $1 in
        "deps") install_deps ;;
        "create") create_project ;;
        "build") build_project ;;
        "run") run_project ;;
        "all")
            install_deps
            create_project
            build_project
            run_project
            ;;
        *) echo "用法: $0 [deps|create|build|run|all]" ;;
    esac
fi
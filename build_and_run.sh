#!/bin/bash

# AppleDataHarvester 构建和运行脚本
# 作者: Your Name
# 版本: 1.0

set -e  # 遇到错误时退出

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# 日志函数
log_info() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

log_success() {
    echo -e "${GREEN}[SUCCESS]${NC} $1"
}

log_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

log_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# 检查命令是否存在
check_command() {
    if ! command -v $1 &> /dev/null; then
        log_error "命令 '$1' 未找到，请先安装"
        return 1
    fi
    return 0
}

# 安装依赖
install_dependencies() {
    log_info "检查并安装依赖..."
    
    # 检查是否安装了 Homebrew
    if ! command -v brew &> /dev/null; then
        log_warning "Homebrew 未安装，正在安装..."
        /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
    fi
    
    # 安装 CMake
    if ! command -v cmake &> /dev/null; then
        log_info "正在安装 CMake..."
        brew install cmake
    fi
    
    # 安装 OpenSSL
    if ! brew list openssl &> /dev/null; then
        log_info "正在安装 OpenSSL..."
        brew install openssl
    fi
    
    # 安装 nlohmann-json
    if ! brew list nlohmann-json &> /dev/null; then
        log_info "正在安装 nlohmann-json..."
        brew install nlohmann-json
    fi
    
    # 安装 pkg-config
    if ! command -v pkg-config &> /dev/null; then
        log_info "正在安装 pkg-config..."
        brew install pkg-config
    fi
    
    log_success "依赖安装完成"
}

# 构建项目
build_project() {
    local build_type=$1
    local build_dir=$2
    
    log_info "开始构建项目 (${build_type})..."
    
    # 创建构建目录
    if [ ! -d "$build_dir" ]; then
        mkdir -p "$build_dir"
    fi
    
    cd "$build_dir"
    
    # 运行 CMake
    if [ "$build_type" = "Debug" ]; then
        cmake .. -DCMAKE_BUILD_TYPE=Debug \
                -DCMAKE_CXX_FLAGS_DEBUG="-g -O0" \
                -DCMAKE_PREFIX_PATH="$(brew --prefix openssl);$(brew --prefix nlohmann-json)"
    else
        cmake .. -DCMAKE_BUILD_TYPE=Release \
                -DCMAKE_PREFIX_PATH="$(brew --prefix openssl);$(brew --prefix nlohmann-json)"
    fi
    
    if [ $? -ne 0 ]; then
        log_error "CMake 配置失败"
        cd ..
        return 1
    fi
    
    # 获取 CPU 核心数
    local cpu_cores=$(sysctl -n hw.ncpu)
    log_info "使用 $cpu_cores 个核心进行编译..."
    
    # 编译
    make -j$cpu_cores
    
    if [ $? -ne 0 ]; then
        log_error "编译失败"
        cd ..
        return 1
    fi
    
    cd ..
    log_success "项目构建完成"
}

# 运行项目
run_project() {
    local build_dir=$1
    local config_dir=$2
    local output_dir=$3
    
    log_info "准备运行程序..."
    
    # 检查可执行文件
    local executable="$build_dir/AppleDataHarvester"
    if [ ! -f "$executable" ]; then
        log_error "可执行文件不存在: $executable"
        return 1
    fi
    
    # 创建配置目录
    if [ ! -d "$config_dir" ]; then
        log_info "创建配置目录: $config_dir"
        mkdir -p "$config_dir"
    fi
    
    # 创建输出目录
    if [ ! -d "$output_dir" ]; then
        log_info "创建输出目录: $output_dir"
        mkdir -p "$output_dir"
    fi
    
    # 复制配置文件（如果不存在）
    if [ ! -f "$config_dir/config.json" ]; then
        if [ -f "config/config.json" ]; then
            log_info "复制配置文件到: $config_dir"
            cp config/config.json "$config_dir/"
        else
            log_warning "配置文件不存在，将使用默认配置"
        fi
    fi
    
    # 设置可执行权限
    chmod +x "$executable"
    
    log_info "启动数据采集器..."
    log_info "配置目录: $config_dir"
    log_info "输出目录: $output_dir"
    echo ""
    
    # 运行程序
    "$executable" -c "$config_dir" -o "$output_dir"
}

# 清理构建
clean_project() {
    local build_dir=$1
    
    log_info "清理构建文件..."
    
    if [ -d "$build_dir" ]; then
        rm -rf "$build_dir"
        log_success "清理完成: $build_dir"
    else
        log_warning "构建目录不存在: $build_dir"
    fi
}

# 测试项目
test_project() {
    local build_dir=$1
    
    log_info "运行测试..."
    
    # 这里可以添加测试逻辑
    # 例如：运行单元测试或简单功能测试
    
    log_success "测试完成"
}

# 显示帮助
show_help() {
    echo "AppleDataHarvester 构建和运行脚本"
    echo ""
    echo "用法: $0 [选项]"
    echo ""
    echo "选项:"
    echo "  build [type]     构建项目 (Debug/Release，默认: Release)"
    echo "  run             运行项目"
    echo "  build-run       构建并运行"
    echo "  clean           清理构建文件"
    echo "  test            运行测试"
    echo "  deps            安装依赖"
    echo "  all             安装依赖、构建并运行"
    echo "  help            显示此帮助信息"
    echo ""
    echo "示例:"
    echo "  $0 build Debug      # 构建 Debug 版本"
    echo "  $0 run              # 运行程序"
    echo "  $0 all              # 安装依赖、构建并运行"
}

# 主函数
main() {
    local action=${1:-"help"}
    local build_type=${2:-"Release"}
    local build_dir="build"
    local config_dir="config"
    local output_dir="collected_data"
    
    case $action in
        "build")
            install_dependencies
            build_project "$build_type" "$build_dir"
            ;;
        "run")
            run_project "$build_dir" "$config_dir" "$output_dir"
            ;;
        "build-run")
            install_dependencies
            build_project "$build_type" "$build_dir"
            if [ $? -eq 0 ]; then
                run_project "$build_dir" "$config_dir" "$output_dir"
            fi
            ;;
        "clean")
            clean_project "$build_dir"
            ;;
        "test")
            test_project "$build_dir"
            ;;
        "deps")
            install_dependencies
            ;;
        "all")
            install_dependencies
            build_project "$build_type" "$build_dir"
            if [ $? -eq 0 ]; then
                run_project "$build_dir" "$config_dir" "$output_dir"
            fi
            ;;
        "help"|*)
            show_help
            ;;
    esac
}

# 运行主函数
main "$@"
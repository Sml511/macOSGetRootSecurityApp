#!/bin/bash
# website_monitor.sh - 基于 AppleDataHarvester 的网站监控脚本

set -e

# 配置文件
CONFIG_FILE="./config/websites.json"
HARVESTER_DATA_DIR="./collected_data"  # AppleDataHarvester 输出目录
WEBSITE_DATA_DIR="./website_data"
LOG_FILE="./logs/website_monitor.log"
PID_FILE="./website_monitor.pid"

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[0;33m'
BLUE='\033[0;34m'
NC='\033[0m'

# 日志函数
log() {
    echo -e "${BLUE}[$(date '+%Y-%m-%d %H:%M:%S')]${NC} $1" | tee -a "$LOG_FILE"
}

error() {
    echo -e "${RED}[ERROR]${NC} $1" | tee -a "$LOG_FILE"
    exit 1
}

# 检查 AppleDataHarvester 是否在运行
check_harvester_running() {
    if ! pgrep -f "AppleDataHarvester" > /dev/null; then
        log "AppleDataHarvester 未运行，正在启动..."
        
        # 检查 AppleDataHarvester 可执行文件
        if [ -f "./build/AppleDataHarvester" ]; then
            sudo ./build/AppleDataHarvester -d &
            sleep 5
        elif [ -f "/usr/local/bin/AppleDataHarvester" ]; then
            sudo AppleDataHarvester -d &
            sleep 5
        else
            error "未找到 AppleDataHarvester 可执行文件"
        fi
        
        # 再次检查
        if ! pgrep -f "AppleDataHarvester" > /dev/null; then
            error "无法启动 AppleDataHarvester"
        fi
    fi
    log "AppleDataHarvester 正在运行"
}

# 解析网络连接数据
parse_network_connections() {
    local latest_file=$(find "$HARVESTER_DATA_DIR" -name "collection_*.json" -type f | sort -r | head -1)
    
    if [ -z "$latest_file" ]; then
        log "未找到 AppleDataHarvester 数据文件"
        return 1
    fi
    
    log "正在分析网络数据: $(basename $latest_file)"
    
    # 提取网络连接信息
    local temp_file="/tmp/network_connections_$$.json"
    
    # 使用 jq 解析 JSON
    if command -v jq > /dev/null; then
        jq '.network_connections[] | select(.remote_address | test("^[0-9]")) | {local: .local_address, remote: .remote_address, port: .remote_port, state: .state}' "$latest_file" > "$temp_file"
        
        # 提取网站连接
        while IFS= read -r line; do
            local remote_ip=$(echo "$line" | jq -r '.remote')
            local port=$(echo "$line" | jq -r '.port')
            
            if [[ ! "$remote_ip" =~ ^(127\.|10\.|172\.1[6-9]\.|172\.2[0-9]\.|172\.3[0-1]\.|192\.168\.) ]]; then
                # 尝试解析域名
                local domain=$(nslookup "$remote_ip" 2>/dev/null | grep "name =" | awk '{print $NF}' | sed 's/\.$//')
                
                if [ -n "$domain" ]; then
                    echo "$domain:$port"
                fi
            fi
        done < "$temp_file"
        
        rm -f "$temp_file"
    else
        log "未安装 jq，使用简单解析"
        grep -o '"remote_address":"[^"]*"' "$latest_file" | sed 's/"remote_address":"//g' | sed 's/"//g'
    fi
}

# 监控特定网站
monitor_website() {
    local url=$1
    local name=$2
    local interval=$3
    
    log "开始监控网站: $name ($url)"
    
    while true; do
        local timestamp=$(date +%s)
        local output_file="$WEBSITE_DATA_DIR/${name}_${timestamp}.txt"
        
        # 检查网站状态
        check_website "$url" "$name" "$output_file"
        
        # 检查 AppleDataHarvester 是否捕获到该网站的连接
        check_website_connections "$url" "$name"
        
        sleep "$interval"
    done
}

# 检查网站状态
check_website() {
    local url=$1
    local name=$2
    local output_file=$3
    
    {
        echo "=== 网站检查报告 ==="
        echo "网站名称: $name"
        echo "URL: $url"
        echo "检查时间: $(date)"
        echo ""
        
        # 使用 curl 检查网站
        echo "--- HTTP 状态 ---"
        curl -s -I -L --max-time 10 "$url" 2>/dev/null | head -20
        
        echo ""
        echo "--- 页面标题 ---"
        curl -s -L --max-time 10 "$url" 2>/dev/null | grep -o '<title>[^<]*</title>' | sed 's/<title>//;s/<\/title>//'
        
        echo ""
        echo "--- DNS 信息 ---"
        local domain=$(echo "$url" | sed -E 's#^https?://##;s#/.*##')
        dig "$domain" +short 2>/dev/null || nslookup "$domain" 2>/dev/null
        
        echo ""
        echo "--- SSL 证书信息 ---"
        echo "$url" | sed -E 's#^https?://##;s#/.*##' | xargs -I {} openssl s_client -connect {}:443 -servername {} 2>/dev/null | openssl x509 -noout -dates 2>/dev/null || echo "SSL 检查失败"
        
    } > "$output_file"
    
    log "网站检查完成: $name -> $(basename $output_file)"
}

# 检查网站连接
check_website_connections() {
    local url=$1
    local name=$2
    local domain=$(echo "$url" | sed -E 's#^https?://##;s#/.*##')
    
    # 从最新网络数据中查找该域名的连接
    local latest_file=$(find "$HARVESTER_DATA_DIR" -name "collection_*.json" -type f | sort -r | head -1)
    
    if [ -n "$latest_file" ]; then
        # 查找与该域名相关的进程
        local connections_file="$WEBSITE_DATA_DIR/${name}_connections_$(date +%s).txt"
        
        {
            echo "=== 网站连接分析 ==="
            echo "网站: $name ($domain)"
            echo "分析时间: $(date)"
            echo ""
            
            # 查找相关进程
            echo "--- 可能相关的进程 ---"
            if command -v jq > /dev/null; then
                jq -r '.processes[] | select(.command | contains("'"$domain"'") or contains("curl") or contains("wget") or contains("safari") or contains("chrome")) | "PID: \(.pid), 进程: \(.name), 命令: \(.command | .[0:50])"' "$latest_file" 2>/dev/null
            fi
            
            echo ""
            echo "--- 网络连接 ---"
            # 查找网络连接
            if ps aux | grep -i "$domain" | grep -v grep; then
                echo "发现与 $domain 相关的进程"
            fi
            
            # 检查当前连接
            if command -v lsof > /dev/null; then
                lsof -i @$domain 2>/dev/null || echo "未找到当前连接"
            fi
            
        } > "$connections_file"
        
        log "连接分析完成: $name"
    fi
}

# 生成报告
generate_report() {
    local report_file="./reports/website_report_$(date +%Y%m%d_%H%M%S).html"
    
    mkdir -p "./reports"
    
    cat > "$report_file" << EOF
<!DOCTYPE html>
<html>
<head>
    <title>网站监控报告</title>
    <style>
        body { font-family: Arial, sans-serif; margin: 20px; }
        .header { background: #333; color: white; padding: 10px; }
        .website { border: 1px solid #ddd; margin: 10px 0; padding: 10px; }
        .success { background: #d4edda; }
        .warning { background: #fff3cd; }
        .error { background: #f8d7da; }
        table { border-collapse: collapse; width: 100%; }
        th, td { border: 1px solid #ddd; padding: 8px; text-align: left; }
        th { background-color: #f2f2f2; }
    </style>
</head>
<body>
    <div class="header">
        <h1>网站监控报告</h1>
        <p>生成时间: $(date)</p>
    </div>
    
    <h2>监控的网站</h2>
EOF
    
    # 读取配置文件
    if [ -f "$CONFIG_FILE" ]; then
        while read -r line; do
            if [[ "$line" =~ \"name\":\"([^\"]+)\".*\"url\":\"([^\"]+)\".*\"interval\":([0-9]+) ]]; then
                local name="${BASH_REMATCH[1]}"
                local url="${BASH_REMATCH[2]}"
                local interval="${BASH_REMATCH[3]}"
                
                cat >> "$report_file" << EOF
    <div class="website">
        <h3>$name</h3>
        <p>URL: <a href="$url" target="_blank">$url</a></p>
        <p>检查间隔: ${interval}秒</p>
        <p>最后检查: $(stat -f "%Sm" "$WEBSITE_DATA_DIR/${name}_*.txt" 2>/dev/null | tail -1 || echo "未检查")</p>
    </div>
EOF
            fi
        done < "$CONFIG_FILE"
    fi
    
    cat >> "$report_file" << EOF
    
    <h2>系统网络状态</h2>
    <table>
        <tr>
            <th>时间</th>
            <th>活跃连接</th>
            <th>网站连接</th>
            <th>状态</th>
        </tr>
EOF
    
    # 添加网络状态
    if command -v netstat > /dev/null; then
        local active_connections=$(netstat -an | grep ESTABLISHED | wc -l)
        cat >> "$report_file" << EOF
        <tr>
            <td>$(date)</td>
            <td>$active_connections</td>
            <td>$(grep -r "website" "$WEBSITE_DATA_DIR" | wc -l)</td>
            <td>正常</td>
        </tr>
EOF
    fi
    
    cat >> "$report_file" << EOF
    </table>
    
    <h2>最近的活动</h2>
    <pre>
EOF
    
    # 添加最近的日志
    tail -20 "$LOG_FILE" 2>/dev/null >> "$report_file"
    
    cat >> "$report_file" << EOF
    </pre>
</body>
</html>
EOF
    
    log "报告生成完成: $report_file"
    echo "报告文件: file://$(pwd)/$report_file"
}

# 守护进程模式
run_daemon() {
    log "启动网站监控守护进程 (PID: $$)"
    echo $$ > "$PID_FILE"
    
    # 设置退出清理
    trap cleanup EXIT
    
    # 检查 AppleDataHarvester
    check_harvester_running
    
    # 读取配置文件
    if [ ! -f "$CONFIG_FILE" ]; then
        create_default_config
    fi
    
    # 创建数据目录
    mkdir -p "$WEBSITE_DATA_DIR"
    mkdir -p "$(dirname "$LOG_FILE")"
    
    log "开始监控网站..."
    
    # 解析配置文件并启动监控
    while read -r line; do
        if [[ "$line" =~ \"name\":\"([^\"]+)\".*\"url\":\"([^\"]+)\".*\"interval\":([0-9]+) ]]; then
            local name="${BASH_REMATCH[1]}"
            local url="${BASH_REMATCH[2]}"
            local interval="${BASH_REMATCH[3]}"
            
            # 在后台启动监控
            monitor_website "$url" "$name" "$interval" &
        fi
    done < <(grep -v '^//' "$CONFIG_FILE" | tr -d ' ' | tr '\n' ' ')
    
    # 主循环
    while true; do
        # 每小时生成一次报告
        if [ $(date +%M) -eq 0 ]; then
            generate_report
        fi
        
        # 检查 AppleDataHarvester 状态
        if ! pgrep -f "AppleDataHarvester" > /dev/null; then
            log "AppleDataHarvester 停止，尝试重启..."
            check_harvester_running
        fi
        
        sleep 60
    done
}

# 清理函数
cleanup() {
    log "正在清理..."
    kill $(jobs -p) 2>/dev/null || true
    rm -f "$PID_FILE"
    log "监控停止"
    exit 0
}

# 创建默认配置
create_default_config() {
    cat > "$CONFIG_FILE" << EOF
{
    "websites": [
        {
            "name": "Google",
            "url": "https://www.google.com",
            "interval": 300,
            "check_ssl": true,
            "check_dns": true
        },
        {
            "name": "GitHub",
            "url": "https://github.com",
            "interval": 600,
            "check_ssl": true,
            "check_dns": true
        },
        {
            "name": "Apple",
            "url": "https://www.apple.com",
            "interval": 900,
            "check_ssl": true,
            "check_dns": true
        }
    ],
    "settings": {
        "harvester_data_dir": "./collected_data",
        "output_dir": "./website_data",
        "log_level": "INFO",
        "generate_reports": true,
        "report_interval": 3600
    }
}
EOF
    log "创建默认配置文件: $CONFIG_FILE"
}

# 显示帮助
show_help() {
    echo "网站数据收集器 - 基于 AppleDataHarvester"
    echo ""
    echo "用法: $0 [选项]"
    echo ""
    echo "选项:"
    echo "  start       启动守护进程"
    echo "  stop        停止守护进程"
    echo "  status      显示状态"
    echo "  monitor <url> <name> <interval>  监控单个网站"
    echo "  report      生成报告"
    echo "  config      编辑配置"
    echo "  help        显示此帮助"
    echo ""
    echo "示例:"
    echo "  $0 start                    # 启动监控"
    echo "  $0 monitor https://example.com \"Example\" 60"
    echo "  $0 report                   # 生成HTML报告"
}

# 主函数
main() {
    local action=${1:-"help"}
    
    case "$action" in
        "start")
            run_daemon
            ;;
        "stop")
            if [ -f "$PID_FILE" ]; then
                local pid=$(cat "$PID_FILE")
                kill "$pid" 2>/dev/null && log "已发送停止信号" || error "无法停止进程"
                rm -f "$PID_FILE"
            else
                error "未找到PID文件"
            fi
            ;;
        "status")
            if [ -f "$PID_FILE" ] && kill -0 $(cat "$PID_FILE") 2>/dev/null; then
                log "监控正在运行 (PID: $(cat $PID_FILE))"
                ps aux | grep "website_monitor" | grep -v grep
            else
                log "监控未运行"
            fi
            
            if pgrep -f "AppleDataHarvester" > /dev/null; then
                log "AppleDataHarvester 正在运行"
            else
                log "AppleDataHarvester 未运行"
            fi
            ;;
        "monitor")
            if [ $# -lt 4 ]; then
                error "用法: $0 monitor <url> <name> <interval>"
            fi
            check_harvester_running
            mkdir -p "$WEBSITE_DATA_DIR"
            monitor_website "$2" "$3" "$4"
            ;;
        "report")
            generate_report
            ;;
        "config")
            ${EDITOR:-vim} "$CONFIG_FILE"
            ;;
        "help")
            show_help
            ;;
        *)
            error "未知操作: $action"
            ;;
    esac
}

# 运行主函数
main "$@"
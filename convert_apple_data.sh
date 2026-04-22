#!/bin/bash
# convert_apple_data.sh - 将AppleDataHarvester数据转换为训练格式

set -e

echo "=== AppleDataHarvester 数据转换工具 ==="
echo "将JSON数据转换为CSV/TFRecord格式"
echo ""

# 配置
INPUT_DIR="./collected_data"
OUTPUT_DIR="./training_data"
LOG_FILE="./logs/conversion_$(date +%Y%m%d_%H%M%S).log"

# 创建目录
mkdir -p "$OUTPUT_DIR"
mkdir -p "$(dirname "$LOG_FILE")"

# 日志函数
log() {
    echo "[$(date '+%Y-%m-%d %H:%M:%S')] $1" | tee -a "$LOG_FILE"
}

error() {
    echo "[ERROR] $1" | tee -a "$LOG_FILE"
    exit 1
}

# 检查依赖
check_dependencies() {
    log "检查依赖..."
    
    # 检查jq
    if ! command -v jq > /dev/null; then
        error "需要安装 jq: brew install jq"
    fi
    log "✓ jq 已安装"
    
    # 检查Python
    if ! command -v python3 > /dev/null; then
        error "需要安装 Python3"
    fi
    log "✓ Python3 已安装"
    
    # 检查Python包
    if ! python3 -c "import pandas" 2>/dev/null; then
        log "安装 pandas..."
        pip3 install pandas numpy
    fi
    log "✓ Python依赖已满足"
}

# 查找最新数据文件
find_latest_data() {
    local latest_file=$(find "$INPUT_DIR" -name "collection_*.json" -type f | sort -r | head -1)
    
    if [ -z "$latest_file" ]; then
        error "未找到数据文件，请确保AppleDataHarvester正在运行"
    fi
    
    echo "$latest_file"
}

# 转换为CSV格式
convert_to_csv() {
    local input_file=$1
    local output_prefix="$OUTPUT_DIR/apple_data"
    
    log "开始转换: $(basename $input_file)"
    
    # 1. 提取系统信息
    log "提取系统信息..."
    python3 << EOF
import json
import pandas as pd
import sys

with open('$input_file', 'r') as f:
    data = json.load(f)

# 提取系统信息
system_info = []
if 'system_info' in data:
    system_info.append({
        'timestamp': data['system_info'].get('timestamp', ''),
        'hostname': data['system_info'].get('hostname', ''),
        'os_version': data['system_info'].get('os_version', '')
    })

if system_info:
    df = pd.DataFrame(system_info)
    df.to_csv('${output_prefix}_system.csv', index=False)
    print(f"系统信息保存到: ${output_prefix}_system.csv ({len(df)} 条记录)")

# 提取进程信息
processes = []
if 'processes' in data:
    for proc in data['processes']:
        processes.append({
            'pid': proc.get('pid', ''),
            'name': proc.get('name', ''),
            'cpu_percent': proc.get('cpu_percent', 0),
            'memory_percent': proc.get('memory_percent', 0),
            'user': proc.get('user', ''),
            'command': str(proc.get('command', ''))[:100]  # 截断长命令
        })

if processes:
    df = pd.DataFrame(processes)
    df.to_csv('${output_prefix}_processes.csv', index=False)
    print(f"进程信息保存到: ${output_prefix}_processes.csv ({len(df)} 条记录)")

# 提取网络连接
network = []
if 'network_connections' in data:
    for conn in data['network_connections']:
        network.append({
            'protocol': conn.get('protocol', ''),
            'local_address': conn.get('local_address', ''),
            'remote_address': conn.get('remote_address', ''),
            'local_port': conn.get('local_port', ''),
            'remote_port': conn.get('remote_port', ''),
            'state': conn.get('state', ''),
            'source': conn.get('source', '')
        })

if network:
    df = pd.DataFrame(network)
    df.to_csv('${output_prefix}_network.csv', index=False)
    print(f"网络连接保存到: ${output_prefix}_network.csv ({len(df)} 条记录)")

print("转换完成！")
EOF
}

# 转换为MNIST兼容格式
convert_to_mnist_format() {
    local input_file=$1
    local output_file="$OUTPUT_DIR/apple_mnist_data.csv"
    
    log "转换为MNIST兼容格式..."
    
    # 创建Python转换脚本
    cat > /tmp/convert_to_mnist.py << 'PYTHON_EOF'
import json
import pandas as pd
import numpy as np
import sys
import os

def extract_features_from_json(json_file):
    """从JSON文件中提取特征"""
    with open(json_file, 'r') as f:
        data = json.load(f)
    
    features = []
    labels = []
    
    # 特征1: 进程数量
    process_count = len(data.get('processes', []))
    
    # 特征2: 网络连接数量
    network_count = len(data.get('network_connections', []))
    
    # 特征3: 平均CPU使用率
    cpu_values = [p.get('cpu_percent', 0) for p in data.get('processes', [])]
    avg_cpu = np.mean(cpu_values) if cpu_values else 0
    
    # 特征4: 平均内存使用率
    mem_values = [p.get('memory_percent', 0) for p in data.get('processes', [])]
    avg_mem = np.mean(mem_values) if mem_values else 0
    
    # 特征5: 活动网络连接比例
    active_connections = sum(1 for conn in data.get('network_connections', []) 
                           if conn.get('state') in ['ESTABLISHED', 'LISTEN'])
    active_ratio = active_connections / max(network_count, 1)
    
    # 特征6: 用户进程比例
    user_processes = sum(1 for p in data.get('processes', []) 
                        if p.get('user') not in ['root', 'system'])
    user_ratio = user_processes / max(process_count, 1)
    
    # 特征7-36: 进程类型分布（简化）
    process_types = {
        'browser': 0, 'terminal': 0, 'editor': 0, 'media': 0,
        'system': 0, 'network': 0, 'other': 0
    }
    
    for proc in data.get('processes', []):
        name = str(proc.get('name', '')).lower()
        if any(browser in name for browser in ['safari', 'chrome', 'firefox']):
            process_types['browser'] += 1
        elif any(term in name for term in ['term', 'iterm', 'bash', 'zsh']):
            process_types['terminal'] += 1
        elif any(editor in name for editor in ['vim', 'code', 'editor', 'xcode']):
            process_types['editor'] += 1
        elif any(media in name for media in ['music', 'video', 'photo', 'quicktime']):
            process_types['media'] += 1
        elif any(sys in name for sys in ['kernel', 'system', 'launch', 'dock']):
            process_types['system'] += 1
        elif any(net in name for net in ['network', 'net', 'http', 'dns']):
            process_types['network'] += 1
        else:
            process_types['other'] += 1
    
    # 构建特征向量（28x28=784个特征，模拟MNIST）
    feature_vector = []
    
    # 基础特征（7个）
    base_features = [
        process_count / 100,          # 归一化到0-1
        network_count / 50,
        avg_cpu / 100,
        avg_mem / 100,
        active_ratio,
        user_ratio,
        sum(process_types.values()) / 100
    ]
    
    # 扩展为784维特征（模拟MNIST图像）
    for i in range(28):  # 28行
        row = []
        for j in range(28):  # 28列
            # 使用基础特征加上一些噪声
            idx = (i * 28 + j) % len(base_features)
            value = base_features[idx] + np.random.normal(0, 0.01)
            value = max(0, min(1, value))  # 限制在0-1之间
            row.append(value)
        feature_vector.extend(row)
    
    # 生成标签（模拟0-9分类）
    # 基于系统活动水平生成标签
    activity_score = avg_cpu * 0.3 + avg_mem * 0.3 + active_ratio * 0.4
    label = int(min(9, activity_score * 10))
    
    return feature_vector, label

def main():
    if len(sys.argv) < 2:
        print("用法: python convert_to_mnist.py <json文件> [输出文件]")
        sys.exit(1)
    
    json_file = sys.argv[1]
    output_file = sys.argv[2] if len(sys.argv) > 2 else "apple_mnist_data.csv"
    
    if not os.path.exists(json_file):
        print(f"错误: 文件不存在 {json_file}")
        sys.exit(1)
    
    print(f"处理文件: {json_file}")
    
    # 提取特征
    features, label = extract_features_from_json(json_file)
    
    # 创建DataFrame
    df = pd.DataFrame([features + [label]])
    
    # 保存为CSV
    df.to_csv(output_file, index=False, header=False)
    
    print(f"转换完成！数据保存到: {output_file}")
    print(f"特征维度: {len(features)}")
    print(f"标签: {label}")

if __name__ == "__main__":
    main()
PYTHON_EOF
    
    # 运行转换
    python3 /tmp/convert_to_mnist.py "$input_file" "$output_file"
    
    log "MNIST格式数据已保存到: $output_file"
    
    # 显示数据信息
    echo "数据预览:"
    head -n 3 "$output_file" | awk '{print "特征数量: " NF-1 ", 标签: " $NF}'
}

# 转换为TFRecord格式（TensorFlow）
convert_to_tfrecord() {
    local input_file=$1
    local output_file="$OUTPUT_DIR/apple_data.tfrecord"
    
    log "转换为TFRecord格式..."
    
    cat > /tmp/convert_to_tfrecord.py << 'PYTHON_EOF'
import json
import tensorflow as tf
import numpy as np
from typing import Dict, List

def create_tf_example(data: Dict) -> tf.train.Example:
    """创建TFRecord示例"""
    features = {}
    
    # 进程数量
    process_count = len(data.get('processes', []))
    features['process_count'] = tf.train.Feature(
        int64_list=tf.train.Int64List(value=[process_count])
    )
    
    # 网络连接数量
    network_count = len(data.get('network_connections', []))
    features['network_count'] = tf.train.Feature(
        int64_list=tf.train.Int64List(value=[network_count])
    )
    
    # CPU使用率特征
    cpu_values = [p.get('cpu_percent', 0) for p in data.get('processes', [])]
    avg_cpu = np.mean(cpu_values) if cpu_values else 0
    features['avg_cpu'] = tf.train.Feature(
        float_list=tf.train.FloatList(value=[avg_cpu])
    )
    
    # 内存使用率特征
    mem_values = [p.get('memory_percent', 0) for p in data.get('processes', [])]
    avg_mem = np.mean(mem_values) if mem_values else 0
    features['avg_mem'] = tf.train.Feature(
        float_list=tf.train.FloatList(value=[avg_mem])
    )
    
    # 活动连接比例
    active_connections = sum(1 for conn in data.get('network_connections', []) 
                           if conn.get('state') in ['ESTABLISHED', 'LISTEN'])
    active_ratio = active_connections / max(network_count, 1)
    features['active_ratio'] = tf.train.Feature(
        float_list=tf.train.FloatList(value=[active_ratio])
    )
    
    # 标签（根据活动水平）
    activity_score = avg_cpu * 0.3 + avg_mem * 0.3 + active_ratio * 0.4
    label = int(min(9, activity_score * 10))
    features['label'] = tf.train.Feature(
        int64_list=tf.train.Int64List(value=[label])
    )
    
    return tf.train.Example(features=tf.train.Features(feature=features))

def main():
    import sys
    import glob
    
    if len(sys.argv) < 2:
        print("用法: python convert_to_tfrecord.py <输入目录> <输出文件>")
        sys.exit(1)
    
    input_pattern = sys.argv[1]
    output_file = sys.argv[2] if len(sys.argv) > 2 else "output.tfrecord"
    
    # 获取所有JSON文件
    json_files = glob.glob(input_pattern)
    if not json_files:
        print(f"错误: 未找到匹配的文件 {input_pattern}")
        sys.exit(1)
    
    print(f"找到 {len(json_files)} 个文件")
    
    # 写入TFRecord
    with tf.io.TFRecordWriter(output_file) as writer:
        for json_file in json_files:
            try:
                with open(json_file, 'r') as f:
                    data = json.load(f)
                
                example = create_tf_example(data)
                writer.write(example.SerializeToString())
                
            except Exception as e:
                print(f"处理文件 {json_file} 时出错: {e}")
    
    print(f"TFRecord文件已保存到: {output_file}")
    print(f"总样本数: {len(json_files)}")

if __name__ == "__main__":
    main()
PYTHON_EOF
    
    # 运行转换
    python3 /tmp/convert_to_tfrecord.py "$INPUT_DIR/collection_*.json" "$output_file"
}

# 创建数据统计报告
generate_report() {
    local input_file=$1
    
    log "生成数据统计报告..."
    
    cat > /tmp/generate_report.py << 'PYTHON_EOF'
import json
import pandas as pd
from datetime import datetime

def generate_report(json_file):
    with open(json_file, 'r') as f:
        data = json.load(f)
    
    print("=" * 50)
    print("AppleDataHarvester 数据统计报告")
    print("=" * 50)
    print(f"文件: {json_file}")
    print(f"生成时间: {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}")
    print()
    
    # 基本统计
    print("1. 数据概览")
    print("-" * 30)
    print(f"采集时间戳: {data.get('system_info', {}).get('timestamp', '未知')}")
    print(f"主机名: {data.get('system_info', {}).get('hostname', '未知')}")
    print(f"系统版本: {data.get('system_info', {}).get('os_version', '未知')}")
    print()
    
    # 进程统计
    processes = data.get('processes', [])
    print(f"2. 进程统计 (共 {len(processes)} 个进程)")
    print("-" * 30)
    
    if processes:
        # CPU使用率统计
        cpu_values = [p.get('cpu_percent', 0) for p in processes]
        print(f"CPU使用率: 平均={sum(cpu_values)/len(cpu_values):.2f}%, 最大={max(cpu_values)}%")
        
        # 内存使用率统计
        mem_values = [p.get('memory_percent', 0) for p in processes]
        print(f"内存使用率: 平均={sum(mem_values)/len(mem_values):.2f}%, 最大={max(mem_values)}%")
        
        # 用户分布
        users = {}
        for p in processes:
            user = p.get('user', 'unknown')
            users[user] = users.get(user, 0) + 1
        
        print(f"用户分布: {', '.join([f'{k}:{v}' for k, v in users.items()][:5])}")
    print()
    
    # 网络统计
    connections = data.get('network_connections', [])
    print(f"3. 网络统计 (共 {len(connections)} 个连接)")
    print("-" * 30)
    
    if connections:
        # 协议分布
        protocols = {}
        states = {}
        for conn in connections:
            proto = conn.get('protocol', 'unknown')
            state = conn.get('state', 'unknown')
            protocols[proto] = protocols.get(proto, 0) + 1
            states[state] = states.get(state, 0) + 1
        
        print(f"协议分布: {', '.join([f'{k}:{v}' for k, v in protocols.items()])}")
        print(f"状态分布: {', '.join([f'{k}:{v}' for k, v in states.items()][:5])}")
    print()
    
    # 磁盘信息
    disk_info = data.get('disk_info', {})
    if disk_info:
        print("4. 磁盘信息")
        print("-" * 30)
        print(f"总空间: {disk_info.get('total_human', '未知')}")
        print(f"已用空间: {disk_info.get('used_human', '未知')}")
        print(f"使用率: {disk_info.get('used_percentage', 0):.1f}%")
    print()
    
    print("=" * 50)

if __name__ == "__main__":
    import sys
    if len(sys.argv) < 2:
        print("用法: python generate_report.py <json文件>")
        sys.exit(1)
    
    generate_report(sys.argv[1])
PYTHON_EOF
    
    python3 /tmp/generate_report.py "$input_file"
}

# 批量处理所有文件
batch_process() {
    log "批量处理所有数据文件..."
    
    local count=0
    for file in "$INPUT_DIR"/collection_*.json; do
        if [ -f "$file" ]; then
            count=$((count + 1))
            log "处理文件 $count: $(basename $file)"
            
            # 为每个文件创建单独的CSV
            base_name=$(basename "$file" .json)
            convert_to_csv "$file"
            
            # 移动文件到以时间戳命名的目录
            timestamp=$(echo "$base_name" | grep -o '[0-9]\+')
            if [ -n "$timestamp" ]; then
                date_dir="$OUTPUT_DIR/$(date -r "${timestamp%????}" "+%Y-%m-%d" 2>/dev/null || echo "unknown_date")"
                mkdir -p "$date_dir"
                mv "$OUTPUT_DIR"/*.csv "$date_dir/" 2>/dev/null || true
            fi
        fi
    done
    
    log "批量处理完成，共处理 $count 个文件"
}

# 主菜单
show_menu() {
    echo ""
    echo "请选择转换格式:"
    echo "1. CSV格式（标准）"
    echo "2. MNIST兼容格式（用于图像分类模型）"
    echo "3. TFRecord格式（用于TensorFlow）"
    echo "4. 批量处理所有文件"
    echo "5. 生成统计报告"
    echo "6. 全部转换"
    echo "7. 退出"
    echo ""
    
    read -p "请输入选项 [1-7]: " choice
    
    case $choice in
        1)
            input_file=$(find_latest_data)
            convert_to_csv "$input_file"
            ;;
        2)
            input_file=$(find_latest_data)
            convert_to_mnist_format "$input_file"
            ;;
        3)
            convert_to_tfrecord
            ;;
        4)
            batch_process
            ;;
        5)
            input_file=$(find_latest_data)
            generate_report "$input_file"
            ;;
        6)
            input_file=$(find_latest_data)
            convert_to_csv "$input_file"
            convert_to_mnist_format "$input_file"
            convert_to_tfrecord
            generate_report "$input_file"
            ;;
        7)
            exit 0
            ;;
        *)
            echo "无效选项"
            ;;
    esac
    
    echo ""
    read -p "按回车返回主菜单..." -n 1
    show_menu
}

# 主函数
main() {
    echo "当前数据目录: $INPUT_DIR"
    echo "输出目录: $OUTPUT_DIR"
    echo ""
    
    # 检查依赖
    check_dependencies
    
    # 检查输入目录
    if [ ! -d "$INPUT_DIR" ]; then
        error "输入目录不存在: $INPUT_DIR"
        echo "请确保AppleDataHarvester正在运行并生成数据"
        echo "运行: sudo ./build/AppleDataHarvester"
    fi
    
    # 统计文件数量
    file_count=$(find "$INPUT_DIR" -name "collection_*.json" -type f | wc -l)
    if [ "$file_count" -eq 0 ]; then
        error "未找到数据文件"
        echo "请等待AppleDataHarvester生成数据"
    fi
    
    log "找到 $file_count 个数据文件"
    
    # 显示菜单
    show_menu
}

# 运行主函数
if [ $# -eq 0 ]; then
    main
else
    # 命令行模式
    case $1 in
        "csv")
            input_file=$(find_latest_data)
            convert_to_csv "$input_file"
            ;;
        "mnist")
            input_file=$(find_latest_data)
            convert_to_mnist_format "$input_file"
            ;;
        "tfrecord")
            convert_to_tfrecord
            ;;
        "batch")
            batch_process
            ;;
        "report")
            input_file=$(find_latest_data)
            generate_report "$input_file"
            ;;
        "help")
            echo "用法: $0 [选项]"
            echo "选项:"
            echo "  csv       转换为CSV格式"
            echo "  mnist     转换为MNIST兼容格式"
            echo "  tfrecord  转换为TFRecord格式"
            echo "  batch     批量处理所有文件"
            echo "  report    生成统计报告"
            echo "  无参数    交互式菜单"
            ;;
        *)
            main
            ;;
    esac
fi
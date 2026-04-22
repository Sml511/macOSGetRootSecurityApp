#!/bin/bash
# convert_website_report.sh - 将网站检查报告转换为JSON格式

set -e

INPUT_FILE=${1:-"apple_1768359489.txt"}
OUTPUT_FILE="${INPUT_FILE%.*}.json"
TIMESTAMP=$(date +%s)

echo "正在转换: $INPUT_FILE -> $OUTPUT_FILE"

# 创建Python转换脚本
cat > /tmp/convert_report.py << 'PYTHON_EOF'
import json
import re
import sys
from datetime import datetime
from typing import Dict, Any

def parse_website_report(file_path: str) -> Dict[str, Any]:
    """解析网站检查报告文件"""
    with open(file_path, 'r', encoding='utf-8') as f:
        content = f.read()
    
    result = {
        "metadata": {
            "source_file": file_path,
            "parse_time": datetime.now().isoformat(),
            "format_version": "1.0"
        },
        "website_check": {}
    }
    
    # 分割不同部分
    sections = content.split('--- ')
    
    for section in sections:
        section = section.strip()
        if not section:
            continue
        
        # 解析基本信息
        if section.startswith('网站检查报告'):
            lines = section.split('\n')
            for line in lines:
                if '网站名称:' in line:
                    result['website_check']['name'] = line.split(': ')[1].strip()
                elif 'URL:' in line:
                    result['website_check']['url'] = line.split(': ')[1].strip()
                elif '检查时间:' in line:
                    result['website_check']['check_time'] = line.split(': ', 1)[1].strip()
        
        # 解析HTTP状态
        elif 'HTTP 状态' in section:
            lines = section.split('\n')[1:]  # 跳过标题行
            http_info = {}
            status_line = None
            
            for line in lines:
                line = line.strip()
                if not line:
                    continue
                
                # 提取HTTP状态码
                if line.startswith('HTTP/'):
                    status_line = line
                    try:
                        http_info['protocol'] = line.split()[0]
                        http_info['status_code'] = int(line.split()[1])
                        http_info['status_message'] = ' '.join(line.split()[2:])
                    except:
                        http_info['raw_status'] = line
                
                # 提取头部字段
                elif ':' in line:
                    key, value = line.split(':', 1)
                    http_info[key.strip().lower().replace('-', '_')] = value.strip()
            
            if status_line:
                http_info['raw_response'] = status_line
            
            result['website_check']['http_status'] = http_info
        
        # 解析页面标题
        elif '页面标题' in section:
            lines = section.split('\n')[1:]  # 跳过标题行
            for line in lines:
                if line.strip():
                    result['website_check']['page_title'] = line.strip()
                    break
        
        # 解析DNS信息
        elif 'DNS 信息' in section:
            lines = section.split('\n')[1:]  # 跳过标题行
            dns_records = []
            
            for line in lines:
                line = line.strip()
                if line and not line.startswith('---') and 'DNS 信息' not in line:
                    if re.match(r'^\d+\.\d+\.\d+\.\d+$', line):
                        dns_records.append({
                            "type": "A",
                            "value": line,
                            "ttl": None
                        })
                    elif line:  # 其他DNS记录
                        dns_records.append({
                            "type": "TEXT",
                            "value": line,
                            "ttl": None
                        })
            
            result['website_check']['dns_info'] = {
                "records": dns_records,
                "resolved_at": datetime.now().isoformat()
            }
        
        # 解析SSL证书信息
        elif 'SSL 证书信息' in section:
            lines = section.split('\n')[1:]  # 跳过标题行
            ssl_info = {}
            
            for line in lines:
                line = line.strip()
                if not line or line.startswith('---'):
                    continue
                
                if 'notBefore=' in line:
                    ssl_info['not_before'] = line.replace('notBefore=', '')
                elif 'notAfter=' in line:
                    ssl_info['not_after'] = line.replace('notAfter=', '')
                elif '=' in line:
                    key, value = line.split('=', 1)
                    ssl_info[key] = value
                else:
                    ssl_info['additional_info'] = line
            
            result['website_check']['ssl_info'] = ssl_info
    
    # 添加健康状态评估
    result['website_check']['health_check'] = assess_health(result['website_check'])
    
    return result

def assess_health(check_data: Dict) -> Dict:
    """评估网站健康状态"""
    health = {
        "overall_status": "UNKNOWN",
        "checks": {},
        "score": 0,
        "issues": []
    }
    
    score = 0
    max_score = 0
    
    # HTTP状态检查
    if 'http_status' in check_data:
        max_score += 40
        http_status = check_data['http_status']
        
        if 'status_code' in http_status:
            status_code = http_status['status_code']
            if 200 <= status_code < 300:
                health['checks']['http'] = {
                    "status": "HEALTHY",
                    "message": f"HTTP {status_code} OK",
                    "score": 40
                }
                score += 40
            elif 300 <= status_code < 400:
                health['checks']['http'] = {
                    "status": "WARNING",
                    "message": f"HTTP {status_code} Redirect",
                    "score": 20
                }
                score += 20
                health['issues'].append(f"HTTP重定向: {status_code}")
            else:
                health['checks']['http'] = {
                    "status": "ERROR",
                    "message": f"HTTP {status_code} Error",
                    "score": 0
                }
                health['issues'].append(f"HTTP错误: {status_code}")
        else:
            health['checks']['http'] = {
                "status": "UNKNOWN",
                "message": "无法解析HTTP状态",
                "score": 0
            }
    
    # SSL证书检查
    if 'ssl_info' in check_data:
        max_score += 30
        ssl_info = check_data['ssl_info']
        
        if 'not_after' in ssl_info:
            from datetime import datetime
            try:
                not_after = datetime.strptime(ssl_info['not_after'], '%b %d %H:%M:%S %Y GMT')
                days_remaining = (not_after - datetime.now()).days
                
                if days_remaining > 30:
                    health['checks']['ssl'] = {
                        "status": "HEALTHY",
                        "message": f"证书有效，剩余{days_remaining}天",
                        "score": 30
                    }
                    score += 30
                elif days_remaining > 0:
                    health['checks']['ssl'] = {
                        "status": "WARNING",
                        "message": f"证书即将过期，剩余{days_remaining}天",
                        "score": 15
                    }
                    score += 15
                    health['issues'].append(f"SSL证书将在{days_remaining}天后过期")
                else:
                    health['checks']['ssl'] = {
                        "status": "ERROR",
                        "message": "证书已过期",
                        "score": 0
                    }
                    health['issues'].append("SSL证书已过期")
            except:
                health['checks']['ssl'] = {
                    "status": "UNKNOWN",
                    "message": "无法解析证书日期",
                    "score": 10
                }
                score += 10
        else:
            health['checks']['ssl'] = {
                "status": "UNKNOWN",
                "message": "无证书信息",
                "score": 0
            }
    
    # DNS解析检查
    if 'dns_info' in check_data:
        max_score += 20
        dns_info = check_data['dns_info']
        
        if dns_info.get('records'):
            health['checks']['dns'] = {
                "status": "HEALTHY",
                "message": f"DNS解析成功，找到{len(dns_info['records'])}条记录",
                "score": 20
            }
            score += 20
        else:
            health['checks']['dns'] = {
                "status": "ERROR",
                "message": "DNS解析失败",
                "score": 0
            }
            health['issues'].append("DNS解析失败")
    
    # 页面标题检查
    if 'page_title' in check_data:
        max_score += 10
        title = check_data['page_title']
        
        if title and title != 'None' and len(title) > 0:
            health['checks']['title'] = {
                "status": "HEALTHY",
                "message": f"页面标题: {title[:50]}...",
                "score": 10
            }
            score += 10
        else:
            health['checks']['title'] = {
                "status": "WARNING",
                "message": "无页面标题",
                "score": 5
            }
            score += 5
            health['issues'].append("无页面标题")
    
    # 计算总体分数和状态
    if max_score > 0:
        health_score = int((score / max_score) * 100)
        health['score'] = health_score
        
        if health_score >= 80:
            health['overall_status'] = "HEALTHY"
        elif health_score >= 60:
            health['overall_status'] = "WARNING"
        else:
            health['overall_status'] = "ERROR"
    else:
        health['score'] = 0
        health['overall_status'] = "UNKNOWN"
    
    return health

def main():
    if len(sys.argv) < 2:
        print("用法: python convert_report.py <输入文件> [输出文件]")
        sys.exit(1)
    
    input_file = sys.argv[1]
    output_file = sys.argv[2] if len(sys.argv) > 2 else input_file.replace('.txt', '.json')
    
    try:
        result = parse_website_report(input_file)
        
        # 美化输出
        json_str = json.dumps(result, indent=2, ensure_ascii=False)
        
        with open(output_file, 'w', encoding='utf-8') as f:
            f.write(json_str)
        
        print(f"转换成功！")
        print(f"输入文件: {input_file}")
        print(f"输出文件: {output_file}")
        print(f"网站名称: {result['website_check'].get('name', '未知')}")
        print(f"健康状态: {result['website_check']['health_check']['overall_status']}")
        print(f"健康分数: {result['website_check']['health_check']['score']}/100")
        
        if result['website_check']['health_check']['issues']:
            print("发现的问题:")
            for issue in result['website_check']['health_check']['issues']:
                print(f"  - {issue}")
        
    except Exception as e:
        print(f"转换失败: {e}")
        sys.exit(1)

if __name__ == "__main__":
    main()
PYTHON_EOF

# 运行转换
python3 /tmp/convert_report.py "$INPUT_FILE" "$OUTPUT_FILE"

echo ""
echo "转换完成！JSON文件已保存到: $OUTPUT_FILE"
echo ""
echo "JSON内容预览:"
echo "=============="
head -50 "$OUTPUT_FILE"
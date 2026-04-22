#!/usr/bin/env python3
"""
AppleDataHarvester - 通用 macOS 系统数据采集工具
单文件版本，支持 macOS 11.0+ (Intel & Apple Silicon)
"""

import os
import sys
import json
import time
import signal
import subprocess
import platform
import logging
import argparse
import threading
from datetime import datetime
from pathlib import Path
from typing import Dict, List, Any, Optional, Union
from dataclasses import dataclass, asdict, field
import socket
import shutil

# ==================== 配置常量 ====================
PROJECT_NAME = "AppleDataHarvester"
VERSION = "2.0.1"
DEFAULT_CONFIG_PATH = "config.json"
DEFAULT_OUTPUT_DIR = "output"
DEFAULT_LOG_DIR = "logs"
BUILD_EXECUTABLE = "build/AppleDataHarvester"

# ==================== 颜色输出 ====================
class Colors:
    RED = '\033[0;31m'
    GREEN = '\033[0;32m'
    YELLOW = '\033[1;33m'
    BLUE = '\033[0;34m'
    CYAN = '\033[0;36m'
    MAGENTA = '\033[0;35m'
    WHITE = '\033[1;37m'
    NC = '\033[0m'

def colored_print(color: str, message: str):
    """带颜色的打印"""
    print(f"{color}{message}{Colors.NC}")

# ==================== 日志配置 ====================
def setup_logging(log_level: str = "INFO", log_file: Optional[str] = None):
    """设置日志"""
    log_format = '%(asctime)s - %(name)s - %(levelname)s - %(message)s'
    handlers = [logging.StreamHandler()]
    
    if log_file:
        log_path = Path(log_file)
        log_path.parent.mkdir(parents=True, exist_ok=True)
        handlers.append(logging.FileHandler(log_file, encoding='utf-8'))
    
    logging.basicConfig(
        level=getattr(logging, log_level.upper(), logging.INFO),
        format=log_format,
        handlers=handlers
    )
    
    return logging.getLogger(PROJECT_NAME)

logger = setup_logging()

# ==================== 数据类 ====================
@dataclass
class SystemInfo:
    """系统信息数据类"""
    hostname: str = ""
    os_name: str = ""
    os_version: str = ""
    kernel_version: str = ""
    architecture: str = ""
    processor: str = ""
    cpu_cores: int = 0
    total_memory_gb: float = 0.0
    uptime_seconds: int = 0
    timestamp: float = field(default_factory=time.time)

@dataclass
class ProcessInfo:
    """进程信息数据类"""
    pid: int
    name: str
    user: str
    cpu_percent: float
    memory_percent: float
    memory_rss_mb: float
    status: str
    create_time: float
    cmdline: str
    
@dataclass
class NetworkInfo:
    """网络信息数据类"""
    interface: str
    ip_address: str
    netmask: str
    mac_address: str
    bytes_sent: int
    bytes_recv: int
    packets_sent: int
    packets_recv: int

@dataclass
class LogEntry:
    """日志条目数据类"""
    timestamp: str
    level: str
    process: str
    message: str
    subsystem: str = ""
    category: str = ""

# ==================== 配置管理 ====================
class ConfigManager:
    """配置管理器"""
    
    DEFAULT_CONFIG = {
        "version": VERSION,
        "collection": {
            "interval_seconds": 60,
            "max_runtime_hours": 24,
            "max_iterations": 0
        },
        "sources": {
            "system_info": True,
            "process_list": True,
            "network_info": True,
            "unified_logs": {
                "enabled": True,
                "predicate": "eventType == logEvent",
                "max_entries": 100,
                "lookback_minutes": 5,
                "level": "default"
            },
            "disk_usage": True,
            "use_build_executable": True
        },
        "filters": {
            "whitelisted_apps": [
                "Terminal", "Safari", "Google Chrome", 
                "Firefox", "Activity Monitor", "Console"
            ],
            "blacklisted_apps": [],
            "min_cpu_percent": 0.0,
            "min_memory_percent": 0.0
        },
        "output": {
            "format": "json",
            "directory": DEFAULT_OUTPUT_DIR,
            "filename_pattern": "harvest_{timestamp}.json",
            "pretty_print": True,
            "compress": False
        },
        "logging": {
            "level": "INFO",
            "file": f"{DEFAULT_LOG_DIR}/harvester.log",
            "max_size_mb": 10,
            "backup_count": 3
        }
    }
    
    def __init__(self, config_path: Optional[str] = None):
        self.config_path = config_path or DEFAULT_CONFIG_PATH
        self.config = self.load_config()
    
    def load_config(self) -> Dict[str, Any]:
        """加载配置文件"""
        config = self.DEFAULT_CONFIG.copy()
        
        config_path = Path(self.config_path)
        if config_path.exists():
            try:
                with open(config_path, 'r', encoding='utf-8') as f:
                    user_config = json.load(f)
                # 深度合并配置
                self._deep_update(config, user_config)
                colored_print(Colors.GREEN, f"[✓] 配置文件加载成功: {config_path}")
            except Exception as e:
                colored_print(Colors.YELLOW, f"[!] 配置文件加载失败，使用默认配置: {e}")
        else:
            # 创建默认配置文件
            self.save_config(config)
            colored_print(Colors.GREEN, f"[✓] 已创建默认配置文件: {config_path}")
        
        return config
    
    def save_config(self, config: Optional[Dict] = None):
        """保存配置文件"""
        if config is None:
            config = self.config
        
        config_path = Path(self.config_path)
        config_path.parent.mkdir(parents=True, exist_ok=True)
        
        with open(config_path, 'w', encoding='utf-8') as f:
            json.dump(config, f, indent=2, ensure_ascii=False)
    
    def _deep_update(self, target: Dict, source: Dict):
        """深度更新字典"""
        for key, value in source.items():
            if key in target and isinstance(target[key], dict) and isinstance(value, dict):
                self._deep_update(target[key], value)
            else:
                target[key] = value
    
    def get(self, key: str, default: Any = None) -> Any:
        """获取配置项（支持点号分隔）"""
        keys = key.split('.')
        value = self.config
        try:
            for k in keys:
                value = value[k]
            return value
        except (KeyError, TypeError):
            return default

# ==================== 系统信息采集器 ====================
class SystemCollector:
    """系统信息采集器"""
    
    def __init__(self, config: ConfigManager):
        self.config = config
        self.logger = logging.getLogger(f"{PROJECT_NAME}.SystemCollector")
    
    def collect(self) -> SystemInfo:
        """采集系统信息"""
        info = SystemInfo()
        
        # 基础信息
        info.hostname = socket.gethostname()
        info.os_name = platform.system()
        info.os_version = platform.mac_ver()[0]
        info.kernel_version = platform.release()
        info.architecture = platform.machine()
        
        # 处理器信息
        try:
            result = subprocess.run(
                ["sysctl", "-n", "machdep.cpu.brand_string"],
                capture_output=True, text=True, timeout=5
            )
            info.processor = result.stdout.strip()
        except:
            info.processor = "Unknown"
        
        # CPU 核心数
        info.cpu_cores = os.cpu_count() or 0
        
        # 内存信息
        try:
            result = subprocess.run(
                ["sysctl", "-n", "hw.memsize"],
                capture_output=True, text=True, timeout=5
            )
            mem_bytes = int(result.stdout.strip())
            info.total_memory_gb = round(mem_bytes / (1024**3), 2)
        except:
            info.total_memory_gb = 0.0
        
        # 运行时间
        try:
            result = subprocess.run(
                ["sysctl", "-n", "kern.boottime"],
                capture_output=True, text=True, timeout=5
            )
            # 解析 boottime
            import re
            match = re.search(r'sec = (\d+)', result.stdout)
            if match:
                boot_time = int(match.group(1))
                info.uptime_seconds = int(time.time() - boot_time)
        except:
            info.uptime_seconds = 0
        
        return info

# ==================== 进程采集器 ====================
class ProcessCollector:
    """进程信息采集器"""
    
    def __init__(self, config: ConfigManager):
        self.config = config
        self.logger = logging.getLogger(f"{PROJECT_NAME}.ProcessCollector")
    
    def collect(self) -> List[ProcessInfo]:
        """采集进程信息"""
        processes = []
        
        try:
            # 使用 ps 命令获取进程列表
            result = subprocess.run(
                ["ps", "aux", "-c"],
                capture_output=True, text=True, timeout=30
            )
            
            lines = result.stdout.strip().split('\n')
            if len(lines) < 2:
                return processes
            
            # 获取过滤配置
            whitelist = self.config.get('filters.whitelisted_apps', [])
            blacklist = self.config.get('filters.blacklisted_apps', [])
            min_cpu = self.config.get('filters.min_cpu_percent', 0.0)
            min_mem = self.config.get('filters.min_memory_percent', 0.0)
            
            for line in lines[1:]:
                if not line.strip():
                    continue
                    
                parts = line.split(None, 10)
                if len(parts) < 11:
                    continue
                
                try:
                    user = parts[0]
                    pid = int(parts[1])
                    cpu = float(parts[2])
                    mem = float(parts[3])
                    vsz = int(parts[4])
                    rss = int(parts[5])
                    status = parts[7]
                    start_time = parts[8]
                    cpu_time = parts[9]
                    command = parts[10]
                    
                    # 提取进程名
                    proc_name = command.split()[0] if command else ""
                    
                    # 应用过滤器
                    if whitelist and proc_name not in whitelist:
                        continue
                    if proc_name in blacklist:
                        continue
                    if cpu < min_cpu and mem < min_mem:
                        continue
                    
                    process = ProcessInfo(
                        pid=pid,
                        name=proc_name,
                        user=user,
                        cpu_percent=cpu,
                        memory_percent=mem,
                        memory_rss_mb=round(rss / 1024, 2),
                        status=status,
                        create_time=0,
                        cmdline=command
                    )
                    processes.append(process)
                    
                except (ValueError, IndexError) as e:
                    self.logger.debug(f"解析进程行失败: {e}")
                    continue
                    
        except subprocess.TimeoutExpired:
            self.logger.error("进程采集超时")
        except Exception as e:
            self.logger.error(f"进程采集失败: {e}")
        
        # 按 CPU 使用率排序
        processes.sort(key=lambda x: x.cpu_percent, reverse=True)
        
        return processes

# ==================== 网络采集器 ====================
class NetworkCollector:
    """网络信息采集器"""
    
    def __init__(self, config: ConfigManager):
        self.config = config
        self.logger = logging.getLogger(f"{PROJECT_NAME}.NetworkCollector")
    
    def collect(self) -> List[NetworkInfo]:
        """采集网络信息"""
        networks = []
        
        try:
            # 获取网络接口信息
            result = subprocess.run(
                ["ifconfig"],
                capture_output=True, text=True, timeout=10
            )
            
            current_interface = None
            for line in result.stdout.split('\n'):
                if not line.strip():
                    continue
                
                # 接口名
                if not line.startswith('\t') and not line.startswith(' '):
                    parts = line.split(':')
                    if parts:
                        current_interface = parts[0].strip()
                        if current_interface.startswith(('lo', 'utun', 'bridge', 'vboxnet')):
                            current_interface = None
                        continue
                
                if current_interface is None:
                    continue
                
                # 解析 IP 和 MAC 地址
                if 'inet ' in line:
                    parts = line.strip().split()
                    ip = parts[1] if len(parts) > 1 else ""
                    netmask = parts[3] if len(parts) > 3 else ""
                    
                    # 转换为 CIDR 格式
                    if netmask.startswith('0x'):
                        try:
                            hex_mask = netmask[2:]
                            mask_int = int(hex_mask, 16)
                            cidr = bin(mask_int).count('1')
                            netmask = f"/{cidr}"
                        except:
                            pass
                    
                    network = NetworkInfo(
                        interface=current_interface,
                        ip_address=ip,
                        netmask=netmask,
                        mac_address="",
                        bytes_sent=0,
                        bytes_recv=0,
                        packets_sent=0,
                        packets_recv=0
                    )
                    networks.append(network)
                    
                elif 'ether ' in line:
                    parts = line.strip().split()
                    mac = parts[1] if len(parts) > 1 else ""
                    if networks and networks[-1].interface == current_interface:
                        networks[-1].mac_address = mac
                        
        except Exception as e:
            self.logger.error(f"网络信息采集失败: {e}")
        
        return networks

# ==================== 统一日志采集器 ====================
class UnifiedLogCollector:
    """统一日志采集器"""
    
    def __init__(self, config: ConfigManager):
        self.config = config
        self.logger = logging.getLogger(f"{PROJECT_NAME}.UnifiedLogCollector")
    
    def collect(self) -> List[LogEntry]:
        """采集系统统一日志"""
        entries = []
        
        if not self.config.get('sources.unified_logs.enabled', True):
            return entries
        
        lookback = self.config.get('sources.unified_logs.lookback_minutes', 5)
        max_entries = self.config.get('sources.unified_logs.max_entries', 100)
        predicate = self.config.get('sources.unified_logs.predicate', 'eventType == logEvent')
        level = self.config.get('sources.unified_logs.level', 'default')
        
        try:
            # 构建 log show 命令
            cmd = [
                "log", "show",
                "--last", f"{lookback}m",
                "--predicate", predicate,
                "--style", "syslog",
                "--level", level
            ]
            
            result = subprocess.run(
                cmd,
                capture_output=True, text=True, timeout=30
            )
            
            lines = result.stdout.strip().split('\n')
            
            for line in lines[:max_entries]:
                if not line.strip():
                    continue
                
                try:
                    # 解析 syslog 格式
                    parts = line.split(None, 5)
                    if len(parts) >= 6:
                        timestamp = f"{parts[0]} {parts[1]}"
                        host_process = parts[2]
                        process = parts[3].rstrip(':')
                        message = parts[5] if len(parts) > 5 else ""
                        
                        entry = LogEntry(
                            timestamp=timestamp,
                            level="INFO",
                            process=process,
                            message=message
                        )
                        entries.append(entry)
                except:
                    continue
                    
        except subprocess.TimeoutExpired:
            self.logger.error("日志采集超时")
        except Exception as e:
            self.logger.error(f"日志采集失败: {e}")
        
        return entries

# ==================== 磁盘采集器 ====================
class DiskCollector:
    """磁盘使用信息采集器"""
    
    def __init__(self, config: ConfigManager):
        self.config = config
        self.logger = logging.getLogger(f"{PROJECT_NAME}.DiskCollector")
    
    def collect(self) -> Dict[str, Any]:
        """采集磁盘使用信息"""
        disk_info = {}
        
        try:
            result = subprocess.run(
                ["df", "-h"],
                capture_output=True, text=True, timeout=10
            )
            
            lines = result.stdout.strip().split('\n')
            if len(lines) < 2:
                return disk_info
            
            for line in lines[1:]:
                parts = line.split()
                if len(parts) < 6:
                    continue
                
                filesystem = parts[0]
                # 只关注真实的磁盘
                if not filesystem.startswith('/dev/'):
                    continue
                
                size = parts[1]
                used = parts[2]
                available = parts[3]
                use_percent = parts[4].rstrip('%')
                mount_point = parts[5]
                
                disk_info[mount_point] = {
                    "filesystem": filesystem,
                    "size": size,
                    "used": used,
                    "available": available,
                    "use_percent": int(use_percent) if use_percent.isdigit() else 0,
                    "mount_point": mount_point
                }
                
        except Exception as e:
            self.logger.error(f"磁盘信息采集失败: {e}")
        
        return disk_info

# ==================== 编译版本执行器 ====================
class BuildExecutor:
    """执行 build 目录中已编译的可执行文件"""
    
    def __init__(self, config: ConfigManager):
        self.config = config
        self.logger = logging.getLogger(f"{PROJECT_NAME}.BuildExecutor")
        self.executable_path = Path(BUILD_EXECUTABLE)
    
    def is_available(self) -> bool:
        """检查可执行文件是否可用"""
        return self.executable_path.exists() and os.access(self.executable_path, os.X_OK)
    
    def run(self) -> Dict[str, Any]:
        """运行编译的可执行文件并解析输出"""
        if not self.is_available():
            raise FileNotFoundError(f"可执行文件不存在或无执行权限: {self.executable_path}")
        
        try:
            colored_print(Colors.CYAN, f"[*] 正在运行编译版本: {self.executable_path}")
            
            # 运行可执行文件
            result = subprocess.run(
                [str(self.executable_path)],
                capture_output=True,
                text=True,
                timeout=120,
                cwd=Path.cwd()
            )
            
            output_data = {
                "executable": str(self.executable_path),
                "return_code": result.returncode,
                "stdout": result.stdout,
                "stderr": result.stderr,
                "timestamp": time.time()
            }
            
            # 尝试解析输出中的 JSON 数据
            if result.stdout:
                try:
                    # 查找可能的 JSON 输出
                    import re
                    json_pattern = r'\{[^{}]*\}'
                    matches = re.findall(json_pattern, result.stdout)
                    for match in matches:
                        try:
                            parsed = json.loads(match)
                            output_data["parsed_json"] = parsed
                            break
                        except:
                            pass
                except:
                    pass
            
            if result.returncode != 0:
                self.logger.warning(f"可执行文件返回非零退出码: {result.returncode}")
                if result.stderr:
                    self.logger.warning(f"错误输出: {result.stderr[:500]}")
            
            return output_data
            
        except subprocess.TimeoutExpired:
            self.logger.error("可执行文件运行超时")
            return {"error": "timeout", "executable": str(self.executable_path)}
        except Exception as e:
            self.logger.error(f"运行可执行文件失败: {e}")
            return {"error": str(e), "executable": str(self.executable_path)}

# ==================== 数据管理器 ====================
class DataManager:
    """数据管理器 - 负责保存和导出数据"""
    
    def __init__(self, config: ConfigManager):
        self.config = config
        self.logger = logging.getLogger(f"{PROJECT_NAME}.DataManager")
        self.output_dir = Path(self.config.get('output.directory', DEFAULT_OUTPUT_DIR))
        self.output_dir.mkdir(parents=True, exist_ok=True)
        
    def save(self, data: Dict[str, Any]) -> str:
        """保存数据到文件"""
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        
        filename_pattern = self.config.get('output.filename_pattern', 'harvest_{timestamp}.json')
        filename = filename_pattern.replace('{timestamp}', timestamp)
        
        output_path = self.output_dir / filename
        
        # 添加元数据
        output_data = {
            "metadata": {
                "version": VERSION,
                "timestamp": time.time(),
                "datetime": datetime.now().isoformat(),
                "hostname": socket.gethostname(),
                "collector": PROJECT_NAME
            },
            "data": data
        }
        
        # 保存文件
        indent = 2 if self.config.get('output.pretty_print', True) else None
        
        with open(output_path, 'w', encoding='utf-8') as f:
            json.dump(output_data, f, indent=indent, ensure_ascii=False, default=str)
        
        # 压缩（如果需要）
        if self.config.get('output.compress', False):
            self._compress_file(output_path)
            output_path = output_path.with_suffix('.json.gz')
        
        return str(output_path)
    
    def _compress_file(self, file_path: Path):
        """压缩文件"""
        import gzip
        gz_path = file_path.with_suffix('.json.gz')
        with open(file_path, 'rb') as f_in:
            with gzip.open(gz_path, 'wb') as f_out:
                f_out.writelines(f_in)
        file_path.unlink()  # 删除原文件

# ==================== 主程序 ====================
class AppleDataHarvester:
    """主程序类"""
    
    def __init__(self, config_path: Optional[str] = None):
        self.config = ConfigManager(config_path)
        
        # 重新配置日志
        global logger
        log_level = self.config.get('logging.level', 'INFO')
        log_file = self.config.get('logging.file')
        logger = setup_logging(log_level, log_file)
        
        # 初始化采集器
        self.system_collector = SystemCollector(self.config)
        self.process_collector = ProcessCollector(self.config)
        self.network_collector = NetworkCollector(self.config)
        self.log_collector = UnifiedLogCollector(self.config)
        self.disk_collector = DiskCollector(self.config)
        self.build_executor = BuildExecutor(self.config)
        
        # 初始化数据管理器
        self.data_manager = DataManager(self.config)
        
        # 运行状态
        self.running = False
        self.start_time = None
        self.iteration_count = 0
        
        # 注册信号处理
        signal.signal(signal.SIGINT, self._signal_handler)
        signal.signal(signal.SIGTERM, self._signal_handler)
    
    def _signal_handler(self, signum, frame):
        """信号处理器"""
        colored_print(Colors.YELLOW, f"\n[!] 收到信号 {signum}，正在优雅退出...")
        self.stop()
    
    def collect_all(self) -> Dict[str, Any]:
        """执行完整数据采集"""
        data = {}
        
        # 系统信息
        if self.config.get('sources.system_info', True):
            colored_print(Colors.BLUE, "[*] 采集系统信息...")
            data['system'] = asdict(self.system_collector.collect())
        
        # 进程列表
        if self.config.get('sources.process_list', True):
            colored_print(Colors.BLUE, "[*] 采集进程信息...")
            processes = self.process_collector.collect()
            data['processes'] = {
                'count': len(processes),
                'list': [asdict(p) for p in processes]
            }
        
        # 网络信息
        if self.config.get('sources.network_info', True):
            colored_print(Colors.BLUE, "[*] 采集网络信息...")
            networks = self.network_collector.collect()
            data['network'] = {
                'interfaces': [asdict(n) for n in networks]
            }
        
        # 统一日志
        if self.config.get('sources.unified_logs.enabled', True):
            colored_print(Colors.BLUE, "[*] 采集系统日志...")
            logs = self.log_collector.collect()
            data['logs'] = {
                'count': len(logs),
                'entries': [asdict(l) for l in logs]
            }
        
        # 磁盘使用
        if self.config.get('sources.disk_usage', True):
            colored_print(Colors.BLUE, "[*] 采集磁盘信息...")
            data['disk'] = self.disk_collector.collect()
        
        # 运行编译的可执行文件（如果存在且启用）
        if self.config.get('sources.use_build_executable', True) and self.build_executor.is_available():
            colored_print(Colors.BLUE, "[*] 运行编译版本...")
            data['build_executable_output'] = self.build_executor.run()
        
        return data
    
    def run_once(self) -> str:
        """执行单次采集"""
        colored_print(Colors.CYAN, f"\n{'='*50}")
        colored_print(Colors.CYAN, f"  {PROJECT_NAME} v{VERSION} - 单次采集")
        colored_print(Colors.CYAN, f"{'='*50}")
        
        data = self.collect_all()
        output_file = self.data_manager.save(data)
        
        # 打印摘要
        self._print_summary(data)
        colored_print(Colors.GREEN, f"\n[✓] 数据已保存: {output_file}")
        
        return output_file
    
    def run_continuous(self):
        """持续采集模式"""
        interval = self.config.get('collection.interval_seconds', 60)
        max_runtime = self.config.get('collection.max_runtime_hours', 24) * 3600
        max_iterations = self.config.get('collection.max_iterations', 0)
        
        colored_print(Colors.CYAN, f"\n{'='*50}")
        colored_print(Colors.CYAN, f"  {PROJECT_NAME} v{VERSION} - 持续采集")
        colored_print(Colors.CYAN, f"{'='*50}")
        colored_print(Colors.GREEN, f"采集间隔: {interval} 秒")
        colored_print(Colors.GREEN, f"最大运行时间: {max_runtime/3600:.1f} 小时")
        if max_iterations > 0:
            colored_print(Colors.GREEN, f"最大采集次数: {max_iterations}")
        colored_print(Colors.YELLOW, "\n按 Ctrl+C 停止采集\n")
        
        self.running = True
        self.start_time = time.time()
        
        while self.running:
            iteration_start = time.time()
            self.iteration_count += 1
            
            colored_print(Colors.BLUE, f"\n--- 第 {self.iteration_count} 次采集 [{datetime.now().strftime('%H:%M:%S')}] ---")
            
            try:
                data = self.collect_all()
                output_file = self.data_manager.save(data)
                self._print_summary(data)
                colored_print(Colors.GREEN, f"[✓] 已保存: {Path(output_file).name}")
                
            except Exception as e:
                logger.error(f"采集失败: {e}")
                colored_print(Colors.RED, f"[✗] 采集失败: {e}")
            
            # 检查停止条件
            if max_runtime > 0 and (time.time() - self.start_time) > max_runtime:
                colored_print(Colors.YELLOW, f"\n[!] 达到最大运行时间 {max_runtime/3600:.1f} 小时，停止采集")
                break
            
            if max_iterations > 0 and self.iteration_count >= max_iterations:
                colored_print(Colors.YELLOW, f"\n[!] 达到最大采集次数 {max_iterations}，停止采集")
                break
            
            # 等待下一次采集
            elapsed = time.time() - iteration_start
            sleep_time = max(0, interval - elapsed)
            
            if sleep_time > 0 and self.running:
                colored_print(Colors.CYAN, f"[*] 等待 {sleep_time:.1f} 秒后进行下一次采集...")
                time.sleep(sleep_time)
        
        colored_print(Colors.GREEN, f"\n[✓] 采集完成，共执行 {self.iteration_count} 次")
    
    def _print_summary(self, data: Dict[str, Any]):
        """打印采集摘要"""
        print()
        colored_print(Colors.CYAN, "采集摘要:")
        
        if 'system' in data:
            sys_info = data['system']
            colored_print(Colors.WHITE, f"  系统: macOS {sys_info.get('os_version', 'Unknown')}")
            colored_print(Colors.WHITE, f"  架构: {sys_info.get('architecture', 'Unknown')}")
            colored_print(Colors.WHITE, f"  内存: {sys_info.get('total_memory_gb', 0)} GB")
        
        if 'processes' in data:
            colored_print(Colors.WHITE, f"  进程: {data['processes'].get('count', 0)} 个")
        
        if 'logs' in data:
            colored_print(Colors.WHITE, f"  日志: {data['logs'].get('count', 0)} 条")
        
        if 'disk' in data:
            colored_print(Colors.WHITE, f"  磁盘挂载点: {len(data['disk'])} 个")
        
        if 'build_executable_output' in data:
            build_out = data['build_executable_output']
            colored_print(Colors.WHITE, f"  编译版本: 已执行 (退出码: {build_out.get('return_code', 'N/A')})")
    
    def stop(self):
        """停止采集"""
        self.running = False
    
    @classmethod
    def show_banner(cls):
        """显示横幅"""
        banner = f"""
{Colors.CYAN}╔═══════════════════════════════════════════╗
║     Apple Data Harvester v{VERSION:<8}         ║
║           Universal macOS Edition          ║
╚═══════════════════════════════════════════╝{Colors.NC}
{Colors.MAGENTA}系统:{Colors.NC} macOS {platform.mac_ver()[0]} ({platform.machine()})
{Colors.MAGENTA}Python:{Colors.NC} {platform.python_version()}
"""
        print(banner)

# ==================== 命令行入口 ====================
def main():
    """主函数"""
    parser = argparse.ArgumentParser(
        description=f"{PROJECT_NAME} - 通用 macOS 系统数据采集工具",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
示例:
  %(prog)s                    # 单次采集
  %(prog)s -c continuous      # 持续采集
  %(prog)s -f custom.json     # 使用自定义配置文件
  %(prog)s --init             # 生成默认配置文件
  %(prog)s --run-build        # 直接运行 build 中的编译版本
        """
    )
    
    parser.add_argument(
        '-c', '--mode',
        choices=['single', 'continuous'],
        default='single',
        help='运行模式: single(单次) 或 continuous(持续)'
    )
    
    parser.add_argument(
        '-f', '--config',
        default=DEFAULT_CONFIG_PATH,
        help=f'配置文件路径 (默认: {DEFAULT_CONFIG_PATH})'
    )
    
    parser.add_argument(
        '--init',
        action='store_true',
        help='生成默认配置文件并退出'
    )
    
    parser.add_argument(
        '--run-build',
        action='store_true',
        help='直接运行 build/AppleDataHarvester 并退出'
    )
    
    parser.add_argument(
        '-v', '--version',
        action='version',
        version=f'{PROJECT_NAME} v{VERSION}'
    )
    
    args = parser.parse_args()
    
    # 显示横幅
    AppleDataHarvester.show_banner()
    
    # 初始化模式
    if args.init:
        config = ConfigManager(args.config)
        colored_print(Colors.GREEN, f"[✓] 配置文件已生成: {args.config}")
        return 0
    
    # 直接运行编译版本
    if args.run_build:
        config = ConfigManager(args.config)
        executor = BuildExecutor(config)
        if executor.is_available():
            colored_print(Colors.CYAN, f"[*] 运行编译版本: {BUILD_EXECUTABLE}")
            output = executor.run()
            print("\n" + "="*50)
            print("编译版本输出:")
            print("="*50)
            if output.get('stdout'):
                print(output['stdout'])
            if output.get('stderr'):
                colored_print(Colors.YELLOW, "\n错误输出:")
                print(output['stderr'])
            print("="*50)
            colored_print(Colors.GREEN, f"[✓] 退出码: {output.get('return_code', 'N/A')}")
            return output.get('return_code', 0)
        else:
            colored_print(Colors.RED, f"[✗] 可执行文件不存在或无执行权限: {BUILD_EXECUTABLE}")
            colored_print(Colors.YELLOW, "[!] 请先运行构建脚本: ./build_universal.sh build")
            return 1
    
    # 检查系统
    if platform.system() != "Darwin":
        colored_print(Colors.RED, "[✗] 此工具仅支持 macOS 系统")
        return 1
    
    # 创建采集器实例
    harvester = AppleDataHarvester(args.config)
    
    try:
        if args.mode == 'single':
            harvester.run_once()
        else:
            harvester.run_continuous()
    except KeyboardInterrupt:
        colored_print(Colors.YELLOW, "\n[!] 用户中断")
    except Exception as e:
        colored_print(Colors.RED, f"[✗] 运行错误: {e}")
        logger.exception("运行异常")
        return 1
    
    return 0

if __name__ == "__main__":
    sys.exit(main())
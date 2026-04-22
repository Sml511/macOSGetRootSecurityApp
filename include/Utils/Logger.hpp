#pragma once
#ifndef LOGGER_HPP
#define LOGGER_HPP

#include <string>
#include <fstream>
#include <memory>
#include <mutex>
#include <chrono>
#include <iomanip>
#include <sstream>

enum class LogLevel {
    DEBUG,
    INFO,
    WARNING,
    ERROR,
    CRITICAL
};

class Logger {
public:
    static void initialize(const std::string& logFile = "", 
                          LogLevel level = LogLevel::INFO);
    static void shutdown();
    
    template<typename... Args>
    static void log(LogLevel level, const std::string& format, Args... args) {
        getInstance().logImpl(level, format, args...);
    }
    
    // 快捷日志函数
    template<typename... Args>
    static void debug(const std::string& format, Args... args) {
        log(LogLevel::DEBUG, format, args...);
    }
    
    template<typename... Args>
    static void info(const std::string& format, Args... args) {
        log(LogLevel::INFO, format, args...);
    }
    
    template<typename... Args>
    static void warn(const std::string& format, Args... args) {
        log(LogLevel::WARNING, format, args...);
    }
    
    template<typename... Args>
    static void error(const std::string& format, Args... args) {
        log(LogLevel::ERROR, format, args...);
    }
    
    template<typename... Args>
    static void critical(const std::string& format, Args... args) {
        log(LogLevel::CRITICAL, format, args...);
    }
    
    // 设置日志级别
    static void setLevel(LogLevel level);
    static LogLevel getLevel();
    
    // 设置输出目标
    static void setLogFile(const std::string& logFile);
    static void enableConsoleOutput(bool enable);
    static void enableFileOutput(bool enable);

private:
    Logger();
    ~Logger();
    
    // 单例模式
    static Logger& getInstance();
    
    // 实际实现
    template<typename... Args>
    void logImpl(LogLevel level, const std::string& format, Args... args) {
        if (level < currentLevel_) return;
        
        std::string message = formatMessage(level, format, args...);
        
        std::lock_guard<std::mutex> lock(logMutex_);
        
        if (consoleOutput_ && level >= LogLevel::INFO) {
            std::cout << message << std::endl;
        }
        
        if (fileOutput_ && logStream_.is_open()) {
            logStream_ << message << std::endl;
        }
    }
    
    template<typename... Args>
    std::string formatMessage(LogLevel level, const std::string& format, Args... args) {
        std::stringstream ss;
        
        // 时间戳
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()) % 1000;
        
        ss << std::put_time(std::localtime(&time), "%Y-%m-%d %H:%M:%S");
        ss << '.' << std::setfill('0') << std::setw(3) << ms.count();
        
        // 日志级别
        ss << " [" << levelToString(level) << "] ";
        
        // 线程ID（简化版本）
        ss << "[T:" << std::this_thread::get_id() << "] ";
        
        // 格式化消息
        formatMessageImpl(ss, format, args...);
        
        return ss.str();
    }
    
    template<typename T, typename... Args>
    void formatMessageImpl(std::stringstream& ss, const std::string& format, 
                          T value, Args... args) {
        size_t pos = format.find("{}");
        if (pos != std::string::npos) {
            ss << format.substr(0, pos);
            ss << value;
            formatMessageImpl(ss, format.substr(pos + 2), args...);
        } else {
            ss << format;
        }
    }
    
    void formatMessageImpl(std::stringstream& ss, const std::string& format) {
        ss << format;
    }
    
    std::string levelToString(LogLevel level);
    
    // 成员变量
    std::ofstream logStream_;
    std::mutex logMutex_;
    LogLevel currentLevel_ = LogLevel::INFO;
    bool consoleOutput_ = true;
    bool fileOutput_ = false;
    std::string logFilePath_;
    
    static std::unique_ptr<Logger> instance_;
    static std::once_flag initFlag_;
};

// 宏定义（可选）
#define LOG_DEBUG(...) Logger::debug(__VA_ARGS__)
#define LOG_INFO(...) Logger::info(__VA_ARGS__)
#define LOG_WARN(...) Logger::warn(__VA_ARGS__)
#define LOG_WARNING(...) Logger::warn(__VA_ARGS__)
#define LOG_ERROR(...) Logger::error(__VA_ARGS__)
#define LOG_CRITICAL(...) Logger::critical(__VA_ARGS__)

#endif // LOGGER_HPP
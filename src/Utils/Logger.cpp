#include "Logger.hpp"
#include <iostream>
#include <filesystem>

// 初始化静态成员
std::unique_ptr<Logger> Logger::instance_ = nullptr;
std::once_flag Logger::initFlag_;

Logger::Logger() 
    : currentLevel_(LogLevel::INFO)
    , consoleOutput_(true)
    , fileOutput_(false) {
}

Logger::~Logger() {
    if (logStream_.is_open()) {
        logStream_.close();
    }
}

Logger& Logger::getInstance() {
    std::call_once(initFlag_, []() {
        instance_ = std::unique_ptr<Logger>(new Logger());
    });
    return *instance_;
}

void Logger::initialize(const std::string& logFile, LogLevel level) {
    auto& logger = getInstance();
    logger.currentLevel_ = level;
    
    if (!logFile.empty()) {
        logger.setLogFile(logFile);
    }
}

void Logger::shutdown() {
    if (instance_) {
        instance_->logStream_.close();
        instance_.reset();
    }
}

void Logger::setLevel(LogLevel level) {
    getInstance().currentLevel_ = level;
}

LogLevel Logger::getLevel() {
    return getInstance().currentLevel_;
}

void Logger::setLogFile(const std::string& logFile) {
    auto& logger = getInstance();
    
    std::lock_guard<std::mutex> lock(logger.logMutex_);
    
    if (logger.logStream_.is_open()) {
        logger.logStream_.close();
    }
    
    // 确保目录存在
    std::filesystem::path path(logFile);
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }
    
    logger.logStream_.open(logFile, std::ios::app);
    if (logger.logStream_.is_open()) {
        logger.fileOutput_ = true;
        logger.logFilePath_ = logFile;
        
        // 写入日志文件头
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        
        logger.logStream_ << "=== Log started at " 
                         << std::put_time(std::localtime(&time), "%Y-%m-%d %H:%M:%S")
                         << " ===" << std::endl;
    } else {
        std::cerr << "Failed to open log file: " << logFile << std::endl;
    }
}

void Logger::enableConsoleOutput(bool enable) {
    getInstance().consoleOutput_ = enable;
}

void Logger::enableFileOutput(bool enable) {
    getInstance().fileOutput_ = enable;
}

std::string Logger::levelToString(LogLevel level) {
    switch (level) {
        case LogLevel::DEBUG:    return "DEBUG";
        case LogLevel::INFO:     return "INFO";
        case LogLevel::WARNING:  return "WARN";
        case LogLevel::ERROR:    return "ERROR";
        case LogLevel::CRITICAL: return "CRITICAL";
        default:                 return "UNKNOWN";
    }
}
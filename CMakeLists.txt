cmake_minimum_required(VERSION 3.15)
project(AppleDataHarvester VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 项目配置
set(PROJECT_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(PROJECT_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

# 查找必要的库
find_package(PkgConfig REQUIRED)

# 查找libsystemd（用于日志）
pkg_check_modules(LIBSYSTEMD libsystemd)

# 查找其他macOS框架
find_library(SECURITY_FRAMEWORK Security)
find_library(CORE_FOUNDATION_FRAMEWORK CoreFoundation)
find_library(SYSTEM_CONFIGURATION_FRAMEWORK SystemConfiguration)
find_library(PCAP_LIB pcap)
find_library(PROCESSINFO_LIB Process)

# 包含目录
include_directories(
    ${PROJECT_INCLUDE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${LIBSYSTEMD_INCLUDE_DIRS}
)

# 源文件列表
set(SOURCES
    ${PROJECT_SRC_DIR}/main.cpp
    ${PROJECT_SRC_DIR}/Collector.cpp
    ${PROJECT_SRC_DIR}/LogSource/UnifiedLogCollector.cpp
    ${PROJECT_SRC_DIR}/LogSource/ProcessMonitor.cpp
    ${PROJECT_SRC_DIR}/LogSource/NetworkSniffer.cpp
    ${PROJECT_SRC_DIR}/Utils/FileSystem.cpp
    ${PROJECT_SRC_DIR}/Utils/Crypto.cpp
)

# 可执行文件
add_executable(AppleDataHarvester ${SOURCES})

# 链接库
target_link_libraries(AppleDataHarvester
    ${LIBSYSTEMD_LIBRARIES}
    ${SECURITY_FRAMEWORK}
    ${CORE_FOUNDATION_FRAMEWORK}
    ${SYSTEM_CONFIGURATION_FRAMEWORK}
    ${PCAP_LIB}
    ${PROCESSINFO_LIB}
    pthread
    z
    dl
)

# 安装目标
install(TARGETS AppleDataHarvester DESTINATION bin)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/config DESTINATION .)
#pragma once
#ifndef CRYPTO_UTILS_HPP
#define CRYPTO_UTILS_HPP

#include <string>
#include <vector>
#include <memory>
#include <cstdint>

class DataEncryptor {
public:
    enum class Algorithm {
        AES_256_GCM,
        CHACHA20_POLY1305,
        AES_256_CBC
    };
    
    struct KeyInfo {
        std::vector<uint8_t> key;
        std::vector<uint8_t> iv;
        std::vector<uint8_t> salt;
        Algorithm algorithm;
        uint32_t version;
    };
    
    DataEncryptor(const std::string& keyFile = "");
    ~DataEncryptor();
    
    // 禁用复制和移动
    DataEncryptor(const DataEncryptor&) = delete;
    DataEncryptor& operator=(const DataEncryptor&) = delete;
    
    // 加密/解密
    std::string encrypt(const std::string& plaintext);
    std::string decrypt(const std::string& ciphertext);
    
    // 文件加密/解密
    bool encryptFile(const std::string& inputFile, const std::string& outputFile);
    bool decryptFile(const std::string& inputFile, const std::string& outputFile);
    
    // 加密并保存
    bool encryptAndSave(const std::string& data, const std::string& filename);
    std::string loadAndDecrypt(const std::string& filename);
    
    // 密钥管理
    bool generateKey(const std::string& password = "");
    bool loadKey(const std::string& keyFile = "");
    bool saveKey(const std::string& keyFile = "");
    bool hasKey() const;
    
    // 算法设置
    void setAlgorithm(Algorithm algorithm);
    Algorithm getAlgorithm() const;
    
    // 获取加密信息
    struct EncryptionInfo {
        Algorithm algorithm;
        size_t keySize;
        size_t ivSize;
        size_t tagSize;
        bool authenticated;
        std::string algorithmName;
    };
    
    EncryptionInfo getEncryptionInfo() const;

private:
    // 密钥派生
    std::vector<uint8_t> deriveKey(const std::string& password, 
                                  const std::vector<uint8_t>& salt);
    
    // 生成随机数据
    std::vector<uint8_t> generateRandom(size_t size);
    
    // 实际加密/解密实现
    std::vector<uint8_t> encryptData(const std::vector<uint8_t>& plaintext);
    std::vector<uint8_t> decryptData(const std::vector<uint8_t>& ciphertext);
    
    // AES实现
    std::vector<uint8_t> encryptAES(const std::vector<uint8_t>& plaintext);
    std::vector<uint8_t> decryptAES(const std::vector<uint8_t>& ciphertext);
    
    // ChaCha20实现
    std::vector<uint8_t> encryptChaCha20(const std::vector<uint8_t>& plaintext);
    std::vector<uint8_t> decryptChaCha20(const std::vector<uint8_t>& ciphertext);
    
    // 成员变量
    class Impl;
    std::unique_ptr<Impl> pImpl_;
    
    KeyInfo keyInfo_;
    Algorithm currentAlgorithm_ = Algorithm::AES_256_GCM;
    bool keyLoaded_ = false;
    std::string keyFilePath_;
    
    // 常量
    static const size_t KEY_SIZE = 32;      // 256位
    static const size_t IV_SIZE = 12;       // GCM推荐的IV大小
    static const size_t SALT_SIZE = 16;     // 盐值大小
    static const size_t TAG_SIZE = 16;      // GCM标签大小
    static const uint32_t VERSION = 1;      // 加密格式版本
};

// 辅助函数
namespace CryptoUtils {
    // 哈希函数
    std::string sha256(const std::string& data);
    std::string sha256File(const std::string& filePath);
    
    // 编码/解码
    std::string base64Encode(const std::vector<uint8_t>& data);
    std::vector<uint8_t> base64Decode(const std::string& encoded);
    
    std::string hexEncode(const std::vector<uint8_t>& data);
    std::vector<uint8_t> hexDecode(const std::string& encoded);
    
    // 随机数生成
    std::string generateRandomString(size_t length);
    std::vector<uint8_t> generateRandomBytes(size_t count);
    
    // 密码学安全比较
    bool constantTimeCompare(const std::string& a, const std::string& b);
    bool constantTimeCompare(const std::vector<uint8_t>& a, 
                            const std::vector<uint8_t>& b);
    
    // 密码强度检查
    bool checkPasswordStrength(const std::string& password);
}

#endif // CRYPTO_UTILS_HPP
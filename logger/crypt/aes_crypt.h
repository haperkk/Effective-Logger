#pragma once

#include "crypt/crypt.h"

namespace logger {
namespace crypt {

/**
 * @brief 基于 AES-CBC 模式的对称加密实现（CryptoPP v8.9.0）。
 *
 * 密钥由 ECDH 共享密钥派生，IV 固定（当前实现）。
 * 生产环境建议为每个 chunk 生成随机 IV 并随密文一起存储，
 * 以防止已知明文攻击。
 */
class AESCrypt final : public Crypt {
 public:
  /**
   * @brief 构造 AES 加密器。
   * @param key  AES 密钥（由 ECDH 共享密钥直接使用）
   */
  explicit AESCrypt(std::string key);
  ~AESCrypt() override = default;

  /** @brief 生成随机 AES 密钥（十六进制字符串）。 */
  static std::string GenerateKey();

  /** @brief 生成随机 IV（十六进制字符串）。 */
  static std::string GenerateIV();

  void Encrypt(const void* input, size_t input_size, std::string& output) override;

  std::string Decrypt(const void* data, size_t size) override;

 private:
  std::string key_;  ///< AES 密钥（二进制）
  std::string iv_;   ///< 初始化向量（当前固定值，生产环境应随机化）
};

}  // namespace crypt
}  // namespace logger

#pragma once

#include <memory>
#include <string>
#include <tuple>

namespace logger {
namespace crypt {

/**
 * @brief 生成一对 ECDH 密钥（secp256r1 曲线）。
 * @return {私钥二进制串, 公钥二进制串}
 */
std::tuple<std::string, std::string> GenECDHKey();

/**
 * @brief 用己方私钥和对端公钥计算 ECDH 共享密钥。
 *
 * 共享密钥不在网络中传输，双方独立计算得到相同结果，
 * 后续用作 AES 对称加密的密钥材料。
 *
 * @param client_pri  己方私钥（二进制）
 * @param server_pub  对端公钥（二进制）
 * @return 共享密钥二进制串；失败时抛出 std::runtime_error
 */
std::string GenECDHSharedSecret(const std::string& client_pri,
                                const std::string& server_pub);

/** @brief 将二进制密钥转换为十六进制字符串（用于配置文件存储）。 */
std::string BinaryKeyToHex(const std::string& binary_key);

/** @brief 将十六进制字符串还原为二进制密钥。 */
std::string HexKeyToBinary(const std::string& hex_key);

/**
 * @brief 对称加密算法抽象接口。
 *
 * 当前实现：AESCrypt（AES-CBC 模式）。
 * 调用方通过 ECDH 协商共享密钥后，将其传入具体实现类构造函数。
 */
class Crypt {
 public:
  virtual ~Crypt() = default;

  /**
   * @brief 加密数据。
   * @param input       明文数据指针
   * @param input_size  明文字节数
   * @param output      加密结果（追加到 output）
   */
  virtual void Encrypt(const void* input, size_t input_size, std::string& output) = 0;

  /**
   * @brief 解密数据。
   * @param data  密文数据指针
   * @param size  密文字节数
   * @return 解密后的明文；失败时抛出异常
   */
  virtual std::string Decrypt(const void* data, size_t size) = 0;
};

}  // namespace crypt
}  // namespace logger

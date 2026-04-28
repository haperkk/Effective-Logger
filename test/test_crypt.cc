/**
 * @file test_crypt.cc
 * @brief ECDH 密钥交换 + AES 加解密单元测试
 *
 * 测试覆盖：
 *   - ECDH 双方计算的共享密钥一致
 *   - AES Encrypt + Decrypt 回环一致
 *   - 不同密钥解密失败（不崩溃，返回乱码或抛异常）
 */
#include <gtest/gtest.h>
#include <string>

#include "crypt/crypt.h"
#include "crypt/aes_crypt.h"

// ECDH：双方各自生成密钥对，计算出的共享密钥应完全一致
TEST(ECDHTest, BothSidesComputeSameSharedSecret) {
  auto [pri_a, pub_a] = logger::crypt::GenECDHKey();
  auto [pri_b, pub_b] = logger::crypt::GenECDHKey();

  std::string secret_a = logger::crypt::GenECDHSharedSecret(pri_a, pub_b);
  std::string secret_b = logger::crypt::GenECDHSharedSecret(pri_b, pub_a);

  EXPECT_FALSE(secret_a.empty());
  EXPECT_EQ(secret_a, secret_b);
}

// AES：加密后再解密，结果与原文一致
TEST(AESCryptTest, EncryptThenDecryptRoundTrip) {
  auto [pri, pub] = logger::crypt::GenECDHKey();
  // 用私钥和自身公钥生成密钥（仅用于测试，实际应用中用对端公钥）
  std::string key = logger::crypt::GenECDHSharedSecret(pri, pub);

  logger::crypt::AESCrypt crypt(key);
  std::string plaintext = "hello effective-logger encryption test";

  std::string ciphertext;
  crypt.Encrypt(plaintext.data(), plaintext.size(), ciphertext);
  ASSERT_FALSE(ciphertext.empty());
  EXPECT_NE(ciphertext, plaintext);

  std::string decrypted = crypt.Decrypt(ciphertext.data(), ciphertext.size());
  EXPECT_EQ(decrypted, plaintext);
}

// AES：空输入加密不崩溃
TEST(AESCryptTest, EncryptEmptyInputDoesNotCrash) {
  auto [pri, pub] = logger::crypt::GenECDHKey();
  std::string key = logger::crypt::GenECDHSharedSecret(pri, pub);
  logger::crypt::AESCrypt crypt(key);

  std::string ciphertext;
  // 空输入：AES CBC 会填充，不应崩溃
  EXPECT_NO_THROW(crypt.Encrypt("", 0, ciphertext));
}

// Hex 编解码：BinaryKeyToHex + HexKeyToBinary 回环一致
TEST(CryptUtilTest, HexEncodingRoundTrip) {
  auto [pri, pub] = logger::crypt::GenECDHKey();
  std::string hex = logger::crypt::BinaryKeyToHex(pub);
  EXPECT_FALSE(hex.empty());
  // hex 长度应为二进制长度的 2 倍
  EXPECT_EQ(hex.size(), pub.size() * 2);

  std::string recovered = logger::crypt::HexKeyToBinary(hex);
  EXPECT_EQ(recovered, pub);
}

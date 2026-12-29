#include "platform/Signatures.h"

#include <array>
#include <limits>
#include <memory>

#if defined(__APPLE__)
#include <CommonCrypto/CommonDigest.h>
#include <Security/Security.h>
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <bcrypt.h>
#include <wincrypt.h>
#else
#include <openssl/evp.h>
#include <openssl/x509.h>
#endif

namespace retroz::platform {
namespace {

using Digest = std::array<std::uint8_t, 32>;

#if defined(__APPLE__)
bool sha256(std::span<const std::uint8_t> bytes, Digest& out) {
    return bytes.size() <= std::numeric_limits<CC_LONG>::max() &&
           CC_SHA256(bytes.data(), static_cast<CC_LONG>(bytes.size()), out.data());
}

struct ReleaseCF {
    void operator()(CFTypeRef object) const { CFRelease(object); }
};

#elif defined(_WIN32)
bool sha256(std::span<const std::uint8_t> bytes, Digest& out) {
    if (bytes.size() > std::numeric_limits<ULONG>::max()) return false;
    BCRYPT_ALG_HANDLE provider = nullptr;
    if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0)
        return false;
    const auto status =
        BCryptHash(provider, nullptr, 0, const_cast<PUCHAR>(bytes.data()),
                   static_cast<ULONG>(bytes.size()), out.data(), static_cast<ULONG>(out.size()));
    BCryptCloseAlgorithmProvider(provider, 0);
    return status == 0;
}
#else
bool sha256(std::span<const std::uint8_t> bytes, Digest& out) {
    unsigned size = 0;
    return EVP_Digest(bytes.data(), bytes.size(), out.data(), &size, EVP_sha256(), nullptr) == 1 &&
           size == out.size();
}
#endif

} // namespace

std::string sha256Hex(std::span<const std::uint8_t> bytes) {
    Digest digest{};
    if (!sha256(bytes, digest)) return {};
    constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(2 * digest.size());
    for (const auto byte : digest) {
        hex.push_back(digits[byte >> 4]);
        hex.push_back(digits[byte & 0xf]);
    }
    return hex;
}

bool verifyRsaSha256(std::span<const std::uint8_t> bytes, std::span<const std::uint8_t> signature,
                     std::span<const std::uint8_t> publicKeyDer) {
    if (bytes.empty() || signature.empty() || publicKeyDer.empty()) return false;
#if defined(__APPLE__)
    const auto lengthLimit = static_cast<std::size_t>(std::numeric_limits<CFIndex>::max());
    if (bytes.size() > lengthLimit || signature.size() > lengthLimit ||
        publicKeyDer.size() > lengthLimit)
        return false;
    const auto data = [](std::span<const std::uint8_t> block) {
        return std::unique_ptr<const __CFData, ReleaseCF>(
            CFDataCreate(kCFAllocatorDefault, block.data(), static_cast<CFIndex>(block.size())));
    };
    const auto keyBytes = data(publicKeyDer);
    const void* keys[] = {kSecAttrKeyType, kSecAttrKeyClass};
    const void* values[] = {kSecAttrKeyTypeRSA, kSecAttrKeyClassPublic};
    const std::unique_ptr<const __CFDictionary, ReleaseCF> attributes(
        CFDictionaryCreate(kCFAllocatorDefault, keys, values, 2, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks));
    if (!keyBytes || !attributes) return false;
    const std::unique_ptr<__SecKey, ReleaseCF> key(
        SecKeyCreateWithData(keyBytes.get(), attributes.get(), nullptr));
    const auto message = data(bytes);
    const auto signedDigest = data(signature);
    return key && message && signedDigest &&
           SecKeyVerifySignature(key.get(), kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256,
                                 message.get(), signedDigest.get(), nullptr);
#elif defined(_WIN32)
    if (publicKeyDer.size() > std::numeric_limits<DWORD>::max() ||
        signature.size() > std::numeric_limits<ULONG>::max())
        return false;
    PCERT_PUBLIC_KEY_INFO info = nullptr;
    DWORD length = 0;
    if (!CryptDecodeObjectEx(X509_ASN_ENCODING, X509_PUBLIC_KEY_INFO, publicKeyDer.data(),
                             static_cast<DWORD>(publicKeyDer.size()), CRYPT_DECODE_ALLOC_FLAG,
                             nullptr, &info, &length)) {
        return false;
    }
    BCRYPT_KEY_HANDLE key = nullptr;
    const bool imported = CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING, info, 0, nullptr, &key);
    LocalFree(info);
    if (!imported) return false;
    Digest digest{};
    BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM};
    const bool valid =
        sha256(bytes, digest) &&
        BCryptVerifySignature(key, &padding, digest.data(), static_cast<ULONG>(digest.size()),
                              const_cast<PUCHAR>(signature.data()),
                              static_cast<ULONG>(signature.size()), BCRYPT_PAD_PKCS1) == 0;
    BCryptDestroyKey(key);
    return valid;
#else
    if (publicKeyDer.size() > static_cast<std::size_t>(std::numeric_limits<long>::max()))
        return false;
    const auto* rawKey = publicKeyDer.data();
    const std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(
        d2i_PUBKEY(nullptr, &rawKey, static_cast<long>(publicKeyDer.size())), &EVP_PKEY_free);
    const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(),
                                                                          &EVP_MD_CTX_free);
    return key && rawKey == publicKeyDer.data() + publicKeyDer.size() && context &&
           EVP_PKEY_base_id(key.get()) == EVP_PKEY_RSA &&
           EVP_DigestVerifyInit(context.get(), nullptr, EVP_sha256(), nullptr, key.get()) == 1 &&
           EVP_DigestVerify(context.get(), signature.data(), signature.size(), bytes.data(),
                            bytes.size()) == 1;
#endif
}

} // namespace retroz::platform

#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace MikuMikuDesktopPerch::Visit::Crypto
{
    // What visiting needs from Windows' own cryptography (CNG, bcrypt.dll): an ECDH P-256 key
    // pair for each connection, HMAC-SHA256 to derive keys and prove the pairing code, AES-256-GCM
    // for every message after that, and random numbers.
    using Bytes32=std::array<std::uint8_t,32>;
    using PublicKey=std::array<std::uint8_t,64>;   // X then Y, big-endian

    bool Random(void* to,size_t size);

    class KeyPair
    {
    public:
        KeyPair();
        ~KeyPair();
        KeyPair(const KeyPair&)=delete;
        KeyPair& operator=(const KeyPair&)=delete;
        bool Make();
        const PublicKey& Public() const {return pub;}
        // SHA-256 of the shared secret with the other side's public key; false when that key is
        // not a point of the curve.
        bool Agree(const PublicKey& theirs,Bytes32& shared) const;
    private:
        void* key=nullptr;   // BCRYPT_KEY_HANDLE
        PublicKey pub{};
    };

    // HMAC-SHA256 of the parts, one after another.
    struct Part {const void* data;size_t size;};
    Bytes32 Hmac(const Bytes32& key,std::initializer_list<Part> parts);
    bool Same(const std::uint8_t* a,const std::uint8_t* b,size_t size);   // in constant time

    // AES-256-GCM, one direction: each message's nonce is its number in that direction, so a
    // message replayed, dropped or reordered does not open.
    class Cipher
    {
    public:
        Cipher();
        ~Cipher();
        Cipher(const Cipher&)=delete;
        Cipher& operator=(const Cipher&)=delete;
        bool Set(const Bytes32& key);
        static constexpr size_t Tag=16;
        // out: the sealed message (the text then its 16-byte tag).
        bool Seal(const std::uint8_t* text,size_t size,std::vector<std::uint8_t>& out);
        // False when it was not sealed with this key as the next message.
        bool Open(const std::uint8_t* sealed,size_t size,std::vector<std::uint8_t>& out);
    private:
        void* key=nullptr;   // BCRYPT_KEY_HANDLE
        std::uint64_t count=0;
    };
}

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include "VisitCrypto.hpp"
#include <cstring>
#pragma comment(lib,"bcrypt.lib")

namespace MikuMikuDesktopPerch::Visit::Crypto
{
    namespace
    {
        struct Algorithms
        {
            BCRYPT_ALG_HANDLE ecdh=nullptr,hmac=nullptr,aes=nullptr;
            bool ok=false;
        };
        // Opened once; CNG's algorithm handles may be used from any thread.
        const Algorithms& Algs()
        {
            static const Algorithms algorithms=[]{
                Algorithms a;
                a.ok=BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&a.ecdh,BCRYPT_ECDH_P256_ALGORITHM,nullptr,0))&&
                     BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&a.hmac,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG))&&
                     BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&a.aes,BCRYPT_AES_ALGORITHM,nullptr,0))&&
                     BCRYPT_SUCCESS(BCryptSetProperty(a.aes,BCRYPT_CHAINING_MODE,reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                                                      sizeof(BCRYPT_CHAIN_MODE_GCM),0));
                return a;
            }();
            return algorithms;
        }
    }

    bool Random(void* to,size_t size)
    {
        return BCRYPT_SUCCESS(BCryptGenRandom(nullptr,static_cast<PUCHAR>(to),static_cast<ULONG>(size),BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    }

    // ---- ECDH P-256 ------------------------------------------------------------------------

    KeyPair::KeyPair()=default;
    KeyPair::~KeyPair(){if(key)BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(key));}

    bool KeyPair::Make()
    {
        if(!Algs().ok)return false;
        BCRYPT_KEY_HANDLE handle=nullptr;
        if(!BCRYPT_SUCCESS(BCryptGenerateKeyPair(Algs().ecdh,&handle,256,0)))return false;
        key=handle;
        if(!BCRYPT_SUCCESS(BCryptFinalizeKeyPair(handle,0)))return false;
        std::uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB)+64]{};
        ULONG size=0;
        if(!BCRYPT_SUCCESS(BCryptExportKey(handle,nullptr,BCRYPT_ECCPUBLIC_BLOB,blob,sizeof(blob),&size,0))||size!=sizeof(blob))return false;
        std::memcpy(pub.data(),blob+sizeof(BCRYPT_ECCKEY_BLOB),64);
        return true;
    }

    bool KeyPair::Agree(const PublicKey& theirs,Bytes32& shared) const
    {
        if(!key)return false;
        std::uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB)+64]{};
        BCRYPT_ECCKEY_BLOB header{BCRYPT_ECDH_PUBLIC_P256_MAGIC,32};
        std::memcpy(blob,&header,sizeof(header));
        std::memcpy(blob+sizeof(header),theirs.data(),64);
        BCRYPT_KEY_HANDLE peer=nullptr;
        // The import refuses a point that is not on the curve.
        if(!BCRYPT_SUCCESS(BCryptImportKeyPair(Algs().ecdh,nullptr,BCRYPT_ECCPUBLIC_BLOB,&peer,blob,sizeof(blob),0)))return false;
        BCRYPT_SECRET_HANDLE secret=nullptr;
        bool ok=BCRYPT_SUCCESS(BCryptSecretAgreement(static_cast<BCRYPT_KEY_HANDLE>(key),peer,&secret,0));
        if(ok)
        {
            BCryptBuffer hash{static_cast<ULONG>(sizeof(BCRYPT_SHA256_ALGORITHM)),KDF_HASH_ALGORITHM,const_cast<wchar_t*>(BCRYPT_SHA256_ALGORITHM)};
            BCryptBufferDesc parameters{BCRYPTBUFFER_VERSION,1,&hash};
            ULONG got=0;
            ok=BCRYPT_SUCCESS(BCryptDeriveKey(secret,BCRYPT_KDF_HASH,&parameters,shared.data(),static_cast<ULONG>(shared.size()),&got,0))&&got==shared.size();
            BCryptDestroySecret(secret);
        }
        BCryptDestroyKey(peer);
        return ok;
    }

    // ---- HMAC-SHA256 -----------------------------------------------------------------------

    Bytes32 Hmac(const Bytes32& key,std::initializer_list<Part> parts)
    {
        Bytes32 out{};
        BCRYPT_HASH_HANDLE hash=nullptr;
        if(!Algs().ok||!BCRYPT_SUCCESS(BCryptCreateHash(Algs().hmac,&hash,nullptr,0,const_cast<PUCHAR>(key.data()),static_cast<ULONG>(key.size()),0)))
        {
            Random(out.data(),out.size());   // never a value the other side could match
            return out;
        }
        for(const Part& p:parts)
            if(p.size)BCryptHashData(hash,static_cast<PUCHAR>(const_cast<void*>(p.data)),static_cast<ULONG>(p.size),0);
        if(!BCRYPT_SUCCESS(BCryptFinishHash(hash,out.data(),static_cast<ULONG>(out.size()),0)))Random(out.data(),out.size());
        BCryptDestroyHash(hash);
        return out;
    }

    bool Same(const std::uint8_t* a,const std::uint8_t* b,size_t size)
    {
        std::uint8_t differ=0;
        for(size_t i=0;i<size;++i)differ|=a[i]^b[i];
        return differ==0;
    }

    // ---- AES-256-GCM -----------------------------------------------------------------------

    Cipher::Cipher()=default;
    Cipher::~Cipher(){if(key)BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(key));}

    bool Cipher::Set(const Bytes32& k)
    {
        if(key){BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(key));key=nullptr;}
        count=0;
        BCRYPT_KEY_HANDLE handle=nullptr;
        if(!Algs().ok||!BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(Algs().aes,&handle,nullptr,0,const_cast<PUCHAR>(k.data()),static_cast<ULONG>(k.size()),0)))return false;
        key=handle;
        return true;
    }

    namespace
    {
        void NonceOf(std::uint64_t count,std::uint8_t nonce[12])
        {
            std::memset(nonce,0,12);
            for(int i=0;i<8;++i)nonce[11-i]=static_cast<std::uint8_t>(count>>(8*i));
        }
    }

    bool Cipher::Seal(const std::uint8_t* text,size_t size,std::vector<std::uint8_t>& out)
    {
        if(!key||size==0)return false;
        std::uint8_t nonce[12],tag[Tag]{};
        NonceOf(count,nonce);
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce=nonce;info.cbNonce=sizeof(nonce);
        info.pbTag=tag;info.cbTag=sizeof(tag);
        out.resize(size+Tag);
        ULONG got=0;
        if(!BCRYPT_SUCCESS(BCryptEncrypt(static_cast<BCRYPT_KEY_HANDLE>(key),const_cast<PUCHAR>(text),static_cast<ULONG>(size),&info,nullptr,0,
                                         out.data(),static_cast<ULONG>(size),&got,0))||got!=size)return false;
        std::memcpy(out.data()+size,tag,Tag);
        ++count;
        return true;
    }

    bool Cipher::Open(const std::uint8_t* sealed,size_t size,std::vector<std::uint8_t>& out)
    {
        if(!key||size<=Tag)return false;
        const size_t length=size-Tag;
        std::uint8_t nonce[12],tag[Tag];
        NonceOf(count,nonce);
        std::memcpy(tag,sealed+length,Tag);
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce=nonce;info.cbNonce=sizeof(nonce);
        info.pbTag=tag;info.cbTag=sizeof(tag);
        out.resize(length);
        ULONG got=0;
        if(!BCRYPT_SUCCESS(BCryptDecrypt(static_cast<BCRYPT_KEY_HANDLE>(key),const_cast<PUCHAR>(sealed),static_cast<ULONG>(length),&info,nullptr,0,
                                         out.data(),static_cast<ULONG>(length),&got,0))||got!=length)return false;
        ++count;
        return true;
    }
}

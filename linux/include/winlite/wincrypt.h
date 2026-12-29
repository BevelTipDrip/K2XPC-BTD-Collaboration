// The part of Crypt32 that online play uses (linux/src/wincrypt.cpp): certificates by Mbed TLS, base64 and hex, and secrets that only this user of this PC can read
#pragma once
#include "windows.h"
struct CRYPT_DATA_BLOB { DWORD cbData; BYTE* pbData; }; typedef CRYPT_DATA_BLOB DATA_BLOB, CERT_NAME_BLOB; struct CRYPT_BIT_BLOB { DWORD cbData; BYTE* pbData; DWORD cUnusedBits; };
struct CRYPT_ALGORITHM_IDENTIFIER { char* pszObjId; }; struct CERT_PUBLIC_KEY_INFO { CRYPT_ALGORITHM_IDENTIFIER Algorithm; CRYPT_BIT_BLOB PublicKey; const void* whole; DWORD wholeSize; }; // whole: as it stands in the certificate, in DER
struct CERT_INFO { CRYPT_ALGORITHM_IDENTIFIER SignatureAlgorithm; CERT_NAME_BLOB Issuer, Subject; CERT_PUBLIC_KEY_INFO SubjectPublicKeyInfo; };
struct CERT_CONTEXT { DWORD dwCertEncodingType; BYTE* pbCertEncoded; DWORD cbCertEncoded; CERT_INFO* pCertInfo; void* hCertStore; }; typedef const CERT_CONTEXT* PCCERT_CONTEXT;
#define X509_ASN_ENCODING 1
#define X509_PUBLIC_KEY_INFO ((LPCSTR)8)
#define CRYPT_ENCODE_ALLOC_FLAG 0x8000
#define CRYPTPROTECT_UI_FORBIDDEN 1
#define szOID_RSA_RSA "1.2.840.113549.1.1.1"
#define szOID_RSA_SHA1RSA "1.2.840.113549.1.1.5"
#define szOID_RSA_SHA256RSA "1.2.840.113549.1.1.11"
#define szOID_RSA_SHA384RSA "1.2.840.113549.1.1.12"
#define szOID_RSA_SHA512RSA "1.2.840.113549.1.1.13"
enum : DWORD { CRYPT_STRING_BASE64HEADER = 0, CRYPT_STRING_BASE64 = 1, CRYPT_STRING_HEXRAW = 12, CRYPT_STRING_NOCRLF = 0x40000000, CRYPT_VERIFY_CERT_SIGN_SUBJECT_CERT = 2, CRYPT_VERIFY_CERT_SIGN_ISSUER_CERT = 2 };
PCCERT_CONTEXT CertCreateCertificateContext(DWORD, const BYTE* p, DWORD n); BOOL CertFreeCertificateContext(PCCERT_CONTEXT c); BOOL CertCompareCertificateName(DWORD, CERT_NAME_BLOB* a, CERT_NAME_BLOB* b); DWORD CertGetPublicKeyLength(DWORD, CERT_PUBLIC_KEY_INFO* k); // bits
BOOL CryptVerifyCertificateSignatureEx(uintptr_t, DWORD, DWORD, void* subject, DWORD, void* issuer, DWORD, void*); BOOL CryptHashCertificate2(LPCWSTR sha256, DWORD, void*, const BYTE* p, DWORD n, BYTE* h, DWORD* hn); BOOL CryptEncodeObjectEx(DWORD, LPCSTR what, const void* k, DWORD, void*, void* out, DWORD* n);
BOOL CryptStringToBinaryA(const char* s, DWORD n, DWORD how, BYTE* out, DWORD* room, DWORD*, DWORD*); BOOL CryptBinaryToStringA(const BYTE* p, DWORD n, DWORD how, char* out, DWORD* room);
// Linux has nothing like DPAPI that is there in Game Mode: a random secret of this user, in a file nobody else may read (~/.local/share/K2XPC/online-secret), seals them. As on Windows, a settings file that goes to another PC tells nothing there
BOOL CryptProtectData(DATA_BLOB* in, LPCWSTR, DATA_BLOB*, void*, void*, DWORD, DATA_BLOB* out); BOOL CryptUnprotectData(DATA_BLOB* in, LPWSTR*, DATA_BLOB*, void*, void*, DWORD, DATA_BLOB* out);

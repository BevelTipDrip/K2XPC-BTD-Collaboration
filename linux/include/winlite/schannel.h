#pragma once
#include "security.h"
enum : ULONG { SECPKG_ATTR_STREAM_SIZES = 4, SECPKG_ATTR_REMOTE_CERT_CONTEXT = 0x53, SECPKG_ATTR_CIPHER_INFO = 0x64, SECPKGCONTEXT_CIPHERINFO_V1 = 1, SCHANNEL_SHUTDOWN = 1, SCHANNEL_CRED_VERSION = 4, SCH_CREDENTIALS_VERSION = 5, SP_PROT_TLS1_2_CLIENT = 0x800, SP_PROT_TLS1_3_CLIENT = 0x2000,
    SCH_CRED_MANUAL_CRED_VALIDATION = 8, SCH_CRED_NO_DEFAULT_CREDS = 0x10, SCH_USE_STRONG_CRYPTO = 0x400000 };
struct SecPkgContext_StreamSizes { ULONG cbHeader, cbTrailer, cbMaximumMessage, cBuffers, cbBlockSize; }; struct SecPkgContext_CipherInfo { DWORD dwVersion, dwProtocol, dwCipherSuite, dwBaseCipherSuite; WCHAR szCipherSuite[64]; };
struct TLS_PARAMETERS { DWORD cAlpnIds; void* rgstrAlpnIds; DWORD grbitDisabledProtocols; }; struct SCHANNEL_CRED { DWORD dwVersion, dwFlags; }; struct SCH_CREDENTIALS { DWORD dwVersion, dwFlags, cTlsParameters; TLS_PARAMETERS* pTlsParameters; };

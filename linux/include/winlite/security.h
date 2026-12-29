// The part of Windows' TLS (Schannel) that online play uses, by Mbed TLS (linux/src/wincrypt.cpp): a client whose caller checks the certificate and moves the bytes itself. TLS 1.2 with ECDHE and GCM, or 1.3
#pragma once
#include "wincrypt.h"
typedef LONG SECURITY_STATUS; struct SecHandle { ULONG_PTR dwLower, dwUpper; }; typedef SecHandle CredHandle, CtxtHandle; struct SecBuffer { ULONG cbBuffer, BufferType; void* pvBuffer; }; struct SecBufferDesc { ULONG ulVersion, cBuffers; SecBuffer* pBuffers; };
#define UNISP_NAME_A "Microsoft Unified Security Protocol Provider"
enum : ULONG { SECBUFFER_VERSION = 0, SECPKG_CRED_OUTBOUND = 2, SECBUFFER_EMPTY = 0, SECBUFFER_DATA = 1, SECBUFFER_TOKEN = 2, SECBUFFER_EXTRA = 5, SECBUFFER_STREAM_TRAILER = 6, SECBUFFER_STREAM_HEADER = 7, SECBUFFER_APPLICATION_PROTOCOLS = 18,
    ISC_REQ_REPLAY_DETECT = 4, ISC_REQ_SEQUENCE_DETECT = 8, ISC_REQ_CONFIDENTIALITY = 0x10, ISC_REQ_USE_SUPPLIED_CREDS = 0x80, ISC_REQ_ALLOCATE_MEMORY = 0x100, ISC_REQ_STREAM = 0x8000, ISC_REQ_MANUAL_CRED_VALIDATION = 0x80000 };
enum : LONG { SEC_E_OK = 0, SEC_I_CONTINUE_NEEDED = 0x00090312, SEC_I_CONTEXT_EXPIRED = 0x00090317, SEC_I_RENEGOTIATE = 0x00090321, SEC_E_INVALID_HANDLE = (LONG)0x80090301, SEC_E_INVALID_TOKEN = (LONG)0x80090308, SEC_E_INCOMPLETE_MESSAGE = (LONG)0x80090318, SEC_E_DECRYPT_FAILURE = (LONG)0x80090330 };
SECURITY_STATUS AcquireCredentialsHandleA(char*, char*, ULONG, void*, void*, void*, void*, CredHandle* c, void*); SECURITY_STATUS FreeCredentialsHandle(CredHandle*);
SECURITY_STATUS InitializeSecurityContextA(CredHandle*, CtxtHandle* c, char* host, ULONG, ULONG, ULONG, SecBufferDesc* in, ULONG, CtxtHandle* made, SecBufferDesc* out, ULONG*, void*); SECURITY_STATUS DeleteSecurityContext(CtxtHandle* c); SECURITY_STATUS FreeContextBuffer(void* p);
SECURITY_STATUS ApplyControlToken(CtxtHandle* c, SecBufferDesc* d); SECURITY_STATUS QueryContextAttributes(CtxtHandle* c, ULONG what, void* out); SECURITY_STATUS EncryptMessage(CtxtHandle* c, ULONG, SecBufferDesc* d, ULONG); SECURITY_STATUS DecryptMessage(CtxtHandle* c, SecBufferDesc* d, ULONG, ULONG*);

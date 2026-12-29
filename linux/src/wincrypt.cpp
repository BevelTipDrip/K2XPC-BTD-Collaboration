// Windows' cryptography, certificates and TLS for the online code, by Mbed TLS (linux/mbedtls). See bcrypt.h, wincrypt.h and security.h in linux/include/winlite.
#define MBEDTLS_ALLOW_PRIVATE_ACCESS // the parts of a certificate its signature is checked with
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_ciphersuites.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>
#include "bcrypt.h"
#include "schannel.h"
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <fcntl.h>
#include <filesystem>
#include <mutex>
#include <string_view>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

static bool ready() { static const bool ok = psa_crypto_init() == PSA_SUCCESS; return ok; }
constexpr NTSTATUS BAD = (NTSTATUS)0xC0000001, BAD_TAG = (NTSTATUS)0xC000A002, BAD_SIGNATURE = (NTSTATUS)0xC000A000, INVALID = (NTSTATUS)0xC000000D;

// ---- BCrypt
namespace { enum Kind { AES, P256_KEY }; struct Alg { Kind kind; }; struct Key { Kind kind; psa_key_id_t id = 0; ~Key() { if (id) psa_destroy_key(id); } }; }
NTSTATUS BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE* a, LPCWSTR id, LPCWSTR, ULONG) { const bool aes = !wcscmp(id, BCRYPT_AES_ALGORITHM); if (!ready() || (!aes && wcscmp(id, BCRYPT_ECDSA_P256_ALGORITHM))) return BAD; *a = new Alg{ aes ? AES : P256_KEY }; return 0; }
NTSTATUS BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE a, ULONG) { delete (Alg*)a; return 0; } NTSTATUS BCryptSetProperty(BCRYPT_HANDLE, LPCWSTR, PUCHAR, ULONG, ULONG) { return 0; } // GCM is the only mode there is
NTSTATUS BCryptGenerateSymmetricKey(BCRYPT_ALG_HANDLE a, BCRYPT_KEY_HANDLE* k, PUCHAR, ULONG, PUCHAR secret, ULONG n, ULONG) {
    if (((Alg*)a)->kind != AES || n != 32) return INVALID; psa_key_attributes_t t = PSA_KEY_ATTRIBUTES_INIT; psa_set_key_type(&t, PSA_KEY_TYPE_AES); psa_set_key_usage_flags(&t, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT); psa_set_key_algorithm(&t, PSA_ALG_GCM);
    auto* q = new Key{ AES }; if (psa_import_key(&t, secret, n, &q->id)) { q->id = 0; delete q; return BAD; } *k = q; return 0; }
NTSTATUS BCryptDestroyKey(BCRYPT_KEY_HANDLE k) { delete (Key*)k; return 0; }
NTSTATUS BCryptEncrypt(BCRYPT_KEY_HANDLE k, PUCHAR in, ULONG n, void* info, PUCHAR, ULONG, PUCHAR out, ULONG room, ULONG* done, ULONG) {
    const auto& i = *(const BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO*)info; if (i.cbTag != 16 || room < n) return INVALID; const bool one = i.pbTag == out + n; std::vector<uint8_t> b; if (!one) b.resize((size_t)n + 16); size_t l = 0; // the tag usually stands right behind
    if (psa_aead_encrypt(((Key*)k)->id, PSA_ALG_GCM, i.pbNonce, i.cbNonce, i.pbAuthData, i.cbAuthData, in, n, one ? out : b.data(), (size_t)n + 16, &l) || l != (size_t)n + 16) return BAD; if (!one) { memcpy(out, b.data(), n); memcpy(i.pbTag, b.data() + n, 16); } *done = n; return 0; }
NTSTATUS BCryptDecrypt(BCRYPT_KEY_HANDLE k, PUCHAR in, ULONG n, void* info, PUCHAR, ULONG, PUCHAR out, ULONG room, ULONG* done, ULONG) {
    const auto& i = *(const BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO*)info; if (i.cbTag != 16 || room < n) return INVALID; static thread_local std::vector<uint8_t> b; b.resize((size_t)n + 16); memcpy(b.data(), in, n); memcpy(b.data() + n, i.pbTag, 16); size_t l = 0; uint8_t none;
    if (psa_aead_decrypt(((Key*)k)->id, PSA_ALG_GCM, i.pbNonce, i.cbNonce, i.pbAuthData, i.cbAuthData, b.data(), b.size(), out ? out : &none, room, &l) || l != n) return BAD_TAG; *done = n; return 0; }
static psa_key_attributes_t p256(bool whole) { psa_key_attributes_t t = PSA_KEY_ATTRIBUTES_INIT; psa_set_key_type(&t, whole ? PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1) : PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1)); psa_set_key_bits(&t, 256);
    psa_set_key_usage_flags(&t, whole ? PSA_KEY_USAGE_SIGN_HASH | PSA_KEY_USAGE_VERIFY_HASH | PSA_KEY_USAGE_EXPORT : PSA_KEY_USAGE_VERIFY_HASH); psa_set_key_algorithm(&t, PSA_ALG_ECDSA(PSA_ALG_ANY_HASH)); return t; }
NTSTATUS BCryptImportKeyPair(BCRYPT_ALG_HANDLE a, BCRYPT_KEY_HANDLE, LPCWSTR kind, BCRYPT_KEY_HANDLE* k, PUCHAR blob, ULONG n, ULONG) { // like Windows without a look at whether the halves of a whole key belong together
    const bool whole = !wcscmp(kind, BCRYPT_ECCPRIVATE_BLOB); BCRYPT_ECCKEY_BLOB h; if (((Alg*)a)->kind != P256_KEY || n != (whole ? 104u : 72u)) return INVALID; memcpy(&h, blob, 8); if (h.cbKey != 32 || h.dwMagic != (whole ? BCRYPT_ECDSA_PRIVATE_P256_MAGIC : BCRYPT_ECDSA_PUBLIC_P256_MAGIC)) return INVALID;
    uint8_t point[65] = { 4 }; memcpy(point + 1, blob + 8, 64); const psa_key_attributes_t open = p256(false), all = p256(true); auto* q = new Key{ P256_KEY }; if (psa_import_key(&open, point, 65, &q->id)) { q->id = 0; delete q; return INVALID; } // on the curve
    if (whole) { psa_destroy_key(q->id); if (psa_import_key(&all, blob + 72, 32, &q->id)) { q->id = 0; delete q; return INVALID; } } *k = q; return 0; }
NTSTATUS BCryptGenerateKeyPair(BCRYPT_ALG_HANDLE a, BCRYPT_KEY_HANDLE* k, ULONG bits, ULONG) { if (((Alg*)a)->kind != P256_KEY || bits != 256) return INVALID; const psa_key_attributes_t t = p256(true); auto* q = new Key{ P256_KEY }; if (psa_generate_key(&t, &q->id)) { q->id = 0; delete q; return BAD; } *k = q; return 0; }
NTSTATUS BCryptFinalizeKeyPair(BCRYPT_KEY_HANDLE, ULONG) { return 0; }
NTSTATUS BCryptExportKey(BCRYPT_KEY_HANDLE k, BCRYPT_KEY_HANDLE, LPCWSTR kind, PUCHAR out, ULONG room, ULONG* n, ULONG) {
    if (wcscmp(kind, BCRYPT_ECCPRIVATE_BLOB) || room < 104) return INVALID; const BCRYPT_ECCKEY_BLOB h{ BCRYPT_ECDSA_PRIVATE_P256_MAGIC, 32 }; uint8_t point[65]; size_t l; const psa_key_id_t id = ((Key*)k)->id;
    if (psa_export_public_key(id, point, 65, &l) || l != 65 || psa_export_key(id, out + 72, 32, &l) || l != 32) return BAD; memcpy(out, &h, 8); memcpy(out + 8, point + 1, 64); *n = 104; return 0; }
static psa_algorithm_t ecdsa(ULONG n) { return n == 20 ? PSA_ALG_ECDSA(PSA_ALG_SHA_1) : n == 32 ? PSA_ALG_ECDSA(PSA_ALG_SHA_256) : 0; }
NTSTATUS BCryptSignHash(BCRYPT_KEY_HANDLE k, void*, PUCHAR h, ULONG n, PUCHAR sig, ULONG room, ULONG* done, ULONG) { size_t l = 0; if (!ecdsa(n) || psa_sign_hash(((Key*)k)->id, ecdsa(n), h, n, sig, room, &l)) return BAD; *done = (ULONG)l; return 0; }
NTSTATUS BCryptVerifySignature(BCRYPT_KEY_HANDLE k, void*, PUCHAR h, ULONG n, PUCHAR sig, ULONG sn, ULONG) { return ecdsa(n) && !psa_verify_hash(((Key*)k)->id, ecdsa(n), h, n, sig, sn) ? 0 : BAD_SIGNATURE; }
NTSTATUS BCryptHash(BCRYPT_ALG_HANDLE a, PUCHAR, ULONG, PUCHAR in, ULONG n, PUCHAR out, ULONG room) { size_t l; return ready() && (a == BCRYPT_SHA256_ALG_HANDLE || a == BCRYPT_SHA1_ALG_HANDLE) && !psa_hash_compute(a == BCRYPT_SHA1_ALG_HANDLE ? PSA_ALG_SHA_1 : PSA_ALG_SHA_256, in, n, out, room, &l) ? 0 : BAD; }
NTSTATUS BCryptGenRandom(BCRYPT_ALG_HANDLE, PUCHAR out, ULONG n, ULONG) { return ready() && !psa_generate_random(out, n) ? 0 : BAD; }

// ---- certificates
namespace {
struct Cert : CERT_CONTEXT { CERT_INFO info{}; mbedtls_x509_crt c; std::string sig, key; std::atomic<int> refs{ 1 }; Cert() { mbedtls_x509_crt_init(&c); } ~Cert() { mbedtls_x509_crt_free(&c); } };
std::string dotted(const uint8_t* p, size_t n) { std::string s; uint64_t v = 0; bool first = true; for (size_t i = 0; i < n; i++) { v = v << 7 | (p[i] & 127); if (p[i] & 128) continue; if (first) { const uint64_t a = std::min<uint64_t>(v / 40, 2); s = std::to_string(a) + "." + std::to_string(v - a * 40); first = false; } else s += "." + std::to_string(v); v = 0; } return s; }
bool item(std::string_view& d, uint8_t tag, std::string_view& in) { // DER: takes the first thing off d
    if (d.size() < 2 || (uint8_t)d[0] != tag) return false; size_t n = (uint8_t)d[1], at = 2; if (n & 128) { size_t k = n & 127; if (k > 3 || d.size() < 2 + k) return false; n = 0; while (k--) n = n << 8 | (uint8_t)d[at++]; } if (d.size() - at < n) return false; in = d.substr(at, n); d.remove_prefix(at + n); return true; }
}
PCCERT_CONTEXT CertCreateCertificateContext(DWORD, const BYTE* p, DWORD n) {
    if (!ready()) return nullptr; auto* c = new Cert; if (mbedtls_x509_crt_parse_der(&c->c, p, n)) { delete c; return nullptr; } auto& x = c->c; std::string_view whole((const char*)x.pk_raw.p, x.pk_raw.len), in, alg, oid, bits; if (!item(whole, 0x30, in) || !item(in, 0x30, alg) || !item(alg, 6, oid) || !item(in, 3, bits) || bits.empty()) { delete c; return nullptr; }
    c->sig = dotted(x.sig_oid.p, x.sig_oid.len); c->key = dotted((const uint8_t*)oid.data(), oid.size()); auto& i = c->info; i.SignatureAlgorithm.pszObjId = c->sig.data(); i.Issuer = { (DWORD)x.issuer_raw.len, x.issuer_raw.p }; i.Subject = { (DWORD)x.subject_raw.len, x.subject_raw.p };
    i.SubjectPublicKeyInfo = { { c->key.data() }, { (DWORD)bits.size() - 1, (BYTE*)bits.data() + 1, (uint8_t)bits[0] }, x.pk_raw.p, (DWORD)x.pk_raw.len }; c->dwCertEncodingType = X509_ASN_ENCODING; c->pbCertEncoded = x.raw.p; c->cbCertEncoded = (DWORD)x.raw.len; c->pCertInfo = &i; c->hCertStore = nullptr; return c; }
BOOL CertFreeCertificateContext(PCCERT_CONTEXT c) { if (auto* k = const_cast<Cert*>(static_cast<const Cert*>(c)); k && !--k->refs) delete k; return TRUE; }
BOOL CertCompareCertificateName(DWORD, CERT_NAME_BLOB* a, CERT_NAME_BLOB* b) { return a->cbData == b->cbData && !memcmp(a->pbData, b->pbData, a->cbData); }
DWORD CertGetPublicKeyLength(DWORD, CERT_PUBLIC_KEY_INFO* k) { mbedtls_pk_context p; mbedtls_pk_init(&p); const DWORD n = mbedtls_pk_parse_public_key(&p, (const uint8_t*)k->whole, k->wholeSize) ? 0 : (DWORD)mbedtls_pk_get_bitlen(&p); mbedtls_pk_free(&p); return n; }
BOOL CryptVerifyCertificateSignatureEx(uintptr_t, DWORD, DWORD, void* subject, DWORD, void* issuer, DWORD, void*) {
    auto& s = static_cast<Cert*>((CERT_CONTEXT*)subject)->c; auto& i = static_cast<Cert*>((CERT_CONTEXT*)issuer)->c; psa_algorithm_t a; switch (s.sig_md) { case MBEDTLS_MD_SHA1: a = PSA_ALG_SHA_1; break; case MBEDTLS_MD_SHA256: a = PSA_ALG_SHA_256; break; case MBEDTLS_MD_SHA384: a = PSA_ALG_SHA_384; break; case MBEDTLS_MD_SHA512: a = PSA_ALG_SHA_512; break; default: return FALSE; }
    uint8_t h[64]; size_t n; return !psa_hash_compute(a, s.tbs.p, s.tbs.len, h, sizeof h, &n) && mbedtls_pk_can_do_psa(&i.pk, s.sig_pk == MBEDTLS_PK_SIGALG_RSA_PKCS1V15 ? PSA_ALG_RSA_PKCS1V15_SIGN(a) : s.sig_pk == MBEDTLS_PK_SIGALG_RSA_PSS ? PSA_ALG_RSA_PSS(a) : PSA_ALG_ECDSA(a), PSA_KEY_USAGE_VERIFY_HASH) && !mbedtls_pk_verify_ext(s.sig_pk, &i.pk, s.sig_md, h, n, s.sig.p, s.sig.len); }
BOOL CryptHashCertificate2(LPCWSTR, DWORD, void*, const BYTE* p, DWORD n, BYTE* h, DWORD* hn) { size_t l; if (!ready() || *hn < 32 || psa_hash_compute(PSA_ALG_SHA_256, p, n, h, 32, &l)) return FALSE; *hn = 32; return TRUE; }
BOOL CryptEncodeObjectEx(DWORD, LPCSTR what, const void* k, DWORD, void*, void* out, DWORD* n) { if (what != X509_PUBLIC_KEY_INFO) return FALSE; const auto& i = *(const CERT_PUBLIC_KEY_INFO*)k; void* p = LocalAlloc(0, i.wholeSize); memcpy(p, i.whole, i.wholeSize); *(void**)out = p; *n = i.wholeSize; return TRUE; }

// ---- texts
static int digit64(char c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; }
static bool from64(std::string_view s, std::string& o) {
    uint32_t v = 0; int n = 0, end = 0; for (const char c : s) { if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue; if (c == '=') { if (++end > 2) return false; continue; } const int d = digit64(c); if (d < 0 || end) return false; v = v << 6 | (uint32_t)d; if (++n == 4) { o += (char)(v >> 16); o += (char)(v >> 8); o += (char)v; v = 0; n = 0; } }
    if (n == 1 || (end && n + end != 4)) return false; if (n == 2) o += (char)(v >> 4); if (n == 3) { o += (char)(v >> 10); o += (char)(v >> 2); } return true; }
BOOL CryptStringToBinaryA(const char* s, DWORD n, DWORD how, BYTE* out, DWORD* room, DWORD*, DWORD*) {
    std::string_view t(s, n ? n : strlen(s)); std::string o; if (how == CRYPT_STRING_HEXRAW) { std::string h; for (const char c : t) if (!strchr(" \t\r\n", c)) h += c; if (h.size() & 1) return FALSE; auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }; for (size_t i = 0; i < h.size(); i += 2) { const int a = v(h[i]), b = v(h[i + 1]); if (a < 0 || b < 0) return FALSE; o += (char)(a << 4 | b); } }
    else { if (how == CRYPT_STRING_BASE64HEADER) { size_t a = t.find("-----BEGIN "); if (a == t.npos || (a = t.find("-----", a + 11)) == t.npos) return FALSE; const size_t e = t.find("-----END ", a); if (e == t.npos) return FALSE; t = t.substr(a + 5, e - a - 5); } if (!from64(t, o)) return FALSE; }
    if (out) { if (*room < o.size()) { SetLastError(234); return FALSE; } memcpy(out, o.data(), o.size()); } *room = (DWORD)o.size(); return TRUE; }
BOOL CryptBinaryToStringA(const BYTE* p, DWORD n, DWORD how, char* out, DWORD* room) {
    if (how != (CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF)) return FALSE; const DWORD l = (n + 2) / 3 * 4; if (!out) { *room = l + 1; return TRUE; } if (*room < l + 1) { SetLastError(234); return FALSE; }
    static const char d[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; char* o = out; for (DWORD i = 0; i < n; i += 3) { const uint32_t v = (uint32_t)p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0); *o++ = d[v >> 18]; *o++ = d[v >> 12 & 63]; *o++ = i + 1 < n ? d[v >> 6 & 63] : '='; *o++ = i + 2 < n ? d[v & 63] : '='; } *o = 0; *room = l; return TRUE; }

// ---- secrets of this user: nonce 12, sealed, tag 16
void kz_log(const char* fmt, ...);
static bool secret(uint8_t (&k)[32], bool make) {
    namespace fs = std::filesystem; const char* x = getenv("XDG_DATA_HOME"), * h = getenv("HOME"); if ((!x || *x != '/') && (!h || *h != '/')) return false; const fs::path in = (x && *x == '/' ? fs::path(x) : fs::path(h) / ".local/share") / "K2XPC", f = in / "online-secret";
    auto have = [&] { // only this user's own file, and nobody else may read it: a copy brought back from a backup may have come with other permissions
        const int fd = open(f.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK); if (fd < 0) return false; struct stat s; bool ok = !fstat(fd, &s) && S_ISREG(s.st_mode) && s.st_uid == geteuid(); if (ok && s.st_mode & 077) { ok = !fchmod(fd, 0600) && !fstat(fd, &s) && !(s.st_mode & 077); kz_log("account: other users could read online-secret; %s", ok ? "now they cannot" : "that cannot be changed there, so it is not used"); } else if (!ok) kz_log("account: online-secret is not this user's own file, so it is not used");
        ok = ok && read(fd, k, 32) == 32; close(fd); return ok; }; if (have()) return true; if (!make || (access(f.c_str(), F_OK) == 0)) return false; // one that is there and cannot be read is not replaced: what it sealed would be lost
    std::error_code ec; fs::create_directories(in, ec); const std::string t = f.string() + "." + std::to_string(getpid()) + "." + std::to_string(GetCurrentThreadId()); const int fd = open(t.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600); if (fd < 0) return false;
    bool ok = ready() && !psa_generate_random(k, 32) && write(fd, k, 32) == 32 && !fsync(fd); close(fd); if (ok && link(t.c_str(), f.c_str()) && errno != EEXIST) ok = false; unlink(t.c_str()); return ok && have(); } // two programs at once: the first one's counts for both
static BOOL seal(DATA_BLOB* in, DATA_BLOB* out, bool open) {
    uint8_t s[32]; if (!ready() || (open && in->cbData < 28) || !secret(s, !open)) return FALSE; psa_key_attributes_t t = PSA_KEY_ATTRIBUTES_INIT; psa_set_key_type(&t, PSA_KEY_TYPE_AES); psa_set_key_usage_flags(&t, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT); psa_set_key_algorithm(&t, PSA_ALG_GCM); psa_key_id_t k = 0;
    const psa_status_t e = psa_import_key(&t, s, 32, &k); explicit_bzero(s, 32); if (e) return FALSE; const size_t room = open ? in->cbData : (size_t)in->cbData + 28; auto* o = (uint8_t*)LocalAlloc(0, room); size_t n = 0; static const uint8_t what[] = "K2XPC";
    const bool ok = open ? !psa_aead_decrypt(k, PSA_ALG_GCM, in->pbData, 12, what, 5, in->pbData + 12, in->cbData - 12, o, room, &n) : !psa_generate_random(o, 12) && !psa_aead_encrypt(k, PSA_ALG_GCM, o, 12, what, 5, in->pbData, in->cbData, o + 12, room - 12, &n);
    psa_destroy_key(k); if (!ok) { LocalFree(o); return FALSE; } *out = { (DWORD)(open ? n : n + 12), o }; return TRUE; }
BOOL CryptProtectData(DATA_BLOB* in, LPCWSTR, DATA_BLOB*, void*, void*, DWORD, DATA_BLOB* out) { return seal(in, out, false); } BOOL CryptUnprotectData(DATA_BLOB* in, LPWSTR*, DATA_BLOB*, void*, void*, DWORD, DATA_BLOB* out) { return seal(in, out, true); }

// ---- TLS. Schannel takes and gives pieces of the stream; Mbed TLS is given whole records only, so that what is left over can be handed back as Schannel does
namespace {
constexpr size_t HEAD = 13, TAIL = 64, MOST = 16384;
struct Tls { mbedtls_ssl_context s; mbedtls_ssl_config f; std::string in, out, alpn; const char* names[2]{}; size_t at = 0; bool up = false, bye = false; // in, at: a record on its way in; out: what is to be sent
    Tls() { mbedtls_ssl_init(&s); mbedtls_ssl_config_init(&f); } ~Tls() { mbedtls_ssl_free(&s); mbedtls_ssl_config_free(&f); } };
int put(void* p, const unsigned char* b, size_t n) { ((Tls*)p)->out.append((const char*)b, n); return (int)n; }
int get(void* p, unsigned char* b, size_t n) { auto& t = *(Tls*)p; n = std::min(n, t.in.size() - t.at); if (!n) return MBEDTLS_ERR_SSL_WANT_READ; memcpy(b, t.in.data() + t.at, n); t.at += n; return (int)n; }
size_t record(const char* p, size_t n) { if (n < 5) return 0; const size_t l = 5 + ((uint8_t)p[3] << 8 | (uint8_t)p[4]); return l <= n ? l : 0; } // the size of the first one; 0: not whole
bool begin(Tls& t, const char* host, const SecBufferDesc* d) {
    static const int suites[] = { MBEDTLS_TLS1_3_AES_256_GCM_SHA384, MBEDTLS_TLS1_3_AES_128_GCM_SHA256, MBEDTLS_TLS1_3_CHACHA20_POLY1305_SHA256, MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384, MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, 0 };
    if (!ready() || mbedtls_ssl_config_defaults(&t.f, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) return false; mbedtls_ssl_conf_authmode(&t.f, MBEDTLS_SSL_VERIFY_NONE); /* the caller looks at the certificate. That the server has its key is checked all the same */ mbedtls_ssl_conf_ciphersuites(&t.f, suites);
    for (ULONG i = 0; d && i < d->cBuffers; i++) if (const SecBuffer& b = d->pBuffers[i]; b.BufferType == SECBUFFER_APPLICATION_PROTOCOLS && b.cbBuffer > 11) { const auto* p = (const uint8_t*)b.pvBuffer; t.alpn.assign((const char*)p + 11, std::min<size_t>(p[10], b.cbBuffer - 11)); t.names[0] = t.alpn.c_str(); if (mbedtls_ssl_conf_alpn_protocols(&t.f, t.names)) return false; }
    in6_addr a; const bool number = !host || inet_pton(AF_INET, host, &a) == 1 || inet_pton(AF_INET6, host, &a) == 1; if (mbedtls_ssl_setup(&t.s, &t.f) || mbedtls_ssl_set_hostname(&t.s, number ? nullptr : host)) return false; mbedtls_ssl_set_bio(&t.s, &t, put, get, nullptr); return true; }
}
SECURITY_STATUS AcquireCredentialsHandleA(char*, char*, ULONG, void*, void*, void*, void*, CredHandle* c, void*) { *c = {}; return ready() ? SEC_E_OK : SEC_E_INVALID_HANDLE; } SECURITY_STATUS FreeCredentialsHandle(CredHandle*) { return SEC_E_OK; } SECURITY_STATUS FreeContextBuffer(void* p) { LocalFree(p); return SEC_E_OK; }
SECURITY_STATUS InitializeSecurityContextA(CredHandle*, CtxtHandle* c, char* host, ULONG, ULONG, ULONG, SecBufferDesc* in, ULONG, CtxtHandle* made, SecBufferDesc* out, ULONG*, void*) {
    Tls* t = c ? (Tls*)c->dwLower : nullptr; const char* p = nullptr; size_t n = 0, used = 0; if (!t) { t = new Tls; if (!begin(*t, host, in)) { delete t; return SEC_E_INVALID_HANDLE; } *made = { (ULONG_PTR)t, 0 }; } else if (in) { p = (const char*)in->pBuffers[0].pvBuffer; n = in->pBuffers[0].cbBuffer; }
    SECURITY_STATUS r = SEC_I_CONTINUE_NEEDED; if (t->bye) { mbedtls_ssl_close_notify(&t->s); r = SEC_E_OK; } else if (t->up) r = SEC_E_OK; else {
        if (c && !record(p, n)) return SEC_E_INCOMPLETE_MESSAGE;
        for (;;) { const int e = mbedtls_ssl_handshake(&t->s); if (!e) { t->up = true; r = SEC_E_OK; break; } if (e != MBEDTLS_ERR_SSL_WANT_READ) { r = SEC_E_INVALID_TOKEN; break; } const size_t k = record(p + used, n - used); if (!k) break; t->in.assign(p + used, k); t->at = 0; used += k; } }
    if (!t->out.empty() && out) { SecBuffer& b = out->pBuffers[0]; b.pvBuffer = LocalAlloc(0, t->out.size()); memcpy(b.pvBuffer, t->out.data(), t->out.size()); b.cbBuffer = (ULONG)t->out.size(); t->out.clear(); }
    if (c && in && in->cBuffers > 1 && used < n) { in->pBuffers[1].BufferType = SECBUFFER_EXTRA; in->pBuffers[1].cbBuffer = (ULONG)(n - used); } if (!c && r != SEC_I_CONTINUE_NEEDED) { delete t; *made = {}; } return r; }
SECURITY_STATUS DeleteSecurityContext(CtxtHandle* c) { delete (Tls*)c->dwLower; *c = {}; return SEC_E_OK; } SECURITY_STATUS ApplyControlToken(CtxtHandle* c, SecBufferDesc*) { ((Tls*)c->dwLower)->bye = true; return SEC_E_OK; } // SCHANNEL_SHUTDOWN, the only one
SECURITY_STATUS QueryContextAttributes(CtxtHandle* c, ULONG what, void* out) {
    auto& t = *(Tls*)c->dwLower; if (what == SECPKG_ATTR_STREAM_SIZES) { *(SecPkgContext_StreamSizes*)out = { HEAD, TAIL, MOST, 4, 1 }; return SEC_E_OK; }
    if (what == SECPKG_ATTR_CIPHER_INFO) { auto& i = *(SecPkgContext_CipherInfo*)out; i.dwProtocol = mbedtls_ssl_get_version_number(&t.s) == MBEDTLS_SSL_VERSION_TLS1_3 ? 0x0304 : 0x0303; const char* n = mbedtls_ssl_get_ciphersuite(&t.s); size_t k = 0; for (; n && n[k] && k < 63; k++) i.szCipherSuite[k] = n[k]; i.szCipherSuite[k] = 0; return SEC_E_OK; }
    if (what == SECPKG_ATTR_REMOTE_CERT_CONTEXT) { const mbedtls_x509_crt* x = mbedtls_ssl_get_peer_cert(&t.s); *(PCCERT_CONTEXT*)out = x ? CertCreateCertificateContext(X509_ASN_ENCODING, x->raw.p, (DWORD)x->raw.len) : nullptr; return x ? SEC_E_OK : SEC_E_INVALID_HANDLE; } return SEC_E_INVALID_HANDLE; }
SECURITY_STATUS EncryptMessage(CtxtHandle* c, ULONG, SecBufferDesc* d, ULONG) { // head, data and tail stand one behind the other: the record is laid over all three
    auto& t = *(Tls*)c->dwLower; SecBuffer* v = d->pBuffers; const size_t n = v[1].cbBuffer; for (size_t k = 0; k < n;) { const int e = mbedtls_ssl_write(&t.s, (const uint8_t*)v[1].pvBuffer + k, n - k); if (e <= 0) return SEC_E_INVALID_TOKEN; k += (size_t)e; }
    const std::string o = std::exchange(t.out, {}); if (o.size() < HEAD + n || o.size() > HEAD + n + TAIL) return SEC_E_INVALID_TOKEN; memcpy(v[0].pvBuffer, o.data(), HEAD); memcpy(v[1].pvBuffer, o.data() + HEAD, n); memcpy(v[2].pvBuffer, o.data() + HEAD + n, o.size() - HEAD - n); v[2].cbBuffer = (ULONG)(o.size() - HEAD - n); return SEC_E_OK; }
SECURITY_STATUS DecryptMessage(CtxtHandle* c, SecBufferDesc* d, ULONG, ULONG*) { // the first record, in its own place
    auto& t = *(Tls*)c->dwLower; SecBuffer* v = d->pBuffers; char* p = (char*)v[0].pvBuffer; const size_t n = v[0].cbBuffer, k = record(p, n); if (!k) return SEC_E_INCOMPLETE_MESSAGE; t.in.assign(p, k); t.at = 0; size_t got = 0; SECURITY_STATUS r = SEC_E_OK;
    for (;;) { const int e = mbedtls_ssl_read(&t.s, (uint8_t*)p + got, k - got); if (e > 0) { got += (size_t)e; if (got == k) break; continue; } if (e == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue; if (e == MBEDTLS_ERR_SSL_WANT_READ) break; r = e == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || !e ? SEC_I_CONTEXT_EXPIRED : SEC_E_DECRYPT_FAILURE; break; }
    v[0] = { 0, SECBUFFER_EMPTY, nullptr }; v[1] = { (ULONG)got, SECBUFFER_DATA, p }; if (k < n) v[2] = { (ULONG)(n - k), SECBUFFER_EXTRA, p + k }; return r; }

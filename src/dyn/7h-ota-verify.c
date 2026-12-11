/* Camera-side verifier using the NX1's OpenSSL 1.0 libcrypto ABI. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void BIO;
typedef void EVP_PKEY;
typedef void EVP_MD_CTX;
typedef void EVP_MD;
BIO *BIO_new_file(const char *, const char *);
int BIO_free(BIO *);
EVP_PKEY *PEM_read_bio_PUBKEY(BIO *, EVP_PKEY **, void *, void *);
void EVP_PKEY_free(EVP_PKEY *);
int EVP_PKEY_bits(EVP_PKEY *);
void *EVP_PKEY_get1_RSA(EVP_PKEY *);
void RSA_free(void *);
EVP_MD_CTX *EVP_MD_CTX_create(void);
void EVP_MD_CTX_destroy(EVP_MD_CTX *);
const EVP_MD *EVP_sha256(void);
int EVP_DigestInit_ex(EVP_MD_CTX *, const EVP_MD *, void *);
int EVP_DigestUpdate(EVP_MD_CTX *, const void *, size_t);
int EVP_VerifyFinal(EVP_MD_CTX *, const unsigned char *, unsigned int, EVP_PKEY *);

static int verify(const char *pub, const char *manifest, const char *signature)
{
    FILE *msg = fopen(manifest, "rb");
    FILE *sig = fopen(signature, "rb");
    BIO *bio = BIO_new_file(pub, "rb");
    EVP_PKEY *key = bio ? PEM_read_bio_PUBKEY(bio, NULL, NULL, NULL) : NULL;
    EVP_MD_CTX *ctx = EVP_MD_CTX_create();
    void *rsa = key ? EVP_PKEY_get1_RSA(key) : NULL;
    unsigned char body[1025], bytes[385];
    size_t size = msg ? fread(body, 1, sizeof body, msg) : 0;
    size_t sig_size = sig ? fread(bytes, 1, sizeof bytes, sig) : 0;
    int success = rsa && EVP_PKEY_bits(key) == 3072 && ctx &&
                  size > 0 && size <= 1024 && sig_size == 384 &&
                  !ferror(msg) && !ferror(sig) &&
                  EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) == 1 &&
                  EVP_DigestUpdate(ctx, body, size) == 1 &&
                  EVP_VerifyFinal(ctx, bytes, (unsigned int)sig_size, key) == 1;
    if (rsa) RSA_free(rsa);
    if (ctx) EVP_MD_CTX_destroy(ctx);
    if (key) EVP_PKEY_free(key);
    if (bio) BIO_free(bio);
    if (sig) fclose(sig);
    if (msg) fclose(msg);
    return success ? 0 : 1;
}

#define BLOCK 512
#define MAX_FILE (8U * 1024U * 1024U)
#define MAX_ARCHIVE (24U * 1024U * 1024U)

static int zero_block(const unsigned char *header)
{
    for (size_t i = 0; i < BLOCK; i++)
        if (header[i]) return 0;
    return 1;
}

static int safe_name(const char *name)
{
    static const char *prefixes[] = {"art/", "bin/", "luts/", "recipes/", "scripts/", "www/"};
    if (!strcmp(name, "VERSION") || !strcmp(name, "init")) return 1;
    if (*name == '/' || strstr(name, "//") || strstr(name, "/.") || name[strlen(name) - 1] == '/') return 0;
    for (const char *p = name; *p; p++)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || strchr("_-./", *p))) return 0;
    for (size_t i = 0; i < sizeof prefixes / sizeof prefixes[0]; i++)
        if (!strncmp(name, prefixes[i], strlen(prefixes[i]))) return 1;
    return 0;
}

static int octal(const unsigned char *field, size_t width, unsigned long *out)
{
    unsigned long value = 0;
    for (size_t i = 0; i < width && field[i] != '\0' && field[i] != ' '; i++) {
        if (field[i] < '0' || field[i] > '7' || value > MAX_ARCHIVE) return 0;
        value = value * 8 + (field[i] - '0');
    }
    *out = value;
    return 1;
}

static int check_tar(FILE *f)
{
    unsigned char header[BLOCK];
    char names[512][100];
    size_t count = 0;
    unsigned long total = 0;
    int terminals = 0;
    size_t read_size;
    while ((read_size = fread(header, 1, sizeof header, f)) == sizeof header) {
        total += BLOCK;
        if (total > MAX_ARCHIVE) return 1;
        if (zero_block(header)) {
            terminals++;
            continue;
        }
        if (terminals || count >= 512 || header[156] != '0' ||
            memcmp(header + 257, "ustar\0" "00", 8) ||
            !memchr(header, 0, 100) || !*header ||
            !safe_name((const char *)header)) return 1;
        for (size_t i = 157; i < 257; i++) if (header[i]) return 1;   /* no link names */
        for (size_t i = 345; i < 500; i++) if (header[i]) return 1;   /* no name prefixes */
        unsigned long bytes, mode, owner, group, checksum, actual = 0;
        for (size_t i = 0; i < BLOCK; i++) actual += (i >= 148 && i < 156) ? ' ' : header[i];
        if (!octal(header + 148, 8, &checksum) || checksum != actual ||
            !octal(header + 124, 12, &bytes) || bytes > MAX_FILE ||
            !octal(header + 100, 8, &mode) || (mode != 0644 && mode != 0755) ||
            !octal(header + 108, 8, &owner) || owner ||
            !octal(header + 116, 8, &group) || group) return 1;
        for (size_t i = 0; i < count; i++) if (!strcmp(names[i], (const char *)header)) return 1;
        strcpy(names[count++], (const char *)header);
        unsigned long rounded = (bytes + BLOCK - 1) / BLOCK * BLOCK;
        total += rounded;
        if (total > MAX_ARCHIVE || fseek(f, (long)rounded, SEEK_CUR)) return 1;
    }
    return ferror(f) || read_size != 0 || terminals < 2;
}

int main(int argc, char **argv)
{
    if (argc == 5 && !strcmp(argv[1], "signature"))
        return verify(argv[2], argv[3], argv[4]);
    if (argc == 3 && !strcmp(argv[1], "archive")) {
        FILE *archive = fopen(argv[2], "rb");
        if (!archive) return 1;
        int result = check_tar(archive);
        fclose(archive);
        return result;
    }
    fprintf(stderr, "usage: 7h-ota-verify signature public.pem manifest signature.bin | archive payload.tar\n");
    return 2;
}

/*
 * HMAC-SHA256 transaction signing and key management.
 * Implements RFC 2104 using the existing pure-C SHA-256.
 */

#include "signing.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLOCK_SIZE 64  /* SHA-256 block size in bytes */
#define KEYS_FILE  "data/keys.txt"

/* Convert a single hex char to its 4-bit value */
static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

/* Convert hex string to byte array. Returns number of bytes written. */
static int hex_to_bytes(const char *hex, uint8_t *bytes, int max_bytes) {
    int len = (int)strlen(hex);
    int n = len / 2;
    if (n > max_bytes) n = max_bytes;
    for (int i = 0; i < n; i++) {
        bytes[i] = (uint8_t)((hex_val(hex[i * 2]) << 4) | hex_val(hex[i * 2 + 1]));
    }
    return n;
}

/* Convert byte array to hex string */
static void bytes_to_hex(const uint8_t *bytes, int n, char *hex) {
    for (int i = 0; i < n; i++) {
        sprintf(hex + i * 2, "%02x", bytes[i]);
    }
    hex[n * 2] = '\0';
}

/*
 * HMAC-SHA256 per RFC 2104:
 *   HMAC(K, m) = H((K' XOR opad) || H((K' XOR ipad) || m))
 *
 * Where K' is the key zero-padded to the block size (64 bytes),
 * ipad = 0x36 repeated, opad = 0x5c repeated.
 */
void hmac_sha256(const char *key_hex, const char *message, char *out_hex) {
    uint8_t key_bytes[BLOCK_SIZE];
    uint8_t hash_result[32];
    SHA256_CTX ctx;
    int key_len;

    memset(key_bytes, 0, BLOCK_SIZE);

    /* If key > block size, hash it first; otherwise use directly */
    key_len = (int)strlen(key_hex) / 2;
    if (key_len > BLOCK_SIZE) {
        uint8_t raw_key[128];
        int raw_len = hex_to_bytes(key_hex, raw_key, sizeof(raw_key));
        sha256_init(&ctx);
        sha256_update(&ctx, raw_key, (size_t)raw_len);
        sha256_final(&ctx, key_bytes); /* 32 bytes, rest stays zero-padded */
    } else {
        hex_to_bytes(key_hex, key_bytes, BLOCK_SIZE);
    }

    /* Build ipad and opad keys */
    uint8_t i_key_pad[BLOCK_SIZE];
    uint8_t o_key_pad[BLOCK_SIZE];
    for (int i = 0; i < BLOCK_SIZE; i++) {
        i_key_pad[i] = key_bytes[i] ^ 0x36;
        o_key_pad[i] = key_bytes[i] ^ 0x5c;
    }

    /* Inner hash: H((K' XOR ipad) || message) */
    sha256_init(&ctx);
    sha256_update(&ctx, i_key_pad, BLOCK_SIZE);
    sha256_update(&ctx, (const uint8_t *)message, strlen(message));
    sha256_final(&ctx, hash_result);

    /* Outer hash: H((K' XOR opad) || inner_hash) */
    sha256_init(&ctx);
    sha256_update(&ctx, o_key_pad, BLOCK_SIZE);
    sha256_update(&ctx, hash_result, 32);
    sha256_final(&ctx, hash_result);

    bytes_to_hex(hash_result, 32, out_hex);
}

/*
 * Generate a 32-byte cryptographic key from /dev/urandom.
 * Returns 1 on success, 0 on failure.
 */
int generate_key(char *key_hex) {
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f)
        return 0;

    uint8_t bytes[32];
    size_t n = fread(bytes, 1, 32, f);
    fclose(f);

    if (n != 32)
        return 0;

    bytes_to_hex(bytes, 32, key_hex);
    return 1;
}

/* Load all keys from data/keys.txt */
int load_keys(SigningKey *keys, int *count) {
    *count = 0;
    FILE *f = fopen(KEYS_FILE, "r");
    if (!f)
        return 1; /* file may not exist yet */

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '\n' || line[0] == '\0')
            continue;
        if (*count >= MAX_KEYS)
            break;

        /* Remove trailing newline */
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\n')
            line[len - 1] = '\0';

        /* Parse: user_id|role|key_hex */
        char *fields[3];
        int nf = 0;
        char *p = line;
        while (nf < 3) {
            fields[nf++] = p;
            p = strchr(p, '|');
            if (!p)
                break;
            *p = '\0';
            p++;
        }
        if (nf < 3)
            continue;

        SigningKey *sk = &keys[*count];
        memset(sk, 0, sizeof(*sk));
        strncpy(sk->user_id, fields[0], sizeof(sk->user_id) - 1);
        strncpy(sk->role,    fields[1], sizeof(sk->role) - 1);
        strncpy(sk->key_hex, fields[2], sizeof(sk->key_hex) - 1);
        (*count)++;
    }
    fclose(f);
    return 1;
}

/* Append a single key to data/keys.txt */
int save_key(const SigningKey *key) {
    FILE *f = fopen(KEYS_FILE, "a");
    if (!f)
        return 0;

    fprintf(f, "%s|%s|%s\n", key->user_id, key->role, key->key_hex);
    fclose(f);
    return 1;
}

/* Find a key by user_id. Returns 1 if found, 0 otherwise. */
int find_key(const SigningKey *keys, int count, const char *user_id, SigningKey *out) {
    for (int i = 0; i < count; i++) {
        if (strcmp(keys[i].user_id, user_id) == 0) {
            *out = keys[i];
            return 1;
        }
    }
    return 0;
}

/* Sign a transaction hash with the given key */
void sign_transaction(const char *tx_hash, const char *key_hex, char *sig_out) {
    hmac_sha256(key_hex, tx_hash, sig_out);
}

/* Verify a signature against a transaction hash and key */
int verify_signature(const char *tx_hash, const char *key_hex, const char *sig_hex) {
    char expected[KEY_HEX_LEN];
    hmac_sha256(key_hex, tx_hash, expected);
    return (strcmp(expected, sig_hex) == 0);
}

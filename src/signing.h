#ifndef SIGNING_H
#define SIGNING_H

#include "sha256.h"

#define MAX_KEYS    100
#define KEY_HEX_LEN 65  /* 32 bytes = 64 hex chars + null */

typedef struct {
    char user_id[64];
    char role[32];
    char key_hex[KEY_HEX_LEN];
} SigningKey;

/* HMAC-SHA256: produce 64-char hex signature from message and key_hex */
void hmac_sha256(const char *key_hex, const char *message, char *out_hex);

/* Generate a 32-byte random key, write as 64 hex chars + null */
int generate_key(char *key_hex);

/* Key file I/O (data/keys.txt, pipe-delimited: user_id|role|key_hex) */
int  load_keys(SigningKey *keys, int *count);
int  save_key(const SigningKey *key);
int  find_key(const SigningKey *keys, int count, const char *user_id, SigningKey *out);

/* Sign: HMAC-SHA256(key, tx_hash) -> signature hex */
void sign_transaction(const char *tx_hash, const char *key_hex, char *sig_out);

/* Verify: recompute HMAC and compare */
int  verify_signature(const char *tx_hash, const char *key_hex, const char *sig_hex);

#endif

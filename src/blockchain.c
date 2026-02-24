#include "blockchain.h"
#include "sha256.h"
#include <stdio.h>
#include <string.h>

void compute_tx_hash(const Transaction *tx, char *out) {
    char buf[1024];
    snprintf(buf, sizeof(buf),
             "%d%s%s%s%lld%lld%s%s%s%d%s",
             (int)tx->type,
             tx->invoice_id,
             tx->student_id,
             tx->student_name,
             tx->total_amount,
             tx->amount_paid,
             tx->payment_ref,
             tx->confirmed_by,
             tx->due_date,
             (int)tx->status,
             tx->signer_id);
    sha256(buf, out);
}

void compute_block_hash(Block *block) {
    char buf[512];
    snprintf(buf, sizeof(buf),
             "%d%lld%s%d%d%s",
             block->block_id,
             (long long)block->timestamp,
             block->tx_hash,
             block->nonce,
             block->difficulty,
             block->prev_hash);
    sha256(buf, block->hash);
}

int hash_meets_difficulty(const char *hash, int difficulty) {
    for (int i = 0; i < difficulty; i++) {
        if (hash[i] != '0')
            return 0;
    }
    return 1;
}

int verify_blockchain(Block *chain, int count) {
    int valid = 1;

    for (int i = 0; i < count; i++) {
        Block *b = &chain[i];

        /* Recompute tx hash */
        char expected_tx[HASH_LEN];
        compute_tx_hash(&b->tx, expected_tx);
        if (strcmp(expected_tx, b->tx_hash) != 0) {
            printf("  Block %d: TAMPERED (tx hash mismatch)\n", b->block_id);
            valid = 0;
            continue;
        }

        /* Recompute block hash */
        char saved_hash[HASH_LEN];
        strncpy(saved_hash, b->hash, HASH_LEN);
        compute_block_hash(b);
        if (strcmp(b->hash, saved_hash) != 0) {
            strncpy(b->hash, saved_hash, HASH_LEN);
            printf("  Block %d: TAMPERED (block hash mismatch)\n", b->block_id);
            valid = 0;
            continue;
        }

        /* Check difficulty */
        if (!hash_meets_difficulty(b->hash, b->difficulty)) {
            printf("  Block %d: TAMPERED (difficulty not met)\n", b->block_id);
            valid = 0;
            continue;
        }

        /* Check chain linkage */
        if (i > 0 && strcmp(b->prev_hash, chain[i - 1].hash) != 0) {
            printf("  Block %d: TAMPERED (prev_hash broken)\n", b->block_id);
            valid = 0;
            continue;
        }

        printf("  Block %d: OK\n", b->block_id);
    }

    return valid;
}

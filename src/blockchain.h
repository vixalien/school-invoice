#ifndef BLOCKCHAIN_H
#define BLOCKCHAIN_H

#include <time.h>

#define HASH_LEN    65
#define MAX_BLOCKS  2000
#define MAX_PENDING 100
#define MAX_STR     64

typedef enum {
    TX_INVOICE_CREATE  = 0,
    TX_PAYMENT_MADE    = 1,
    TX_PAYMENT_CONFIRM = 2,
    TX_INVOICE_SETTLE  = 3
} TxType;

typedef enum {
    INV_PENDING   = 0,
    INV_PARTIAL   = 1,
    INV_CONFIRMED = 2,
    INV_SETTLED   = 3
} InvoiceStatus;

typedef struct {
    TxType        type;
    char          invoice_id[32];
    char          student_id[32];
    char          student_name[MAX_STR];
    long long     total_amount;   /* cents */
    long long     amount_paid;    /* cents paid in this event */
    char          payment_ref[MAX_STR];
    char          confirmed_by[MAX_STR];
    char          due_date[16];   /* YYYY-MM-DD */
    InvoiceStatus status;
    char          signer_id[64];       /* who signed this tx */
    char          signature[HASH_LEN]; /* HMAC-SHA256 signature */
} Transaction;

typedef struct {
    int       block_id;
    time_t    timestamp;
    char      prev_hash[HASH_LEN];
    char      hash[HASH_LEN];
    int       nonce;
    int       difficulty;
    char      tx_hash[HASH_LEN];
    Transaction tx;
} Block;

void compute_tx_hash(const Transaction *tx, char *out);
void compute_block_hash(Block *block);
int  hash_meets_difficulty(const char *hash, int difficulty);
int  verify_blockchain(Block *chain, int count);

#endif

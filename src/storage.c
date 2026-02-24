#include "storage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define BLOCKCHAIN_FILE "data/blockchain.txt"
#define PENDING_FILE    "data/pending.txt"
#define CONFIG_FILE     "data/config.txt"

void ensure_data_dir(void) {
    struct stat st;
    if (stat("data", &st) != 0) {
        mkdir("data", 0755);
    }
}

/* Parse a pipe-delimited line into a Block.
 * Supports both legacy 16-field format and new 18-field format
 * (with signer_id + signature after status). */
static int parse_block_line(const char *line, Block *b) {
    char buf[2048];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    /* Remove trailing newline */
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n')
        buf[len - 1] = '\0';

    char *fields[18];
    int nf = 0;
    char *p = buf;
    while (nf < 18) {
        fields[nf++] = p;
        p = strchr(p, '|');
        if (!p)
            break;
        *p = '\0';
        p++;
    }
    if (nf < 16)
        return 0;

    memset(b, 0, sizeof(*b));

    b->block_id         = atoi(fields[0]);
    b->timestamp        = (time_t)atoll(fields[1]);
    b->tx.type          = (TxType)atoi(fields[2]);
    strncpy(b->tx.invoice_id,    fields[3],  sizeof(b->tx.invoice_id) - 1);
    strncpy(b->tx.student_id,    fields[4],  sizeof(b->tx.student_id) - 1);
    strncpy(b->tx.student_name,  fields[5],  sizeof(b->tx.student_name) - 1);
    b->tx.total_amount  = atoll(fields[6]);
    b->tx.amount_paid   = atoll(fields[7]);
    strncpy(b->tx.payment_ref,   fields[8],  sizeof(b->tx.payment_ref) - 1);
    strncpy(b->tx.confirmed_by,  fields[9],  sizeof(b->tx.confirmed_by) - 1);
    strncpy(b->tx.due_date,      fields[10], sizeof(b->tx.due_date) - 1);
    b->tx.status        = (InvoiceStatus)atoi(fields[11]);

    if (nf == 18) {
        /* New format: fields 12-13 are signer_id and signature */
        strncpy(b->tx.signer_id,  fields[12], sizeof(b->tx.signer_id) - 1);
        strncpy(b->tx.signature,  fields[13], sizeof(b->tx.signature) - 1);
        b->nonce            = atoi(fields[14]);
        b->difficulty       = atoi(fields[15]);
        strncpy(b->prev_hash, fields[16], sizeof(b->prev_hash) - 1);
        strncpy(b->hash,      fields[17], sizeof(b->hash) - 1);
    } else {
        /* Legacy 16-field format (no signing) */
        b->nonce            = atoi(fields[12]);
        b->difficulty       = atoi(fields[13]);
        strncpy(b->prev_hash, fields[14], sizeof(b->prev_hash) - 1);
        strncpy(b->hash,      fields[15], sizeof(b->hash) - 1);
    }

    return 1;
}

int load_blockchain(Block *chain, int *count) {
    *count = 0;
    FILE *f = fopen(BLOCKCHAIN_FILE, "r");
    if (!f)
        return 1; /* not an error — file may not exist yet */

    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '\n' || line[0] == '\0')
            continue;
        if (*count >= MAX_BLOCKS)
            break;
        if (parse_block_line(line, &chain[*count])) {
            /* Recompute tx_hash from the stored tx fields */
            compute_tx_hash(&chain[*count].tx, chain[*count].tx_hash);
            (*count)++;
        }
    }
    fclose(f);
    return 1;
}

int save_block(const Block *block) {
    FILE *f = fopen(BLOCKCHAIN_FILE, "a");
    if (!f)
        return 0;

    fprintf(f, "%d|%lld|%d|%s|%s|%s|%lld|%lld|%s|%s|%s|%d|%s|%s|%d|%d|%s|%s\n",
            block->block_id,
            (long long)block->timestamp,
            (int)block->tx.type,
            block->tx.invoice_id,
            block->tx.student_id,
            block->tx.student_name,
            block->tx.total_amount,
            block->tx.amount_paid,
            block->tx.payment_ref,
            block->tx.confirmed_by,
            block->tx.due_date,
            (int)block->tx.status,
            block->tx.signer_id,
            block->tx.signature,
            block->nonce,
            block->difficulty,
            block->prev_hash,
            block->hash);
    fclose(f);
    return 1;
}

/* Parse a pending line into a Transaction.
 * Supports both legacy 10-field and new 12-field format
 * (with signer_id + signature appended). */
static int parse_pending_line(const char *line, Transaction *tx) {
    char buf[1024];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n')
        buf[len - 1] = '\0';

    char *fields[12];
    int nf = 0;
    char *p = buf;
    while (nf < 12) {
        fields[nf++] = p;
        p = strchr(p, '|');
        if (!p)
            break;
        *p = '\0';
        p++;
    }
    if (nf < 10)
        return 0;

    memset(tx, 0, sizeof(*tx));

    tx->type         = (TxType)atoi(fields[0]);
    strncpy(tx->invoice_id,   fields[1], sizeof(tx->invoice_id) - 1);
    strncpy(tx->student_id,   fields[2], sizeof(tx->student_id) - 1);
    strncpy(tx->student_name, fields[3], sizeof(tx->student_name) - 1);
    tx->total_amount = atoll(fields[4]);
    tx->amount_paid  = atoll(fields[5]);
    strncpy(tx->payment_ref,  fields[6], sizeof(tx->payment_ref) - 1);
    strncpy(tx->confirmed_by, fields[7], sizeof(tx->confirmed_by) - 1);
    strncpy(tx->due_date,     fields[8], sizeof(tx->due_date) - 1);
    tx->status       = (InvoiceStatus)atoi(fields[9]);

    if (nf == 12) {
        strncpy(tx->signer_id,  fields[10], sizeof(tx->signer_id) - 1);
        strncpy(tx->signature,  fields[11], sizeof(tx->signature) - 1);
    }

    return 1;
}

int load_pending(Transaction *pending, int *count) {
    *count = 0;
    FILE *f = fopen(PENDING_FILE, "r");
    if (!f)
        return 1;

    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '\n' || line[0] == '\0')
            continue;
        if (*count >= MAX_PENDING)
            break;
        if (parse_pending_line(line, &pending[*count]))
            (*count)++;
    }
    fclose(f);
    return 1;
}

int save_pending(Transaction *pending, int count) {
    FILE *f = fopen(PENDING_FILE, "w");
    if (!f)
        return 0;

    for (int i = 0; i < count; i++) {
        Transaction *tx = &pending[i];
        fprintf(f, "%d|%s|%s|%s|%lld|%lld|%s|%s|%s|%d|%s|%s\n",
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
                tx->signer_id,
                tx->signature);
    }
    fclose(f);
    return 1;
}

int load_config(int *difficulty) {
    *difficulty = 3; /* default */
    FILE *f = fopen(CONFIG_FILE, "r");
    if (!f)
        return 1;

    char line[64];
    while (fgets(line, sizeof(line), f)) {
        int val;
        if (sscanf(line, "difficulty=%d", &val) == 1) {
            *difficulty = val;
            break;
        }
    }
    fclose(f);
    return 1;
}

int save_config(int difficulty) {
    FILE *f = fopen(CONFIG_FILE, "w");
    if (!f)
        return 0;
    fprintf(f, "difficulty=%d\n", difficulty);
    fclose(f);
    return 1;
}

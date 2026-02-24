#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "blockchain.h"
#include "transaction.h"
#include "mining.h"
#include "storage.h"
#include "signing.h"

/* Global state */
static Block       g_chain[MAX_BLOCKS];
static int         g_chain_count = 0;
static Transaction g_pending[MAX_PENDING];
static int         g_pending_count = 0;
static int         g_difficulty = 3;
static SigningKey  g_keys[MAX_KEYS];
static int         g_key_count = 0;

/* ------------------------------------------------------------------ */
/* Input helpers                                                        */
/* ------------------------------------------------------------------ */

static void get_input(const char *prompt, char *buf, int max) {
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, max, stdin)) {
        buf[0] = '\0';
        return;
    }
    /* Strip trailing newline */
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n')
        buf[len - 1] = '\0';
}

static int get_int_input(const char *prompt, int min, int max) {
    char buf[32];
    while (1) {
        get_input(prompt, buf, sizeof(buf));
        char *end;
        long val = strtol(buf, &end, 10);
        if (end != buf && *end == '\0' && val >= min && val <= max)
            return (int)val;
        printf("  Please enter a number between %d and %d.\n", min, max);
    }
}

static void reload_state(void) {
    load_blockchain(g_chain, &g_chain_count);
    load_pending(g_pending, &g_pending_count);
}

/* Prompt for signer ID and sign a transaction.
 * Auto-generates a key if the user is new. */
static void sign_tx(Transaction *tx) {
    char signer_id[64];
    get_input("Signer User ID: ", signer_id, sizeof(signer_id));
    if (signer_id[0] == '\0') {
        printf("  No signer provided. Transaction will be unsigned.\n");
        return;
    }

    strncpy(tx->signer_id, signer_id, sizeof(tx->signer_id) - 1);

    /* Look up or auto-generate key */
    SigningKey sk;
    if (!find_key(g_keys, g_key_count, signer_id, &sk)) {
        printf("  New user '%s' — generating HMAC key...\n", signer_id);
        memset(&sk, 0, sizeof(sk));
        strncpy(sk.user_id, signer_id, sizeof(sk.user_id) - 1);
        strncpy(sk.role, "user", sizeof(sk.role) - 1);
        if (!generate_key(sk.key_hex)) {
            printf("  ERROR: failed to generate key.\n");
            return;
        }
        save_key(&sk);
        if (g_key_count < MAX_KEYS)
            g_keys[g_key_count++] = sk;
        printf("  Key generated and saved for '%s'.\n", signer_id);
    }

    /* Compute tx hash (without signature) then sign it */
    char tx_hash[HASH_LEN];
    compute_tx_hash(tx, tx_hash);
    sign_transaction(tx_hash, sk.key_hex, tx->signature);
    printf("  Transaction signed by '%s'.\n", signer_id);
}

/* ------------------------------------------------------------------ */
/* Formatting helpers                                                   */
/* ------------------------------------------------------------------ */

static const char *tx_type_str(TxType t) {
    switch (t) {
        case TX_INVOICE_CREATE:  return "INVOICE_CREATE";
        case TX_PAYMENT_MADE:    return "PAYMENT_MADE";
        case TX_PAYMENT_CONFIRM: return "PAYMENT_CONFIRM";
        case TX_INVOICE_SETTLE:  return "INVOICE_SETTLE";
        default:                 return "UNKNOWN";
    }
}

static const char *status_str(InvoiceStatus s) {
    switch (s) {
        case INV_PENDING:   return "PENDING";
        case INV_PARTIAL:   return "PARTIAL";
        case INV_CONFIRMED: return "CONFIRMED";
        case INV_SETTLED:   return "SETTLED";
        default:            return "UNKNOWN";
    }
}

static void fmt_cents(long long cents, char *out, int max) {
    snprintf(out, max, "%lld.%02lld", cents / 100, cents % 100);
}

/* ------------------------------------------------------------------ */
/* Invoice Management                                                   */
/* ------------------------------------------------------------------ */

static void do_create_invoice(void) {
    char student_id[32];
    char student_name[MAX_STR];
    char amount_str[32];
    char due_date[16];
    long long total_cents;

    printf("\n-- Create Invoice --\n");

    /* Student ID */
    while (1) {
        get_input("Student ID (e.g. ALU-2024-001): ", student_id, sizeof(student_id));
        if (validate_student_id(student_id))
            break;
        printf("  Invalid student ID (alphanumeric + hyphens, max 20 chars).\n");
    }

    /* Student Name */
    while (1) {
        get_input("Student Name: ", student_name, sizeof(student_name));
        if (validate_text(student_name, MAX_STR - 1))
            break;
        printf("  Invalid name (non-empty, no | ; , chars, max %d).\n", MAX_STR - 1);
    }

    /* Amount */
    while (1) {
        get_input("Total Amount (e.g. 1500.00): ", amount_str, sizeof(amount_str));
        if (parse_amount(amount_str, &total_cents))
            break;
        printf("  Invalid amount. Enter a positive number (e.g. 500.00).\n");
    }

    /* Due Date */
    while (1) {
        get_input("Due Date (YYYY-MM-DD): ", due_date, sizeof(due_date));
        if (validate_date(due_date))
            break;
        printf("  Invalid date. Use YYYY-MM-DD format.\n");
    }

    /* Generate invoice ID */
    char invoice_id[32];
    generate_invoice_id(invoice_id, g_chain, g_chain_count,
                        g_pending, g_pending_count);

    /* Build transaction */
    Transaction tx;
    memset(&tx, 0, sizeof(tx));
    tx.type = TX_INVOICE_CREATE;
    strncpy(tx.invoice_id,   invoice_id,   sizeof(tx.invoice_id) - 1);
    strncpy(tx.student_id,   student_id,   sizeof(tx.student_id) - 1);
    strncpy(tx.student_name, student_name, sizeof(tx.student_name) - 1);
    tx.total_amount = total_cents;
    tx.amount_paid  = 0;
    strncpy(tx.due_date, due_date, sizeof(tx.due_date) - 1);
    tx.status = INV_PENDING;

    /* Sign the transaction */
    sign_tx(&tx);

    if (g_pending_count >= MAX_PENDING) {
        printf("  Pending queue full. Mine existing transactions first.\n");
        return;
    }

    g_pending[g_pending_count++] = tx;
    save_pending(g_pending, g_pending_count);

    char amt[32];
    fmt_cents(total_cents, amt, sizeof(amt));
    printf("\n  Invoice %s created for %s (Amount: %s). Awaiting mining.\n",
           invoice_id, student_name, amt);
}

static void do_view_invoice(void) {
    char invoice_id[32];

    printf("\n-- View Invoice Status --\n");
    get_input("Invoice ID: ", invoice_id, sizeof(invoice_id));

    long long total, paid;
    InvoiceStatus status;
    if (!get_invoice_state(invoice_id, g_chain, g_chain_count,
                           &total, &paid, &status)) {
        /* Also check pending */
        int found_pending = 0;
        for (int i = 0; i < g_pending_count; i++) {
            if (strcmp(g_pending[i].invoice_id, invoice_id) == 0) {
                found_pending = 1;
                break;
            }
        }
        if (found_pending)
            printf("  Invoice %s is pending mining (not yet on chain).\n", invoice_id);
        else
            printf("  Invoice %s not found.\n", invoice_id);
        return;
    }

    long long balance = total - paid;
    if (balance < 0) balance = 0;

    char s_total[32], s_paid[32], s_bal[32];
    fmt_cents(total,   s_total, sizeof(s_total));
    fmt_cents(paid,    s_paid,  sizeof(s_paid));
    fmt_cents(balance, s_bal,   sizeof(s_bal));

    printf("\n  Invoice:   %s\n", invoice_id);
    printf("  Status:    %s\n", status_str(status));
    printf("  Total:     %s\n", s_total);
    printf("  Paid:      %s\n", s_paid);
    printf("  Balance:   %s\n", s_bal);
    printf("\n  Event history:\n");

    for (int i = 0; i < g_chain_count; i++) {
        Block *b = &g_chain[i];
        if (strcmp(b->tx.invoice_id, invoice_id) != 0)
            continue;

        char ts[32];
        struct tm *tm_info = localtime(&b->timestamp);
        strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tm_info);

        char amt[32];
        fmt_cents(b->tx.amount_paid, amt, sizeof(amt));

        printf("    Block %-4d  %-18s  %-16s  Amount: %-12s  Ref: %s\n",
               b->block_id,
               ts,
               tx_type_str(b->tx.type),
               (b->tx.amount_paid > 0) ? amt : "-",
               (b->tx.payment_ref[0] != '\0') ? b->tx.payment_ref : "-");
    }
}

/* ------------------------------------------------------------------ */
/* Payment Operations                                                   */
/* ------------------------------------------------------------------ */

static void do_record_payment(void) {
    char invoice_id[32];

    printf("\n-- Record Payment --\n");
    get_input("Invoice ID: ", invoice_id, sizeof(invoice_id));

    long long total, paid;
    InvoiceStatus status;
    if (!get_invoice_state(invoice_id, g_chain, g_chain_count,
                           &total, &paid, &status)) {
        printf("  Invoice %s not found on chain.\n", invoice_id);
        return;
    }
    if (status == INV_SETTLED) {
        printf("  Invoice %s is already settled.\n", invoice_id);
        return;
    }

    long long balance = total - paid;
    char s_total[32], s_paid[32], s_bal[32];
    fmt_cents(total,   s_total, sizeof(s_total));
    fmt_cents(paid,    s_paid,  sizeof(s_paid));
    fmt_cents(balance, s_bal,   sizeof(s_bal));

    printf("  Total:   %s\n", s_total);
    printf("  Paid:    %s\n", s_paid);
    printf("  Balance: %s\n", s_bal);

    /* Find student info from chain */
    char student_id[32]   = "";
    char student_name[MAX_STR] = "";
    char due_date[16]     = "";
    for (int i = 0; i < g_chain_count; i++) {
        if (strcmp(g_chain[i].tx.invoice_id, invoice_id) == 0 &&
            g_chain[i].tx.type == TX_INVOICE_CREATE) {
            strncpy(student_id,   g_chain[i].tx.student_id,   sizeof(student_id) - 1);
            strncpy(student_name, g_chain[i].tx.student_name, sizeof(student_name) - 1);
            strncpy(due_date,     g_chain[i].tx.due_date,      sizeof(due_date) - 1);
            break;
        }
    }

    /* Amount */
    char amount_str[32];
    long long payment_cents;
    while (1) {
        get_input("Payment Amount: ", amount_str, sizeof(amount_str));
        if (!parse_amount(amount_str, &payment_cents)) {
            printf("  Invalid amount.\n");
            continue;
        }
        if (payment_cents > balance) {
            char s_max[32];
            fmt_cents(balance, s_max, sizeof(s_max));
            printf("  Amount exceeds outstanding balance (%s).\n", s_max);
            continue;
        }
        break;
    }

    /* Payment Reference */
    char payment_ref[MAX_STR];
    while (1) {
        get_input("Payment Reference: ", payment_ref, sizeof(payment_ref));
        if (!validate_text(payment_ref, MAX_STR - 1)) {
            printf("  Invalid reference (non-empty, no | ; , chars).\n");
            continue;
        }
        if (payment_ref_exists(payment_ref, g_chain, g_chain_count,
                               g_pending, g_pending_count)) {
            printf("  Payment reference already used. Choose a unique one.\n");
            continue;
        }
        break;
    }

    long long new_paid = paid + payment_cents;
    InvoiceStatus new_status = (new_paid >= total) ? INV_SETTLED : INV_PARTIAL;

    /* Build payment transaction */
    Transaction tx;
    memset(&tx, 0, sizeof(tx));
    tx.type = TX_PAYMENT_MADE;
    strncpy(tx.invoice_id,   invoice_id,   sizeof(tx.invoice_id) - 1);
    strncpy(tx.student_id,   student_id,   sizeof(tx.student_id) - 1);
    strncpy(tx.student_name, student_name, sizeof(tx.student_name) - 1);
    tx.total_amount = total;
    tx.amount_paid  = payment_cents;
    strncpy(tx.payment_ref, payment_ref, sizeof(tx.payment_ref) - 1);
    strncpy(tx.due_date,    due_date,    sizeof(tx.due_date) - 1);
    tx.status = new_status;

    /* Sign the transaction */
    sign_tx(&tx);

    if (g_pending_count >= MAX_PENDING) {
        printf("  Pending queue full.\n");
        return;
    }

    g_pending[g_pending_count++] = tx;

    /* Auto-generate settle tx if fully paid */
    if (new_paid >= total && g_pending_count < MAX_PENDING) {
        Transaction settle;
        memset(&settle, 0, sizeof(settle));
        settle.type = TX_INVOICE_SETTLE;
        strncpy(settle.invoice_id,   invoice_id,   sizeof(settle.invoice_id) - 1);
        strncpy(settle.student_id,   student_id,   sizeof(settle.student_id) - 1);
        strncpy(settle.student_name, student_name, sizeof(settle.student_name) - 1);
        settle.total_amount = total;
        settle.amount_paid  = 0;
        strncpy(settle.due_date, due_date, sizeof(settle.due_date) - 1);
        settle.status = INV_SETTLED;
        g_pending[g_pending_count++] = settle;
        printf("  Invoice fully paid — auto-generated SETTLE transaction.\n");
    }

    save_pending(g_pending, g_pending_count);

    char s_pay[32];
    fmt_cents(payment_cents, s_pay, sizeof(s_pay));
    printf("\n  Payment of %s recorded for %s. Awaiting mining.\n",
           s_pay, invoice_id);
}

static void do_confirm_payment(void) {
    char invoice_id[32];

    printf("\n-- Confirm Payment --\n");
    get_input("Invoice ID: ", invoice_id, sizeof(invoice_id));

    long long total, paid;
    InvoiceStatus status;
    if (!get_invoice_state(invoice_id, g_chain, g_chain_count,
                           &total, &paid, &status)) {
        printf("  Invoice %s not found on chain.\n", invoice_id);
        return;
    }

    /* Show payment events */
    printf("\n  Recorded payments for %s:\n", invoice_id);
    int found_payments = 0;
    for (int i = 0; i < g_chain_count; i++) {
        Block *b = &g_chain[i];
        if (strcmp(b->tx.invoice_id, invoice_id) == 0 &&
            b->tx.type == TX_PAYMENT_MADE) {
            char amt[32];
            fmt_cents(b->tx.amount_paid, amt, sizeof(amt));
            printf("    Ref: %-20s  Amount: %s\n", b->tx.payment_ref, amt);
            found_payments = 1;
        }
    }
    if (!found_payments) {
        printf("    (no payments recorded on chain)\n");
        return;
    }

    /* Find student info */
    char student_id[32]     = "";
    char student_name[MAX_STR] = "";
    char due_date[16]       = "";
    long long tx_total      = total;
    for (int i = 0; i < g_chain_count; i++) {
        if (strcmp(g_chain[i].tx.invoice_id, invoice_id) == 0 &&
            g_chain[i].tx.type == TX_INVOICE_CREATE) {
            strncpy(student_id,   g_chain[i].tx.student_id,   sizeof(student_id) - 1);
            strncpy(student_name, g_chain[i].tx.student_name, sizeof(student_name) - 1);
            strncpy(due_date,     g_chain[i].tx.due_date,      sizeof(due_date) - 1);
            tx_total = g_chain[i].tx.total_amount;
            break;
        }
    }

    /* Payment Reference */
    char payment_ref[MAX_STR];
    while (1) {
        get_input("Payment Reference to confirm: ", payment_ref, sizeof(payment_ref));
        if (!validate_text(payment_ref, MAX_STR - 1)) {
            printf("  Invalid reference.\n");
            continue;
        }
        /* Check it exists in chain as PAYMENT_MADE */
        int ref_found = 0;
        for (int i = 0; i < g_chain_count; i++) {
            if (strcmp(g_chain[i].tx.invoice_id, invoice_id) == 0 &&
                g_chain[i].tx.type == TX_PAYMENT_MADE &&
                strcmp(g_chain[i].tx.payment_ref, payment_ref) == 0) {
                ref_found = 1;
                break;
            }
        }
        if (!ref_found) {
            printf("  Payment reference not found for this invoice.\n");
            continue;
        }
        break;
    }

    /* Confirmed by */
    char confirmed_by[MAX_STR];
    while (1) {
        get_input("Confirmed By (finance officer name): ", confirmed_by, sizeof(confirmed_by));
        if (validate_text(confirmed_by, MAX_STR - 1))
            break;
        printf("  Invalid name.\n");
    }

    Transaction tx;
    memset(&tx, 0, sizeof(tx));
    tx.type = TX_PAYMENT_CONFIRM;
    strncpy(tx.invoice_id,   invoice_id,   sizeof(tx.invoice_id) - 1);
    strncpy(tx.student_id,   student_id,   sizeof(tx.student_id) - 1);
    strncpy(tx.student_name, student_name, sizeof(tx.student_name) - 1);
    tx.total_amount = tx_total;
    tx.amount_paid  = 0;
    strncpy(tx.payment_ref,  payment_ref,  sizeof(tx.payment_ref) - 1);
    strncpy(tx.confirmed_by, confirmed_by, sizeof(tx.confirmed_by) - 1);
    strncpy(tx.due_date, due_date, sizeof(tx.due_date) - 1);
    tx.status = INV_CONFIRMED;

    /* Sign the transaction */
    sign_tx(&tx);

    if (g_pending_count >= MAX_PENDING) {
        printf("  Pending queue full.\n");
        return;
    }

    g_pending[g_pending_count++] = tx;
    save_pending(g_pending, g_pending_count);

    printf("\n  Confirmation for ref %s recorded. Awaiting mining.\n", payment_ref);
}

/* ------------------------------------------------------------------ */
/* Mining                                                               */
/* ------------------------------------------------------------------ */

static void do_mine(void) {
    printf("\n-- Mine Pending Transactions --\n");

    if (g_pending_count == 0) {
        printf("  No pending transactions.\n");
        return;
    }

    printf("  Mining %d transaction(s) at difficulty %d...\n\n",
           g_pending_count, g_difficulty);

    /* Determine starting prev_hash */
    char prev_hash[HASH_LEN];
    if (g_chain_count > 0) {
        strncpy(prev_hash, g_chain[g_chain_count - 1].hash, HASH_LEN);
    } else {
        memset(prev_hash, '0', 64);
        prev_hash[64] = '\0';
    }

    int current_id = g_chain_count;

    for (int i = 0; i < g_pending_count; i++) {
        Block block;
        memset(&block, 0, sizeof(block));
        block.block_id   = current_id;
        block.timestamp  = time(NULL);
        block.difficulty = g_difficulty;
        block.tx         = g_pending[i];
        strncpy(block.prev_hash, prev_hash, HASH_LEN);

        compute_tx_hash(&block.tx, block.tx_hash);

        printf("  Mining block %d (%s)...", current_id,
               tx_type_str(block.tx.type));
        fflush(stdout);

        int attempts = mine_block(&block);

        save_block(&block);

        printf(" done!  Nonce: %-8d  Hash: %.12s...\n",
               attempts, block.hash);

        strncpy(prev_hash, block.hash, HASH_LEN);
        current_id++;
    }

    /* Clear pending */
    g_pending_count = 0;
    save_pending(g_pending, 0);

    /* Reload chain */
    reload_state();

    printf("\n  All transactions mined successfully.\n");
}

static void do_view_pending(void) {
    printf("\n-- Pending Transactions --\n");

    if (g_pending_count == 0) {
        printf("  No pending transactions.\n");
        return;
    }

    printf("  %-4s  %-18s  %-14s  %-20s  %s\n",
           "#", "Type", "Invoice", "Student", "Amount");
    printf("  %s\n", "--------------------------------------------------------------");

    for (int i = 0; i < g_pending_count; i++) {
        Transaction *tx = &g_pending[i];
        char amt[32];
        fmt_cents(tx->amount_paid, amt, sizeof(amt));
        printf("  %-4d  %-18s  %-14s  %-20s  %s\n",
               i + 1,
               tx_type_str(tx->type),
               tx->invoice_id,
               tx->student_name,
               (tx->amount_paid > 0) ? amt : "-");
    }
}

/* ------------------------------------------------------------------ */
/* Blockchain views                                                     */
/* ------------------------------------------------------------------ */

static void do_view_chain(void) {
    printf("\n-- Blockchain (%d blocks) --\n\n", g_chain_count);

    if (g_chain_count == 0) {
        printf("  Chain is empty.\n");
        return;
    }

    printf("  %-5s  %-20s  %-18s  %-14s  %-14s  %s\n",
           "Block", "Timestamp", "Type", "Invoice", "Student", "Hash");
    printf("  %s\n",
           "-------------------------------------------------------------------------");

    for (int i = 0; i < g_chain_count; i++) {
        Block *b = &g_chain[i];

        char ts[32];
        struct tm *tm_info = localtime(&b->timestamp);
        strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tm_info);

        char amt[32];
        fmt_cents(b->tx.amount_paid, amt, sizeof(amt));

        printf("  %-5d  %-20s  %-18s  %-14s  %-14s  %.12s...\n",
               b->block_id,
               ts,
               tx_type_str(b->tx.type),
               b->tx.invoice_id,
               b->tx.student_id,
               b->hash);
    }
}

static void do_verify_chain(void) {
    printf("\n-- Verify Chain Integrity --\n\n");

    if (g_chain_count == 0) {
        printf("  Chain is empty.\n");
        return;
    }

    /* Work on a fresh load so we don't mutate g_chain */
    static Block verify_chain[MAX_BLOCKS];
    int verify_count = 0;
    load_blockchain(verify_chain, &verify_count);

    int valid = verify_blockchain(verify_chain, verify_count);

    /* Signature verification pass */
    printf("\n  -- Signature Verification --\n");
    for (int i = 0; i < verify_count; i++) {
        Block *b = &verify_chain[i];
        if (b->tx.signer_id[0] == '\0') {
            printf("  Block %d: UNSIGNED (no signer)\n", b->block_id);
            continue;
        }

        SigningKey sk;
        if (!find_key(g_keys, g_key_count, b->tx.signer_id, &sk)) {
            printf("  Block %d: UNKNOWN SIGNER '%s' (key not found)\n",
                   b->block_id, b->tx.signer_id);
            valid = 0;
            continue;
        }

        char tx_hash[HASH_LEN];
        compute_tx_hash(&b->tx, tx_hash);
        if (verify_signature(tx_hash, sk.key_hex, b->tx.signature)) {
            printf("  Block %d: SIGNATURE VALID (signer: %s)\n",
                   b->block_id, b->tx.signer_id);
        } else {
            printf("  Block %d: SIGNATURE INVALID (signer: %s)\n",
                   b->block_id, b->tx.signer_id);
            valid = 0;
        }
    }

    printf("\n  %s\n", valid ? "Chain integrity: VALID" : "Chain integrity: FAILED");
}

/* ------------------------------------------------------------------ */
/* Settings                                                             */
/* ------------------------------------------------------------------ */

static void do_settings(void) {
    while (1) {
        printf("\n-- Settings --\n");
        printf("  1. Set Mining Difficulty (current: %d)\n", g_difficulty);
        printf("  0. Back\n");

        int choice = get_int_input("Choice: ", 0, 1);
        if (choice == 0)
            return;

        int new_diff = get_int_input("New difficulty (1-6): ", 1, 6);
        g_difficulty = new_diff;
        save_config(g_difficulty);
        printf("  Difficulty set to %d.\n", g_difficulty);
    }
}

/* ------------------------------------------------------------------ */
/* Submenus                                                             */
/* ------------------------------------------------------------------ */

static void menu_invoice(void) {
    while (1) {
        printf("\n-- Invoice Management --\n");
        printf("  1. Create Invoice\n");
        printf("  2. View Invoice Status\n");
        printf("  0. Back\n");

        int choice = get_int_input("Choice: ", 0, 2);
        switch (choice) {
            case 0: return;
            case 1: do_create_invoice(); break;
            case 2: do_view_invoice();   break;
        }
    }
}

static void menu_payments(void) {
    while (1) {
        printf("\n-- Payment Operations --\n");
        printf("  1. Record Payment\n");
        printf("  2. Confirm Payment\n");
        printf("  0. Back\n");

        int choice = get_int_input("Choice: ", 0, 2);
        switch (choice) {
            case 0: return;
            case 1: do_record_payment();  break;
            case 2: do_confirm_payment(); break;
        }
    }
}

static void menu_mining(void) {
    while (1) {
        printf("\n-- Mining --\n");
        printf("  1. Mine Pending Transactions\n");
        printf("  2. View Pending Transactions\n");
        printf("  0. Back\n");

        int choice = get_int_input("Choice: ", 0, 2);
        switch (choice) {
            case 0: return;
            case 1: do_mine();         break;
            case 2: do_view_pending(); break;
        }
    }
}

static void menu_blockchain(void) {
    while (1) {
        printf("\n-- Blockchain --\n");
        printf("  1. View Full Chain\n");
        printf("  2. Verify Chain Integrity\n");
        printf("  0. Back\n");

        int choice = get_int_input("Choice: ", 0, 2);
        switch (choice) {
            case 0: return;
            case 1: do_view_chain();   break;
            case 2: do_verify_chain(); break;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Key Management                                                       */
/* ------------------------------------------------------------------ */

static void do_generate_key(void) {
    char user_id[64];
    char role[32];

    printf("\n-- Generate Signing Key --\n");
    get_input("User ID: ", user_id, sizeof(user_id));
    if (user_id[0] == '\0') {
        printf("  User ID cannot be empty.\n");
        return;
    }

    /* Check if key already exists */
    SigningKey existing;
    if (find_key(g_keys, g_key_count, user_id, &existing)) {
        printf("  Key already exists for '%s'.\n", user_id);
        return;
    }

    get_input("Role (e.g. admin, finance, student): ", role, sizeof(role));
    if (role[0] == '\0')
        strncpy(role, "user", sizeof(role) - 1);

    SigningKey sk;
    memset(&sk, 0, sizeof(sk));
    strncpy(sk.user_id, user_id, sizeof(sk.user_id) - 1);
    strncpy(sk.role, role, sizeof(sk.role) - 1);

    if (!generate_key(sk.key_hex)) {
        printf("  ERROR: failed to generate key from /dev/urandom.\n");
        return;
    }

    save_key(&sk);
    if (g_key_count < MAX_KEYS)
        g_keys[g_key_count++] = sk;

    printf("  Key generated for '%s' (role: %s).\n", user_id, role);
    printf("  Key: %.16s... (stored in data/keys.txt)\n", sk.key_hex);
}

static void do_list_keys(void) {
    printf("\n-- Registered Signing Keys --\n\n");

    if (g_key_count == 0) {
        printf("  No keys registered.\n");
        return;
    }

    printf("  %-20s  %-12s  %s\n", "User ID", "Role", "Key (first 16 chars)");
    printf("  %s\n", "----------------------------------------------------");
    for (int i = 0; i < g_key_count; i++) {
        printf("  %-20s  %-12s  %.16s...\n",
               g_keys[i].user_id, g_keys[i].role, g_keys[i].key_hex);
    }
}

static void menu_keys(void) {
    while (1) {
        printf("\n-- Key Management --\n");
        printf("  1. Generate New Key\n");
        printf("  2. List Registered Users\n");
        printf("  0. Back\n");

        int choice = get_int_input("Choice: ", 0, 2);
        switch (choice) {
            case 0: return;
            case 1: do_generate_key(); break;
            case 2: do_list_keys();    break;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Main                                                                 */
/* ------------------------------------------------------------------ */

int main(void) {
    ensure_data_dir();
    load_config(&g_difficulty);
    load_blockchain(g_chain, &g_chain_count);
    load_pending(g_pending, &g_pending_count);
    load_keys(g_keys, &g_key_count);

    printf("=== ALU School Fees Blockchain System ===\n");
    printf("  Loaded %d block(s), %d pending transaction(s), %d signing key(s).\n",
           g_chain_count, g_pending_count, g_key_count);

    while (1) {
        printf("\n=== Main Menu ===\n");
        printf("  1. Invoice Management\n");
        printf("  2. Payment Operations\n");
        printf("  3. Mining\n");
        printf("  4. Blockchain\n");
        printf("  5. Settings\n");
        printf("  6. Key Management\n");
        printf("  0. Exit\n");

        int choice = get_int_input("Choice: ", 0, 6);
        switch (choice) {
            case 0:
                printf("Goodbye.\n");
                return 0;
            case 1: menu_invoice();    break;
            case 2: menu_payments();   break;
            case 3: menu_mining();     break;
            case 4: menu_blockchain(); break;
            case 5: do_settings();     break;
            case 6: menu_keys();       break;
        }
    }
}

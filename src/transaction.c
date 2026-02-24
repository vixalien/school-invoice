#include "transaction.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

void generate_invoice_id(char *out, Block *chain, int chain_count,
                         Transaction *pending, int pending_count) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    int year = t->tm_year + 1900;

    int max_num = 0;

    /* Scan chain for highest number this year */
    for (int i = 0; i < chain_count; i++) {
        const char *id = chain[i].tx.invoice_id;
        int y, n;
        if (sscanf(id, "INV-%d-%d", &y, &n) == 2 && y == year) {
            if (n > max_num)
                max_num = n;
        }
    }

    /* Scan pending */
    for (int i = 0; i < pending_count; i++) {
        const char *id = pending[i].invoice_id;
        int y, n;
        if (sscanf(id, "INV-%d-%d", &y, &n) == 2 && y == year) {
            if (n > max_num)
                max_num = n;
        }
    }

    snprintf(out, 32, "INV-%04d-%04d", year, max_num + 1);
}

int validate_text(const char *s, int max_len) {
    if (!s || s[0] == '\0')
        return 0;
    int len = 0;
    for (const char *p = s; *p; p++, len++) {
        if (*p == '|' || *p == ';' || *p == ',')
            return 0;
    }
    return len <= max_len;
}

int parse_amount(const char *s, long long *cents_out) {
    if (!s || s[0] == '\0')
        return 0;

    /* Must be positive decimal: digits, optional single dot, up to 2 decimal places */
    const char *p = s;
    long long whole = 0;
    long long frac = 0;
    int frac_digits = 0;
    int has_dot = 0;

    if (*p == '-' || *p == '+')
        return 0; /* reject sign */

    while (*p) {
        if (*p >= '0' && *p <= '9') {
            if (has_dot) {
                frac_digits++;
                if (frac_digits > 2)
                    return 0;
                frac = frac * 10 + (*p - '0');
            } else {
                whole = whole * 10 + (*p - '0');
            }
        } else if (*p == '.' && !has_dot) {
            has_dot = 1;
        } else {
            return 0;
        }
        p++;
    }

    /* Normalize fractional part to cents */
    if (frac_digits == 0)
        frac = 0;
    else if (frac_digits == 1)
        frac *= 10;

    long long cents = whole * 100 + frac;
    if (cents <= 0)
        return 0;

    *cents_out = cents;
    return 1;
}

int validate_date(const char *s) {
    if (!s || strlen(s) != 10)
        return 0;
    /* YYYY-MM-DD */
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (s[i] != '-')
                return 0;
        } else {
            if (!isdigit((unsigned char)s[i]))
                return 0;
        }
    }
    int year, month, day;
    if (sscanf(s, "%d-%d-%d", &year, &month, &day) != 3)
        return 0;
    if (month < 1 || month > 12)
        return 0;
    if (day < 1 || day > 31)
        return 0;
    return 1;
}

int validate_student_id(const char *s) {
    if (!s || s[0] == '\0')
        return 0;
    int len = 0;
    for (const char *p = s; *p; p++, len++) {
        if (!isalnum((unsigned char)*p) && *p != '-')
            return 0;
    }
    return len > 0 && len <= 20;
}

int get_invoice_state(const char *invoice_id, Block *chain, int count,
                      long long *total, long long *paid, InvoiceStatus *status) {
    int found = 0;
    *total = 0;
    *paid = 0;
    *status = INV_PENDING;

    for (int i = 0; i < count; i++) {
        Transaction *tx = &chain[i].tx;
        if (strcmp(tx->invoice_id, invoice_id) != 0)
            continue;
        found = 1;
        switch (tx->type) {
            case TX_INVOICE_CREATE:
                *total = tx->total_amount;
                *status = INV_PENDING;
                break;
            case TX_PAYMENT_MADE:
                *paid += tx->amount_paid;
                if (*paid >= *total)
                    *status = INV_SETTLED;
                else
                    *status = INV_PARTIAL;
                break;
            case TX_PAYMENT_CONFIRM:
                if (*status == INV_PARTIAL || *status == INV_PENDING)
                    *status = INV_CONFIRMED;
                break;
            case TX_INVOICE_SETTLE:
                *status = INV_SETTLED;
                break;
        }
    }

    return found;
}

int invoice_exists(const char *invoice_id, Block *chain, int count,
                   Transaction *pending, int pending_count) {
    for (int i = 0; i < count; i++) {
        if (strcmp(chain[i].tx.invoice_id, invoice_id) == 0)
            return 1;
    }
    for (int i = 0; i < pending_count; i++) {
        if (strcmp(pending[i].invoice_id, invoice_id) == 0)
            return 1;
    }
    return 0;
}

int payment_ref_exists(const char *ref, Block *chain, int count,
                       Transaction *pending, int pending_count) {
    for (int i = 0; i < count; i++) {
        if (chain[i].tx.payment_ref[0] != '\0' &&
            strcmp(chain[i].tx.payment_ref, ref) == 0)
            return 1;
    }
    for (int i = 0; i < pending_count; i++) {
        if (pending[i].payment_ref[0] != '\0' &&
            strcmp(pending[i].payment_ref, ref) == 0)
            return 1;
    }
    return 0;
}

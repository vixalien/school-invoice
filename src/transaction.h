#ifndef TRANSACTION_H
#define TRANSACTION_H

#include "blockchain.h"

/* Generate next invoice ID: INV-YYYY-NNNN */
void generate_invoice_id(char *out, Block *chain, int chain_count,
                         Transaction *pending, int pending_count);

/* Validate text field: reject |;, chars, enforce max length, non-empty */
int validate_text(const char *s, int max_len);

/* Parse positive decimal amount string (e.g. "1500.00") -> cents */
int parse_amount(const char *s, long long *cents_out);

/* Validate YYYY-MM-DD date string */
int validate_date(const char *s);

/* Validate student ID: alphanumeric + hyphens only, max 20 chars */
int validate_student_id(const char *s);

/* Scan chain for all events of invoice_id, compute current state */
int get_invoice_state(const char *invoice_id, Block *chain, int count,
                      long long *total, long long *paid, InvoiceStatus *status);

/* Check if invoice_id already exists in chain or pending */
int invoice_exists(const char *invoice_id, Block *chain, int count,
                   Transaction *pending, int pending_count);

/* Check if payment_ref is already used */
int payment_ref_exists(const char *ref, Block *chain, int count,
                       Transaction *pending, int pending_count);

#endif

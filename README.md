# ALU School Fees Blockchain System

A blockchain-based school fees management system written in C, built as a university summative project.

## Design

- **One transaction per block** — clean, auditable trail
- **Amounts in cents** (integer arithmetic, no float rounding)
- **Invoice state from chain scan** — no separate state file; pure blockchain
- **Pending transactions file** bridges user actions and mining
- **TX_INVOICE_SETTLE auto-generated** when payment reaches zero balance

## Build

```
make
./school_fees
```

## Transaction Types

| Type | Description |
|------|-------------|
| `INVOICE_CREATE` | New invoice issued to a student |
| `PAYMENT_MADE` | Payment recorded against an invoice |
| `PAYMENT_CONFIRM` | Finance officer confirms a payment |
| `INVOICE_SETTLE` | Invoice fully settled (auto-generated) |

## Data Files

| File | Purpose |
|------|---------|
| `data/blockchain.txt` | Append-only chain (pipe-delimited, 16 fields/line) |
| `data/pending.txt` | Unmined transactions (overwritten on each mine) |
| `data/config.txt` | Settings (`difficulty=N`) |

## Menu Structure

```
Main Menu
├── 1. Invoice Management
│   ├── 1. Create Invoice
│   └── 2. View Invoice Status
├── 2. Payment Operations
│   ├── 1. Record Payment
│   └── 2. Confirm Payment
├── 3. Mining
│   ├── 1. Mine Pending Transactions
│   └── 2. View Pending Transactions
├── 4. Blockchain
│   ├── 1. View Full Chain
│   └── 2. Verify Chain Integrity
└── 5. Settings
    └── 1. Set Mining Difficulty
```

## Default PoW Difficulty

3 leading zeros (configurable via Settings menu).

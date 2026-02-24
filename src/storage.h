#ifndef STORAGE_H
#define STORAGE_H

#include "blockchain.h"

void ensure_data_dir(void);

int load_blockchain(Block *chain, int *count);
int save_block(const Block *block);

int load_pending(Transaction *pending, int *count);
int save_pending(Transaction *pending, int count);

int load_config(int *difficulty);
int save_config(int difficulty);

#endif

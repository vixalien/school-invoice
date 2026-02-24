#ifndef MINING_H
#define MINING_H

#include "blockchain.h"

/* Increments nonce until hash meets difficulty; returns attempt count */
int mine_block(Block *block);

#endif

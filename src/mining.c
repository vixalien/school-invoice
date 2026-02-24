#include "mining.h"
#include "blockchain.h"

int mine_block(Block *block) {
    block->nonce = 0;
    do {
        block->nonce++;
        compute_block_hash(block);
    } while (!hash_meets_difficulty(block->hash, block->difficulty));
    return block->nonce;
}

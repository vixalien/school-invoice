CC     = gcc
CFLAGS = -Wall -Wextra -std=c11 -Isrc
TARGET = school_fees
SRC    = src/main.c src/blockchain.c src/transaction.c \
         src/mining.c src/storage.c src/sha256.c src/signing.c

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET)

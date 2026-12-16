CC ?= gcc
CFLAGS ?= -O2 -std=c17 -Wall -Wextra -Werror -pthread
LIBS := -lm -pthread

.PHONY: all run disasm clean

all: branchless_bench

branchless_bench: branchless_bench.c
	$(CC) $(CFLAGS) branchless_bench.c -o $@ $(LIBS)

run: all
	./branchless_bench

disasm: all
	objdump -d -M intel branchless_bench > branchless_bench.asm

clean:
	rm -f branchless_bench *.asm *.o

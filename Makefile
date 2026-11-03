CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -pedantic -O2
.PHONY: test clean
test:
	mkdir -p .build
	$(CC) $(CFLAGS) tests/abi_header_test.c -o .build/abi_header_test
	.build/abi_header_test
clean:
	rm -rf .build

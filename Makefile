CC ?= cc
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic
.PHONY: test clean asan demo
test:
	mkdir -p .build
	$(CC) $(CFLAGS) tests/abi_header_test.c -o .build/abi_header_test
	.build/abi_header_test
	$(CC) $(CFLAGS) -pthread native/counter_engine.c tests/native_counter_test.c -o .build/native_counter_test
	@out="$$(.build/native_counter_test)"; test "$$out" = "42"; printf 'ABI-linked native counter executable: %s\n' "$$out"
demo:
	mkdir -p .build
	$(CC) $(CFLAGS) -pthread native/counter_engine.c tests/native_counter_test.c -o .build/native_counter_test
	.build/native_counter_test
asan:
	$(MAKE) test CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer"
clean:
	rm -rf .build

CC ?= cc
AR ?= ar
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic
.PHONY: test clean asan demo lib
lib:
	mkdir -p .build
	$(CC) $(CFLAGS) -pthread -c native/counter_engine.c -o .build/counter_engine.o
	$(AR) rcs .build/libattoxp_counter.a .build/counter_engine.o
test: lib
	$(CC) $(CFLAGS) tests/abi_header_test.c -o .build/abi_header_test
	.build/abi_header_test
	$(CC) $(CFLAGS) -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	@out="$$(.build/native_counter_test)"; test "$$out" = "42"; printf 'STATIC-LIB ABI-linked counter: %s\n' "$$out"
demo: lib
	$(CC) $(CFLAGS) -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	.build/native_counter_test
asan:
	$(MAKE) test CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer"
clean:
	rm -rf .build

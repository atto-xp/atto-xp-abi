CC ?= cc
AR ?= ar
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic
.PHONY: test clean asan demo lib llvm-bridge
lib:
	mkdir -p .build
	$(CC) $(CFLAGS) -pthread -c native/counter_engine.c -o .build/counter_engine.o
	$(CC) $(CFLAGS) -pthread -c native/counter_llvm_entry.c -o .build/counter_llvm_entry.o
	$(AR) rcs .build/libattoxp_counter.a .build/counter_engine.o .build/counter_llvm_entry.o
test: lib
	$(CC) $(CFLAGS) tests/abi_header_test.c -o .build/abi_header_test
	.build/abi_header_test
	$(CC) $(CFLAGS) -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	@out="$$(.build/native_counter_test)"; test "$$out" = "42"; printf 'STATIC-LIB ABI-linked counter: %s\n' "$$out"
	$(CC) $(CFLAGS) -UNDEBUG native/attoxp_wire.c tests/wire_test.c -o .build/wire_test
	.build/wire_test
demo: lib
	$(CC) $(CFLAGS) -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	.build/native_counter_test
llvm-bridge: lib
	clang -Werror -Wno-override-module -x ir tests/llvm_counter_entry.ll -x none .build/libattoxp_counter.a -pthread -o .build/llvm_counter_entry
	@python3 -c 'import subprocess; p=subprocess.run([".build/llvm_counter_entry"], check=False); assert p.returncode==42, p.returncode; print("LLVM_IR_TO_NATIVE_ABI_COUNTER_PASS=42")'
asan:
	$(MAKE) test CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer"
clean:
	rm -rf .build

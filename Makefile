CC ?= cc
AR ?= ar
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic
.PHONY: test clean asan demo lib llvm-bridge llvm-ir-roundtrip
lib:
	mkdir -p .build
	$(CC) $(CFLAGS) -pthread -c native/counter_engine.c -o .build/counter_engine.o
	$(CC) $(CFLAGS) -pthread -c native/counter_llvm_entry.c -o .build/counter_llvm_entry.o
	$(AR) rcs .build/libattoxp_counter.a .build/counter_engine.o .build/counter_llvm_entry.o
test: lib
	$(CC) $(CFLAGS) tests/abi_header_test.c -o .build/abi_header_test
	.build/abi_header_test
	$(CC) $(CFLAGS) -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	@.build/native_counter_test > .build/native_counter.out && printf '42\n' | diff -u - .build/native_counter.out && printf 'STATIC-LIB ABI-linked counter: 42\n'
demo: lib
	$(CC) $(CFLAGS) -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	.build/native_counter_test
llvm-bridge: lib
	clang -Werror -Wno-override-module -x ir tests/llvm_counter_entry.ll -x none .build/libattoxp_counter.a -pthread -o .build/llvm_counter_entry
	@python3 -c 'import subprocess; p=subprocess.run([".build/llvm_counter_entry"], check=False); assert p.returncode==42, p.returncode; print("LLVM_IR_TO_NATIVE_ABI_COUNTER_PASS=42")'
# Exercise real LLVM IR emission AND codegen of the same production C engine.
# This verifies backend native codegen, not AttoLang source compiler admission.
llvm-ir-roundtrip:
	mkdir -p .build
	clang -std=c11 -O1 -pthread -S -emit-llvm native/counter_engine.c -o .build/counter_engine.ll
	clang -std=c11 -O1 -pthread -c -x ir .build/counter_engine.ll -o .build/counter_engine_llvm.o
	$(CC) $(CFLAGS) -pthread -c native/counter_llvm_entry.c -o .build/counter_llvm_entry.o
	$(AR) rcs .build/libattoxp_counter_llvm.a .build/counter_engine_llvm.o .build/counter_llvm_entry.o
	$(CC) $(CFLAGS) -pthread tests/native_counter_test.c .build/libattoxp_counter_llvm.a -o .build/native_counter_from_llvm
	@.build/native_counter_from_llvm > .build/llvm_counter.out && printf '42\n' | diff -u - .build/llvm_counter.out && printf 'LLVM_CODEGEN_NATIVE_COUNTER_PASS=42\n'

asan:
	$(MAKE) test CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer"
clean:
	rm -rf .build

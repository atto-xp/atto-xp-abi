CC ?= cc
AR ?= ar
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic
.PHONY: test clean asan demo lib llvm-bridge bridge-host guest-bridge
lib:
	mkdir -p .build
	$(CC) $(CFLAGS) -pthread -c native/counter_engine.c -o .build/counter_engine.o
	$(CC) $(CFLAGS) -pthread -c native/counter_llvm_entry.c -o .build/counter_llvm_entry.o
	$(AR) rcs .build/libattoxp_counter.a .build/counter_engine.o .build/counter_llvm_entry.o
test: lib bridge-host
	$(CC) $(CFLAGS) -UNDEBUG tests/abi_header_test.c -o .build/abi_header_test
	.build/abi_header_test
	$(CC) $(CFLAGS) -UNDEBUG -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	@out="$$(.build/native_counter_test)"; test "$$out" = "42"; printf 'STATIC-LIB ABI-linked counter: %s\n' "$$out"
demo: lib
	$(CC) $(CFLAGS) -UNDEBUG -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	.build/native_counter_test
llvm-bridge: lib
	clang -Werror -Wno-override-module -x ir tests/llvm_counter_entry.ll -x none .build/libattoxp_counter.a -pthread -o .build/llvm_counter_entry
	@python3 -c 'import subprocess; p=subprocess.run([".build/llvm_counter_entry"], check=False); assert p.returncode==42, p.returncode; print("LLVM_IR_TO_NATIVE_ABI_COUNTER_PASS=42")'
bridge-host:
	mkdir -p .build
	$(CC) $(CFLAGS) -UNDEBUG -pthread native/counter_engine.c native/atto_guest_value_bridge.c tests/atto_guest_host_stub.c -o .build/atto_guest_host_stub
	@.build/atto_guest_host_stub; status=$?; test "$status" -eq 42; echo 'ATTOXP_HOST_SCALAR_ABI_BRIDGE=PASS'
guest-bridge:
	bash ci/atto_guest_bridge.sh
asan:
	$(MAKE) test CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer"
clean:
	rm -rf .build

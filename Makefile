CC ?= cc
AR ?= ar
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic
.PHONY: test clean asan demo lib llvm-bridge guest-bridge-stubs official-atto-guest
lib:
	mkdir -p .build
	$(CC) $(CFLAGS) -pthread -c native/counter_engine.c -o .build/counter_engine.o
	$(CC) $(CFLAGS) -pthread -c native/counter_llvm_entry.c -o .build/counter_llvm_entry.o
	$(AR) rcs .build/libattoxp_counter.a .build/counter_engine.o .build/counter_llvm_entry.o
test: lib guest-bridge-stubs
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
asan:
	$(MAKE) test CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer"
clean:
	rm -rf .build

guest-bridge-stubs: lib
	$(CC) $(CFLAGS) -pthread native/guest_scalar_bridge.c tests/guest_stub_42.c .build/libattoxp_counter.a -o .build/guest_scalar_42
	@set +e; .build/guest_scalar_42 >/dev/null 2>&1; s=$$?; set -e; test "$$s" -eq 42; echo "C_STUB_TO_NATIVE_ABI_42_PASS (NOT ATTO GUEST)"
	$(CC) $(CFLAGS) -pthread native/guest_scalar_bridge.c tests/guest_stub_41.c .build/libattoxp_counter.a -o .build/guest_scalar_41
	@set +e; .build/guest_scalar_41 >/dev/null 2>&1; s=$$?; set -e; test "$$s" -eq 126; echo "INVALID_SCALAR_BRIDGE_REJECT_PASS"

official-atto-guest: lib
	bash scripts/verify_official_atto_guest_abi.sh

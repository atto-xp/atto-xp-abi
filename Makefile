CC ?= cc
AR ?= ar
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic
.PHONY: test clean asan demo lib llvm-bridge llvm-ir-roundtrip guest-bridge-stubs official-atto-guest bridge-host guest-bridge
lib:
	mkdir -p .build
	$(CC) $(CFLAGS) -pthread -c native/counter_engine.c -o .build/counter_engine.o
	$(CC) $(CFLAGS) -pthread -c native/counter_llvm_entry.c -o .build/counter_llvm_entry.o
	$(AR) rcs .build/libattoxp_counter.a .build/counter_engine.o .build/counter_llvm_entry.o
test: lib guest-bridge-stubs bridge-host
	$(CC) $(CFLAGS) -UNDEBUG tests/abi_header_test.c -o .build/abi_header_test
	.build/abi_header_test
	$(CC) $(CFLAGS) -UNDEBUG tests/counter_step_oracle.c -o .build/counter_step_oracle
	.build/counter_step_oracle
	$(CC) $(CFLAGS) -UNDEBUG -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	@.build/native_counter_test > .build/native_counter.out && printf '42\n' | diff -u - .build/native_counter.out && printf 'STATIC-LIB ABI-linked counter: 42\n'
	$(CC) $(CFLAGS) -UNDEBUG -pthread tests/formal_counter_refinement.c .build/libattoxp_counter.a -o .build/formal_counter_refinement
	.build/formal_counter_refinement
	$(CC) $(CFLAGS) -UNDEBUG native/attoxp_wire.c tests/wire_test.c -o .build/wire_test
	.build/wire_test
	$(CC) $(CFLAGS) -UNDEBUG native/attoxp_wire.c tests/wire_mutation_test.c -o .build/wire_mutation_test
	.build/wire_mutation_test
demo: lib
	$(CC) $(CFLAGS) -UNDEBUG -pthread tests/native_counter_test.c .build/libattoxp_counter.a -o .build/native_counter_test
	.build/native_counter_test
llvm-bridge: lib
	clang -Werror -Wno-override-module -x ir tests/llvm_counter_entry.ll -x none .build/libattoxp_counter.a -pthread -o .build/llvm_counter_entry
	@python3 -c 'import subprocess,sys; p=subprocess.run([".build/llvm_counter_entry"],stdout=subprocess.PIPE,stderr=subprocess.PIPE); sys.exit(0 if p.returncode==42 and p.stdout==b"" and p.stderr==b"" else 1)' && printf 'LLVM_IR_TO_NATIVE_ABI_COUNTER_PASS=42\n'
# Exercise real LLVM IR emission AND codegen of the same production C engine.
# This verifies backend native codegen, not AttoLang source compiler admission.
llvm-ir-roundtrip:
	mkdir -p .build
	clang -std=c11 -O1 -pthread -S -emit-llvm native/counter_engine.c -o .build/counter_engine.ll
	clang -std=c11 -O1 -pthread -c -x ir .build/counter_engine.ll -o .build/counter_engine_llvm.o
	$(CC) $(CFLAGS) -pthread -c native/counter_llvm_entry.c -o .build/counter_llvm_entry.o
	$(AR) rcs .build/libattoxp_counter_llvm.a .build/counter_engine_llvm.o .build/counter_llvm_entry.o
	$(CC) $(CFLAGS) -UNDEBUG -pthread tests/native_counter_test.c .build/libattoxp_counter_llvm.a -o .build/native_counter_from_llvm
	@.build/native_counter_from_llvm > .build/llvm_counter.out && printf '42\n' | diff -u - .build/llvm_counter.out && printf 'LLVM_CODEGEN_NATIVE_COUNTER_PASS=42\n'

asan:
	$(MAKE) test CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer"
clean:
	rm -rf .build


guest-bridge-stubs: lib
	$(CC) $(CFLAGS) -pthread native/guest_scalar_bridge.c tests/guest_stub_42.c .build/libattoxp_counter.a -o .build/guest_scalar_42
	@python3 -c 'import subprocess,sys; p=subprocess.run([".build/guest_scalar_42"],stdout=subprocess.PIPE,stderr=subprocess.PIPE); sys.exit(0 if p.returncode==42 and p.stdout==b"" and p.stderr==b"" else 1)' && echo 'C_STUB_TO_NATIVE_ABI_42_PASS (NOT ATTO GUEST)'
	$(CC) $(CFLAGS) -pthread native/guest_scalar_bridge.c tests/guest_stub_41.c .build/libattoxp_counter.a -o .build/guest_scalar_41
	@python3 -c 'import subprocess,sys; p=subprocess.run([".build/guest_scalar_41"],stdout=subprocess.PIPE,stderr=subprocess.PIPE); sys.exit(0 if p.returncode==126 and p.stdout==b"" and p.stderr==b"" else 1)' && echo 'INVALID_SCALAR_BRIDGE_REJECT_PASS'

official-atto-guest: lib
	bash scripts/verify_official_atto_guest_abi.sh

# Scalar bridge consumes data-only integer results, never guest-owned authority.
bridge-host:
	mkdir -p .build
	$(CC) $(CFLAGS) -UNDEBUG -pthread native/counter_engine.c native/atto_guest_value_bridge.c tests/atto_guest_host_stub.c -o .build/atto_guest_host_stub
	@python3 -c 'import subprocess,sys; p=subprocess.run([".build/atto_guest_host_stub"],stdout=subprocess.PIPE,stderr=subprocess.PIPE); sys.exit(0 if p.returncode==42 and p.stdout==b"" and p.stderr==b"" else 1)' && echo 'ATTOXP_HOST_SCALAR_ABI_BRIDGE=PASS'

guest-bridge:
	bash ci/atto_guest_bridge.sh

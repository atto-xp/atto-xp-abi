; Separately compiled LLVM IR calling AttoXP C11 static library.
; This IR is independently authored, NOT output of oreslang-llvmc.
; It proves the LLVM IR -> Clang -> C ABI linking and runtime path only.
declare i32 @axp_counter_42_v1()
define i32 @main() {
entry:
  %result = call i32 @axp_counter_42_v1()
  ret i32 %result
}

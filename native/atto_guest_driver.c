/* Compiler-created LLVM object exports this renamed AttoLang entrypoint.
 * No function/closure is sent through an actor channel: this is a direct,
 * trusted native link-time entrypoint with data-only return value. */
extern int attoxp_guest_main(void);
extern int axp_guest_value_to_counter_v1(int guest_value);

int main(void) {
  const int guest_value = attoxp_guest_main();
  return axp_guest_value_to_counter_v1(guest_value);
}

/* Host-only ABI bridge fixture. Does not pretend to be AttoLang output. */
extern int axp_guest_value_to_counter_v1(int guest_value);
int main(void) {
  if (axp_guest_value_to_counter_v1(1000001) != 125) return 126;
  if (axp_guest_value_to_counter_v1(-1000001) != 125) return 126;
  return axp_guest_value_to_counter_v1(42);
}

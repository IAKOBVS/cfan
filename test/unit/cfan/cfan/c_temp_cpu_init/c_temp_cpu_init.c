/* The CPU temp tmpfs output feature was removed. Keep the contract slot as a
 * guard so the configuration cannot silently come back. */
static void
contract_c_temp_cpu_init(void)
{
#ifdef CFAN_FILE_TEMP_CPU
	CHECK(0, "CFAN_FILE_TEMP_CPU must stay undefined");
#endif
}

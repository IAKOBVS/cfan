/* spec_nv_cleanup */
static void
contract_nv_cleanup(void)
{
	{
		fixture_reset();
		fake_nvml_reset();
		const int before = fake_nvml.shutdown_calls;
		nv_cleanup();
		CHECK(fake_nvml.shutdown_calls == before + 1, "nv_cleanup shuts down initialized NVML");
		nv_device = NULL;
		nv_inited = 0;

		fake_nvml_reset();
		nv_cleanup();
		CHECK(fake_nvml.shutdown_calls == 0, "nv_cleanup skips shutdown when uninitialized");
	}
}

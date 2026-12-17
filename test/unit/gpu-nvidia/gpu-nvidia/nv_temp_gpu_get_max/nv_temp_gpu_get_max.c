static void
child_nv_temp_gpu_get_max_fail(void)
{
	fixture_reset();
	fake_nvml.temp_ret = NVML_ERROR_FAKE;
	(void)nv_temp_gpu_get_max();
}

/* spec_nv_temp_gpu_get_max */
static void
contract_nv_temp_gpu_get_max(void)
{
	{
		fixture_reset();
		fake_nvml_reset();
		CHECK(nv_temp_gpu_get_max() == 72, "GPU max reports hottest device");
		fake_nvml.temps[1] = 30;
		CHECK(nv_temp_gpu_get_max() == 45, "GPU max follows updated temperatures");
		nv_device_count = 0;
		CHECK(nv_temp_gpu_get_max() == 0, "GPU max is zero with no devices");
	}
	{
		EXPECT_ABORT(run_child(child_nv_temp_gpu_get_max_fail), "GPU max failure terminates");
	}
}

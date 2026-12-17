/* spec_nv_nvmlDeviceGetTemperature */
static void
contract_nv_nvmlDeviceGetTemperature(void)
{
	{
		fixture_reset();
		unsigned int temp = 0;
		const nvmlReturn_t ret = nv_nvmlDeviceGetTemperature(100, NVML_TEMPERATURE_GPU, &temp);
		CHECK(ret == NVML_SUCCESS && temp == 45, "nv temperature helper reads fake GPU");
	#if USE_NVML_DEVICEGETTEMPERATUREV
		CHECK(fake_nvml.temp_v_calls == 1 && fake_nvml.temp_legacy_calls == 0,
		      "versioned temperature API selected");
		CHECK(fake_nvml.last_version == nvmlTemperature_v1, "versioned struct reports v1");
	#else
		CHECK(fake_nvml.temp_legacy_calls == 1 && fake_nvml.temp_v_calls == 0,
		      "legacy temperature API selected");
	#endif
		CHECK(fake_nvml.last_sensor == NVML_TEMPERATURE_GPU, "GPU sensor selector forwarded");
	}
	{
		fixture_reset();
		fake_nvml.temp_ret = NVML_ERROR_FAKE;
		unsigned int temp = 0;
		const nvmlReturn_t ret = nv_nvmlDeviceGetTemperature(100, NVML_TEMPERATURE_GPU, &temp);
		CHECK(ret == NVML_ERROR_FAKE, "NVML temperature failure is returned to caller");
	}
}

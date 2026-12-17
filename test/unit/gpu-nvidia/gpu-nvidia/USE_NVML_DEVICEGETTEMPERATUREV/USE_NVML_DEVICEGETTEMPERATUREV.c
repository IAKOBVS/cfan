/* spec_USE_NVML_DEVICEGETTEMPERATUREV */
static void
contract_USE_NVML_DEVICEGETTEMPERATUREV(void)
{
	{
		fixture_reset();
		unsigned int temp = 0;
		(void)nv_nvmlDeviceGetTemperature(100, NVML_TEMPERATURE_GPU, &temp);
		if (USE_NVML_DEVICEGETTEMPERATUREV) {
			CHECK(fake_nvml.temp_v_calls == 1 && fake_nvml.temp_legacy_calls == 0,
			      "flag selects versioned temperature API");
		} else {
			CHECK(fake_nvml.temp_v_calls == 0 && fake_nvml.temp_legacy_calls == 1,
			      "flag selects legacy temperature API");
		}
	}
}

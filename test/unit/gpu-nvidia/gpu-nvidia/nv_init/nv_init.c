static void
child_nv_init_fail(int flag)
{
	fixture_reset();
	free(nv_device);
	nv_device = NULL;
	nv_inited = 0;
	fake_nvml_reset();
	switch (flag) {
	case 0: fake_nvml.init_ret = NVML_ERROR_FAKE; break;
	case 1: fake_nvml.count_ret = NVML_ERROR_FAKE; break;
	case 2: fake_nvml.handle_ret = NVML_ERROR_FAKE; break;
	default: wrap_calloc_fail = 1; break;
	}
	nv_init();
}

static void
child_nv_init_init_fail(void) { child_nv_init_fail(0); }

static void
child_nv_init_count_fail(void) { child_nv_init_fail(1); }

static void
child_nv_init_handle_fail(void) { child_nv_init_fail(2); }

static void
child_nv_init_calloc_fail(void) { child_nv_init_fail(3); }

/* spec_nv_init */
static void
contract_nv_init(void)
{
	{
		fixture_reset();
		free(nv_device);
		nv_device = NULL;
		nv_device_count = 0;
		nv_inited = 0;
		fake_nvml_reset();
		nv_init();
		CHECK(fake_nvml.init_calls == 1, "nv_init calls nvmlInit once");
		CHECK(fake_nvml.count_calls == 1, "nv_init queries device count");
		CHECK(nv_device_count == 2 && fake_nvml.handle_calls == 2, "nv_init populates handles");
		CHECK(nv_device != NULL && nv_device[0] == 100 && nv_device[1] == 101,
		      "nv_init stores handles");
		CHECK(nv_inited == 1, "nv_init marks NVML initialized");
	}
	{
		EXPECT_ABORT(run_child(child_nv_init_init_fail), "nvmlInit failure terminates");
		EXPECT_ABORT(run_child(child_nv_init_count_fail), "device count failure terminates");
		EXPECT_ABORT(run_child(child_nv_init_handle_fail), "device handle failure terminates");
		EXPECT_ABORT(run_child(child_nv_init_calloc_fail), "device allocation failure terminates");
	}
}

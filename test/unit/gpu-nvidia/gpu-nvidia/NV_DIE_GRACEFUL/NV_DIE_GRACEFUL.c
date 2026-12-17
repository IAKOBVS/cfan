static void
call_nv_die_success(void)
{
	NV_DIE_GRACEFUL(NVML_SUCCESS);
}

static void
call_nv_die_failure(void)
{
	NV_DIE_GRACEFUL(NVML_ERROR_FAKE);
}

/* spec_NV_DIE_GRACEFUL */
static void
contract_NV_DIE_GRACEFUL(void)
{
	{
		fixture_reset();
		char *out = NULL;
		size_t len = 0;
		int status = capture_child(call_nv_die_success, STDERR_FILENO, &out, &len);
		EXPECT_ABORT(status, "NV_DIE_GRACEFUL terminates on success code");
		CHECK(len == 0, "NV_DIE_GRACEFUL prints nothing for success code");
		free(out);

		status = capture_child(call_nv_die_failure, STDERR_FILENO, &out, &len);
		EXPECT_ABORT(status, "NV_DIE_GRACEFUL terminates on failure code");
		CHECK(out && strstr(out, "fake nvml error") != NULL,
		      "NV_DIE_GRACEFUL prints NVML error string");
		free(out);
	}
}

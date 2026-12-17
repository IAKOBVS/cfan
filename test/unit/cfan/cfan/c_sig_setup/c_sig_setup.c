static void
child_sig_setup_fail(void)
{
	fixture_reset();
	wrap_signal_fail_at = 1;
	c_sig_setup();
}

/* spec_c_sig_setup */
static void
contract_c_sig_setup(void)
{
	{
		fixture_reset();
		struct sigaction old_term, old_int, old_hup;
		CHECK(sigaction(SIGTERM, NULL, &old_term) == 0, "save SIGTERM");
		CHECK(sigaction(SIGINT, NULL, &old_int) == 0, "save SIGINT");
		CHECK(sigaction(SIGHUP, NULL, &old_hup) == 0, "save SIGHUP");
		c_sig_setup();
		struct sigaction current;
		const int signals[] = {SIGTERM, SIGINT, SIGHUP};
		for (unsigned int i = 0; i < LEN(signals); ++i) {
			CHECK(sigaction(signals[i], NULL, &current) == 0, "query handler");
			CHECK(current.sa_handler == c_sig_handler, "signal handler installed");
		}
		(void)sigaction(SIGTERM, &old_term, NULL);
		(void)sigaction(SIGINT, &old_int, NULL);
		(void)sigaction(SIGHUP, &old_hup, NULL);
	}
	{
		EXPECT_ABORT(run_child(child_sig_setup_fail), "signal registration failure terminates");
	}
}

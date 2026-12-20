static void
child_sig_setup_fail(void)
{
	fixture_reset();
	wrap_signal_fail_at = 1;
	c_sig_setup();
}

static void
child_sig_setup_fail_int(void)
{
	fixture_reset();
	wrap_signal_fail_at = 2;
	c_sig_setup();
}

static void
child_sig_setup_fail_hup(void)
{
	fixture_reset();
	wrap_signal_fail_at = 3;
	c_sig_setup();
}

static void
child_sig_setup_fail_no_errno(int at)
{
	fixture_reset();
	errno = 0;
	wrap_signal_errno = 0;
	wrap_signal_fail_at = at;
	c_sig_setup();
}

static void
child_sig_setup_fail_term_no_errno(void)
{
	child_sig_setup_fail_no_errno(1);
}

static void
child_sig_setup_fail_int_no_errno(void)
{
	child_sig_setup_fail_no_errno(2);
}

static void
child_sig_setup_fail_hup_no_errno(void)
{
	child_sig_setup_fail_no_errno(3);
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
		EXPECT_ABORT(run_child(child_sig_setup_fail_int),
		             "SIGINT registration failure terminates");
		EXPECT_ABORT(run_child(child_sig_setup_fail_hup),
		             "SIGHUP registration failure terminates");
		EXPECT_ABORT(run_child(child_sig_setup_fail_term_no_errno),
		             "SIGTERM failure without errno terminates");
		EXPECT_ABORT(run_child(child_sig_setup_fail_int_no_errno),
		             "SIGINT failure without errno terminates");
		EXPECT_ABORT(run_child(child_sig_setup_fail_hup_no_errno),
		             "SIGHUP failure without errno terminates");
	}
}

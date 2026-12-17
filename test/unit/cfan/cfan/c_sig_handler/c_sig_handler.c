/* spec_c_sig_handler */
static void
contract_c_sig_handler(void)
{
	{
		fixture_reset();
		c_sig_handler(SIGTERM);
		CHECK(c_sig_caught == 1, "signal handler sets flag");
		c_sig_handler(SIGHUP);
		CHECK(c_sig_caught == 1, "signal handler idempotent");
	}
	{
		fixture_reset();
		c_sig_setup();
		CHECK(raise(SIGTERM) == 0, "raise SIGTERM");
		CHECK(c_sig_caught == 1, "delivered signal sets flag through installed handler");
	}
}

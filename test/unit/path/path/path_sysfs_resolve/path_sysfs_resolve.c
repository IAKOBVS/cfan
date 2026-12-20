/* spec_path_sysfs_resolve */
static void
contract_path_sysfs_resolve(void)
{
	{
		char *input = strdup(sysfs_like_path);
		CHECK(input != NULL, "strdup fixture path");
		if (input == NULL)
			return;
		char *p = path_sysfs_resolve(input);
		CHECK(p == input, "existing sysfs path returned unchanged");
		if (p != input)
			free(p);
		free(input);
	}
	{
		char *input = strdup("/tmp/opencode/cfan-fixture/no-such-file");
		CHECK(input != NULL, "strdup missing path");
		if (input == NULL)
			return;
		char *p = path_sysfs_resolve(input);
		CHECK(p == NULL, "non-sysfs missing path has no match");
		if (p != input)
			free(p);
		free(input);
	}
	{
		char *input = strdup(sysfs_like_path);
		CHECK(input != NULL, "strdup fixture path");
		if (input == NULL)
			return;
		wrap_access_fail_path = sysfs_like_path;
		wrap_glob_mode = 1;
		wrap_glob_result = sysfs_resolved_path;
		char *p = path_sysfs_resolve(input);
		clear_wrappers();
		CHECK(p != NULL && p != input && !strcmp(p, sysfs_resolved_path),
		      "glob hit returns malloc'd resolved path");
		if (p != input)
			free(p);
		free(input);
	}
	{
		char *input = strdup(sysfs_like_path);
		CHECK(input != NULL, "strdup fixture path");
		if (input == NULL)
			return;
		wrap_access_fail_path = sysfs_like_path;
		wrap_glob_mode = 2;
		char *p = path_sysfs_resolve(input);
		clear_wrappers();
		CHECK(p == NULL, "glob nomatch returns NULL");
		if (p != input)
			free(p);
		free(input);
	}
	{
		char *input = strdup(sysfs_like_path);
		CHECK(input != NULL, "strdup fixture path");
		if (input == NULL)
			return;
		wrap_access_fail_path = sysfs_like_path;
		wrap_glob_mode = 3;
		char *p = path_sysfs_resolve(input);
		clear_wrappers();
		CHECK(p == NULL, "glob error returns NULL");
		if (p != input)
			free(p);
		free(input);
	}
	{
		char *input = strdup(sysfs_like_path);
		CHECK(input != NULL, "strdup fixture path");
		if (input == NULL)
			return;
		wrap_access_fail_path = sysfs_like_path;
		wrap_regcomp_fail = 1;
		char *p = path_sysfs_resolve(input);
		clear_wrappers();
		CHECK(p == NULL, "regex compile error returns NULL");
		if (p != input)
			free(p);
		free(input);
	}
	{
		char *input = strdup(sysfs_like_path);
		CHECK(input != NULL, "strdup fixture path");
		if (input == NULL)
			return;
		wrap_access_fail_path = sysfs_like_path;
		wrap_glob_mode = 1;
		wrap_glob_result = sysfs_resolved_path;
		wrap_malloc_fail = 1;
		char *p = path_sysfs_resolve(input);
		clear_wrappers();
		CHECK(p == NULL, "allocation failure returns NULL");
		if (p != input)
			free(p);
		free(input);
	}
}

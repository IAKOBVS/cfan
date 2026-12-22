#!/bin/sh
# Requires the test overlay produced by `python3 build.py test`.
# Compiles cfan-print.c as a release build (no ENABLE_ASSERTS) against the
# overlay config so CFAN_PATH points at the test runtime dir, then runs it
# with no curve file present.
set -u
root=$(cd "$(dirname "$0")/../../.." && pwd)
overlay=${CFAN_OVERLAY:-/tmp/opencode/cfan-test-overlay}
out=${OUT:-/tmp/opencode/cfan-audit}
mkdir -p "$out"
ulimit -c 0 2>/dev/null || true
# The bug needs the curve file to be absent.
rm -f "${CFAN_RUNTIME:-/tmp/opencode/cfan-test-runtime}"/curve
cc -std=gnu11 -Wall -Wextra -I "$root/lib" \
	-include "$overlay/config.h" "$root/cfan-print.c" \
	-o "$out/cfan-print-release" || exit 2
"$out/cfan-print-release" >/dev/null
echo "release build exit=$? (expected: 1 with a diagnostic when the curve file is missing)"

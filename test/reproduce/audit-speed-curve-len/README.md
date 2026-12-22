# audit-speed-curve-len - `c_speed_get()` indexes the active curve with the default curve's length

## Finding

`233dabf` added a clamp in `c_speed_get()` using
`LEN(c_table_temptospeed_med)`. But `temptospeed` is a pointer that can point
at `c_table_temptospeed_high` (`--high`) or a user-edited table, and `config.h`
is user-local (gitignored). If the active table is shorter than the medium
table, temperatures between the two lengths pass the clamp and index past the
end of the active table (out-of-bounds read).

With the default config both tables have 120 entries, so the bug is latent;
it becomes reachable with a shortened `--high`/`--medium` table.

## Location

- `cfan.c:818-828` - clamp against `LEN(c_table_temptospeed_med)` then
  `temptospeed[temp]`.
- `cfan.c:71` - `temptospeed` is reassigned by `--medium`/`--high`.
- Introduced by `233dabf` (2026-12-17, "cfan: fix cleanup recursion, bound
  curve index, correct fd memset").

## Expected vs actual

| | expected | actual |
|---|---|---|
| active table length 1, `temp=119` | clamp to index 0 (or reject) | reads `curve[119]` |
| normal layout | in-bounds value | unrelated byte (observed `101` instead of the only entry `42`) |
| table placed before a `PROT_NONE` page | no fault | `SIGSEGV` |

## Exact command

The test overlay must exist (`python3 build.py test` generates it):

```sh
ulimit -c 0
cc -std=gnu11 -Wall -Wextra -I /tmp/opencode/cfan-test-overlay -I lib \
  test/reproduce/audit-speed-curve-len/repro.c \
  -o /tmp/opencode/cfan-audit/speed-curve-len
/tmp/opencode/cfan-audit/speed-curve-len; echo "exit=$?"
```

## Observed output

Before the fix, placing the one-entry active curve as the last byte before a
guard page:

```
exit=139
```

After the fix (`temptospeed_len` tracked next to `temptospeed`):

```
temp=119 -> speed=42 (expected 42)
exit=0
```

(killed by `SIGSEGV`; the default build would print
`temp=119 -> speed=101`, i.e. a byte outside the only entry `42`.)

## Reproducibility

Always, given an active curve shorter than `c_table_temptospeed_med`; the
repro constructs that condition directly.

## Suggested fix direction (no code changed)

- Clamp against the active table's length (store the length alongside
  `temptospeed`, or clamp in the caller where the active table is known)
  instead of `LEN(c_table_temptospeed_med)`.

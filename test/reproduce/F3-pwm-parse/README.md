# F3 - unvalidated PWM line parsing

## Finding

`c_fanspeed_get` passes the raw sysfs line and its length to `c_atou_le3`,
which assumes 1-3 ASCII decimal digits. Lines that are longer than 3
characters or contain non-digits are silently mis-parsed instead of being
rejected.

## Location

- `cfan.c:293-302` - `c_fanspeed_get`: `return c_atou_le3(fanspeed, (int)fanspeed_len);`
- `util.h:214-225` - `c_atou_le3`: special-cases length 2 and 3, otherwise
  parses only `buf[0]`; no digit validation.

## Expected vs actual

Expected: an invalid PWM line is rejected (`(unsigned int)-1`) or clamped to
0-255. Actual:

| line | length | actual | note |
|---|---|---|---|
| `1234` | 4 | `1` | length > 3 falls through to the 1-digit branch |
| `abc` | 3 | `5451` | `('a'-'0')*100 + ('b'-'0')*10 + ('c'-'0')` |
| `-1` | 2 | `4294967267` | `('-' - '0')*10 + 1 = -29` as unsigned |

`IMPROVEMENT-PLAN.md` lists `abc -> 49`; that is only the first character
(`'a'-'0'`). With the full 3-character line the observed value is `5451`.
`1234 -> 1` and `-1 -> 4294967267` match the plan.

## Exact command

```sh
cc -std=gnu11 -Wall -Wextra -I/home/james/.local/src/iakobvs-workspace/cfan \
  test/reproduce/F3-pwm-parse/repro.c -o /tmp/opencode/cfan-repro/f3
/tmp/opencode/cfan-repro/f3
```

The repro mirrors `c_gets_len` (open + `c_read_line`) followed by the same
`c_atou_le3` call as `c_fanspeed_get`; it does not link `cfan.c`.

## Observed output

```
  line="1234" len=4 -> c_fanspeed_get-equivalent = 1 (0x00000001)
  line="abc" len=3 -> c_fanspeed_get-equivalent = 5451 (0x0000154b)
  line="-1" len=2 -> c_fanspeed_get-equivalent = 4294967267 (0xffffffe3)
```

Exit status 0.

## Root-cause analysis

`c_atou_le3` is documented as requiring 1-3 decimal digits, but neither
`c_fanspeed_get` nor `c_atou_le3` enforces it. For length 4 the function
falls into the `len != 2 && len != 3` default and reads only `buf[0]`; for
non-digits it performs arithmetic on the raw character codes (`'-' - '0'` is
negative, `'a' - '0'` is 49); the result is returned as `unsigned int`.

Downstream, `c_fanspeed_max_get` returns this value and `c_mainloop` asserts
`last_speed <= 255` (compiled out in release), then feeds it into
`c_step_get`, where the huge value distorts ramping.

## Reproducibility

Always (deterministic). The wrapper-free repro is exact for the parsing path;
no race or harness limitation.

## Suggested fix direction (no code)

Validate that the line is 1-3 characters and every character is a decimal
digit before converting; return the `(unsigned)-1` sentinel on failure.
Clamp the parsed value to 0-255 before it reaches the ramp logic.

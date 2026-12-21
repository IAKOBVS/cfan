# F4 - unconditional millidegree suffix strip in `c_temp_fd_get`

## Finding

`c_temp_fd_get` blindly removes the last three characters of the line,
assuming they are the `000` of a millidegree value. Negative values and
values shorter than four digits are mis-parsed.

## Location

- `temp.h:38-44` - length check `read_sz <= S_LEN("000")`, then
  `read_sz -= S_LEN("000")`, NUL-terminate, `c_atou_le3`.
- Consumer: `cfan.c:76-88` - `c_temp_sysfs_max_get` takes the maximum of all
  sensors, so a huge value from one bad sensor dominates.

## Expected vs actual

| input | expected | actual |
|---|---|---|
| `-5000` | -5 (or sentinel) | `4294967271` (`0xffffffe7`) |
| `5500` | 5.5 (or sentinel) | `5` |
| `55000` | 55 | `55` |

## Exact command

```sh
cc -std=gnu11 -Wall -Wextra -I/home/james/.local/src/iakobvs-workspace/cfan \
  test/reproduce/F4-temp-parse/repro.c -o /tmp/opencode/cfan-repro/f4
/tmp/opencode/cfan-repro/f4
```

## Observed output

```
expected: millidegrees/1000 as a temperature in degrees C
          "-5000" -> -5 (or a sentinel), "5500" -> 5, "55000" -> 55
-5000
   -> 4294967271 (0xffffffe7)
5500
    -> 5 (0x00000005)
55000
   -> 55 (0x00000037)
```

Exit status 0.

## Root-cause analysis

The parser assumes the last three characters are always `000`.
`"-5000"` has length 5, so after the strip the buffer is `"-5"`; `c_atou_le3`
with length 2 computes `('-' - '0')*10 + 5 = -25`, returned as
`unsigned int` = 4294967271. `"5500"` has length 4, so the strip leaves `"5"`
and returns 5. The function never validates that the stripped suffix was
`000`, never handles a sign, and never checks the digit characters.

Because `c_temp_sysfs_max_get` takes the maximum, the wrapped huge value wins
over every real sensor and pins the fan to maximum speed.

## Reproducibility

Always (deterministic). Uses `tmpfile()`; `pread` works on it. No race or
harness limitation.

## Suggested fix direction (no code)

Validate that the line is all digits (optionally a leading `-`), parse the
full millidegree integer, then divide by 1000 (with rounding if desired).
Reject or clamp negative results instead of wrapping them, and keep the
existing read-error sentinel.

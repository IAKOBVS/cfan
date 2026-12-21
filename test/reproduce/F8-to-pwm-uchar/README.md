# F8 - `TO_PWM` uses the wrong divisor and overflows `unsigned char`

## Finding

`TO_PWM(x)` scales a percentage tick with `x * 255 / 10` instead of
`x * 255 / 100`. For a 0-100 tick this yields values up to 2550, which are
then truncated when stored in an `unsigned char` table entry.

## Location

- `curve.c:16` - `#define TO_PWM(x) (int)((x) * 255 / 10)`
- `curve.c:27-33` - `points_med[]` built from `TO_PWM(20)`, `TO_PWM(50)`,
  `TO_PWM(70)`, `TO_PWM(100)`
- `curve.c:68-72` - endpoint values cast to `unsigned char` without clamping
  (the interpolation path at `:90-97` does clamp).

## Expected vs actual

| expression | expected | actual |
|---|---|---|
| `TO_PWM(20)` | 51 (`20*255/100`) | 510 |
| `(unsigned char)TO_PWM(20)` in table | 51 | 254 (`510 mod 256`) |
| `TO_PWM(100)` | 255 | 2550 |

## Exact command

```sh
cc -std=gnu11 -Wall -Wextra -I/home/james/.local/src/iakobvs-workspace/cfan \
  test/reproduce/F8-to-pwm-uchar/repro.c -o /tmp/opencode/cfan-repro/f8
/tmp/opencode/cfan-repro/f8
```

The repro `#include`s `curve.c` directly so it exercises the real macro and
table.

## Observed output

```
TO_PWM(20)  = 510 (x*255/10)
TO_PWM(100) = 2550
points_med[0][1] = 510 (stored as int)
curve_interpolate table[45] = 254 (unsigned char of 510)
table[44]=254 table[46]=255
expected: TO_PWM(20) == 51 (20*255/100), table[45] == 51
```

Exit status 0.

## Root-cause analysis

`TO_PWM` treats its argument as out of 10 while the table supplies percent
values 0-100, so every PWM target is 10x too large. The point tables store
`int`, so the bad value survives there; `curve_interpolate` casts to
`unsigned char` for the output table, reducing it modulo 256 (510 -> 254).
The endpoint branches (`curve.c:68`, `:72`) cast without clamping, so even
`TO_PWM(100) = 2550` becomes `246` at high temperatures, while the
interpolated interior is clamped to 255 - an inconsistent curve.

## Reproducibility

Always (deterministic arithmetic). No race or harness limitation.

## Suggested fix direction (no code)

Change the divisor to 100 (`x * 255 / 100`), and clamp the endpoint casts to
0-255 the same way the interpolation path does. Consider keeping the table in
a wider type or clamping before the `unsigned char` conversion.

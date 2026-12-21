# F2 - unsigned underflow in `c_step_get` ramp-down

## Finding

When `last_speed < STEPDOWN_MAX`, the ramp-down expression
`last_speed - STEPDOWN_MAX` wraps around in `unsigned int`, so the fan speed
jumps to ~4.29e9 instead of staying in the 0-255 PWM domain.

## Location

- `step.h:58` - `*curr_speed = MAX(*curr_speed, last_speed - STEPDOWN_MAX);`
- Caller workaround: `cfan.c:857-860` - `c_mainloop` refuses to run when
  `STEPDOWN_MAX > temptospeed[0]` (the minimum curve speed).

## Expected vs actual

| input | expected | actual |
|---|---|---|
| `curr=2, last=3, temp=60, hot=0` | `curr <= 255` (floor at 0) | `curr = 4294967291` (`0xfffffffb`) |

`STEPDOWN_MAX` is 8 in the current `config.h`.

## Exact command

```sh
cc -std=gnu11 -Wall -Wextra -I/home/james/.local/src/iakobvs-workspace/cfan \
  test/reproduce/F2-step-underflow/repro.c -o /tmp/opencode/cfan-repro/f2
/tmp/opencode/cfan-repro/f2
```

## Observed output

```
STEPDOWN_MAX=8
input:  curr_speed=2 last_speed=3 temp=60 hot_secs=0
output: curr_speed=4294967291 hot=0
expected: curr_speed <= 255 (ramp-down floor)
actual:   UNDERFLOW (last_speed - STEPDOWN_MAX wrapped)
```

Exit status 0 (no crash in a release/no-assert build).

## Root-cause analysis

`last_speed` and `STEPDOWN_MAX` are unsigned. With `last_speed = 3` and
`STEPDOWN_MAX = 8`, `3 - 8` is computed modulo 2^32 = 4294967291, and
`MAX(2, 4294967291)` keeps the huge value. The post-condition
`CFAN_ASSERT(*curr_speed <= 255)` (`step.h:60`) is compiled out unless
`ENABLE_ASSERTS` is defined, so nothing catches it in release builds. In an
assert-enabled build the same input aborts (`SIGABRT`) instead.

`c_mainloop` avoids the underflow only by rejecting configurations where the
minimum curve value is below `STEPDOWN_MAX`; that also rejects otherwise valid
curves, and setting `STEPDOWN_MAX 0` disables down-ramping entirely.

## Reproducibility

Always (deterministic, pure arithmetic). No race, no harness needed.

## Suggested fix direction (no code)

Use a saturating subtraction for the ramp-down floor, e.g. only subtract when
`last_speed > STEPDOWN_MAX` (otherwise floor at 0), and keep the final clamp to
0-255. That removes the need for the `c_mainloop` pre-check and allows
`STEPDOWN_MAX 0` to mean "no down-ramp limit" rather than "disabled".

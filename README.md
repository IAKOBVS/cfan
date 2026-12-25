# cfan
A minimal fan speed controller written in C.
# Features
- Zero runtime dependencies: directly uses sysfs from Linux.
- Silent: avoids ramping up for short spikes, as in opening a browser, unless it is already too hot.
- Custom temperatures: provide your own temperature files or C functions in table-temp.def.h.
- Nvidia GPU temperature monitoring with NVML (optional).
- Publishes the CPU temperature to other programs (for example dwmblocks-fast)
  through a binaryfs counter at `/tmp/cfan/temp_cpu.bfs`.
# Building
The [binaryfs](https://github.com/iakobvs/binaryfs) IPC header is tracked as the `lib/binaryfs` git submodule. Clone with submodules, or initialize it in an existing checkout:
```
$ git clone --recurse-submodules <repo>
$ git submodule update --init --recursive
```
```
$ make config
$ make
$ sudo make install
```
# Usage
Sudo is required to set fan speed to sysfs.
```
$ sudo cfan
```
## Configuration
Fan speed is configured in config.h, which temperatures to use in table-temp.h.

#ifndef CONFIG_H
#	define CONFIG_H 1

/* Monitor Nvidia GPU with NVML. (Uncomment to enable)
 * For open-Source drivers, where you can use monitor temperature through
 * sysfs, place the path to the temperature file in table-temp.h. */
#	define USE_CUDA 1
/* How often to update. (secs) */
#	define INTERVAL_UPDATE 1
/* Maximum fan speed change per update when ramping down (0-255). */
#	define STEPDOWN_MAX 8
/* Amount of seconds to wait before significantly ramping up in fan speed. */
#	define SPIKE_MAX 3
/* Set speed to this value on exit. */
#	define FANSPEED_DEFAULT 60
/* Set temperature to allow fans to instantly ramp up signifcantly. */
#	define SPIKE_TEMP_MAX 70
#	define FAN_CURVE_DEFAULT c_table_temptospeed_med

#	define CFAN_PATH "/tmp/cfan"
#	define CFAN_FILE_CURVE "curve"
#	define CFAN_FILE_LOCK "cfan.lock"

/* GPU temperature source. binaryfs (see lib/binaryfs/binaryfs.h) is the
 * default: nvspeed publishes whole degrees Celsius as a uint32 value (int64
 * API, 0..UINT32_MAX) and cfan reads it with bfs_read_weak(), which never
 * blocks. Set to 0 to read
 * the legacy millidegree text file instead. */
#	define CFAN_TEMP_GPU_BFS  1
#	define CFAN_GPU_BFS_PATH  "/tmp/nvspeed/temp.bfs"
#	define CFAN_GPU_TEMP_FILE "/tmp/nvspeed/temp"
/* Reads without a new binaryfs seq (nvspeed heartbeat) before the GPU source
 * is treated as stale. nvspeed bumps seq every INTERVAL (1 s by default), so
 * keep this above the ratio of this loop's period to nvspeed's. */
#	define CFAN_GPU_BFS_STALE_TICKS 3

/* Publish the CPU temperature as a binaryfs counter (whole degrees Celsius)
 * for readers such as dwmblocks-fast. Kept inside CFAN_PATH so runtime cleanup
 * removes it. Set to 0 to disable. */
#	define CFAN_TEMP_CPU_BFS 1
#	define CFAN_CPU_BFS_PATH CFAN_PATH "/temp_cpu.bfs"

/* Fan speed: 0-255
 * c_table_temptospeed[temperature] = speed */
static const unsigned char c_table_temptospeed_med[] = {
	/* 0-45c: min speed */
	/* [0] = */ 51,
	/* [1] = */ 51,
	/* [2] = */ 51,
	/* [3] = */ 51,
	/* [4] = */ 51,
	/* [5] = */ 51,
	/* [6] = */ 51,
	/* [7] = */ 51,
	/* [8] = */ 51,
	/* [9] = */ 51,
	/* [10] = */ 51,
	/* [11] = */ 51,
	/* [12] = */ 51,
	/* [13] = */ 51,
	/* [14] = */ 51,
	/* [15] = */ 51,
	/* [16] = */ 51,
	/* [17] = */ 51,
	/* [18] = */ 51,
	/* [19] = */ 51,
	/* [20] = */ 51,
	/* [21] = */ 51,
	/* [22] = */ 51,
	/* [23] = */ 51,
	/* [24] = */ 51,
	/* [25] = */ 51,
	/* [26] = */ 51,
	/* [27] = */ 51,
	/* [28] = */ 51,
	/* [29] = */ 51,
	/* [30] = */ 51,
	/* [31] = */ 51,
	/* [32] = */ 51,
	/* [33] = */ 51,
	/* [34] = */ 51,
	/* [35] = */ 51,
	/* [36] = */ 51,
	/* [37] = */ 51,
	/* [38] = */ 51,
	/* [39] = */ 51,
	/* [40] = */ 51,
	/* [41] = */ 51,
	/* [42] = */ 51,
	/* [43] = */ 51,
	/* [44] = */ 51,
	/* [45] = */ 51,

	/* 46-59c: low speed */
	/* [46] = */ 55,
	/* [47] = */ 60,
	/* [48] = */ 68,
	/* [49] = */ 73,
	/* [50] = */ 79,
	/* [51] = */ 84,
	/* [52] = */ 90,
	/* [53] = */ 95,
	/* [54] = */ 101,
	/* [55] = */ 106,
	/* [56] = */ 112,
	/* [57] = */ 117,
	/* [58] = */ 123,
	/* [59] = */ 128,

	/* 60-69c: medium speed */
	/* [60] = */ 134,
	/* [61] = */ 139,
	/* [62] = */ 145,
	/* [63] = */ 150,
	/* [64] = */ 156,
	/* [65] = */ 161,
	/* [66] = */ 167,
	/* [67] = */ 172,
	/* [68] = */ 178,
	/* [69] = */ 183,

	/* 70-80c: high speed */
	/* [70] = */ 189,
	/* [71] = */ 194,
	/* [72] = */ 200,
	/* [73] = */ 205,
	/* [74] = */ 211,
	/* [75] = */ 216,
	/* [76] = */ 222,
	/* [77] = */ 227,
	/* [78] = */ 233,
	/* [79] = */ 238,
	/* [80] = */ 244,
	/* [81] = */ 249,

	/* 82-100c: max speed */
	/* [82] = */ 255,
	/* [83] = */ 255,
	/* [84] = */ 255,
	/* [85] = */ 255,
	/* [86] = */ 255,
	/* [87] = */ 255,
	/* [88] = */ 255,
	/* [89] = */ 255,
	/* [90] = */ 255,
	/* [91] = */ 255,
	/* [92] = */ 255,
	/* [93] = */ 255,
	/* [94] = */ 255,
	/* [95] = */ 255,
	/* [96] = */ 255,
	/* [97] = */ 255,
	/* [98] = */ 255,
	/* [99] = */ 255,
	/* [100] = */ 255,
	/* [101] = */ 255,
	/* [102] = */ 255,
	/* [103] = */ 255,
	/* [104] = */ 255,
	/* [105] = */ 255,
	/* [106] = */ 255,
	/* [107] = */ 255,
	/* [108] = */ 255,
	/* [109] = */ 255,
	/* [110] = */ 255,
	/* [111] = */ 255,
	/* [112] = */ 255,
	/* [113] = */ 255,
	/* [114] = */ 255,
	/* [115] = */ 255,
	/* [116] = */ 255,
	/* [117] = */ 255,
	/* [118] = */ 255,
	/* [119] = */ 255
};

/* Fan speed: 0-255
 * c_table_temptospeed[temperature] = speed */
static const unsigned char c_table_temptospeed_high[] = {
	/* 0-40c: min speed */
	/* [0] = */ 51,
	/* [1] = */ 51,
	/* [2] = */ 51,
	/* [3] = */ 51,
	/* [4] = */ 51,
	/* [5] = */ 51,
	/* [6] = */ 51,
	/* [7] = */ 51,
	/* [8] = */ 51,
	/* [9] = */ 51,
	/* [10] = */ 51,
	/* [11] = */ 51,
	/* [12] = */ 51,
	/* [13] = */ 51,
	/* [14] = */ 51,
	/* [15] = */ 51,
	/* [16] = */ 51,
	/* [17] = */ 51,
	/* [18] = */ 51,
	/* [19] = */ 51,
	/* [20] = */ 51,
	/* [21] = */ 51,
	/* [22] = */ 51,
	/* [23] = */ 51,
	/* [24] = */ 51,
	/* [25] = */ 51,
	/* [26] = */ 51,
	/* [27] = */ 51,
	/* [28] = */ 51,
	/* [29] = */ 51,
	/* [30] = */ 51,
	/* [31] = */ 51,
	/* [32] = */ 51,
	/* [33] = */ 51,
	/* [34] = */ 51,
	/* [35] = */ 51,
	/* [36] = */ 51,
	/* [37] = */ 51,
	/* [38] = */ 51,
	/* [39] = */ 51,
	/* [40] = */ 51,

	/* 41-69c: linear ramp (approx +7 per degree) */
	/* [41] = */ 58,
	/* [42] = */ 65,
	/* [43] = */ 72,
	/* [44] = */ 79,
	/* [45] = */ 86,
	/* [46] = */ 93,
	/* [47] = */ 100,
	/* [48] = */ 107,
	/* [49] = */ 114,
	/* [50] = */ 121,
	/* [51] = */ 128,
	/* [52] = */ 135,
	/* [53] = */ 142,
	/* [54] = */ 149,
	/* [55] = */ 156,
	/* [56] = */ 163,
	/* [57] = */ 170,
	/* [58] = */ 177,
	/* [59] = */ 184,
	/* [60] = */ 191,
	/* [61] = */ 198,
	/* [62] = */ 205,
	/* [63] = */ 212,
	/* [64] = */ 219,
	/* [65] = */ 226,
	/* [66] = */ 233,
	/* [67] = */ 240,
	/* [68] = */ 247,
	/* [69] = */ 254,

	/* 70+c: max speed */
	/* [70] = */ 255,
	/* [71] = */ 255,
	/* [72] = */ 255,
	/* [73] = */ 255,
	/* [74] = */ 255,
	/* [75] = */ 255,
	/* [76] = */ 255,
	/* [77] = */ 255,
	/* [78] = */ 255,
	/* [79] = */ 255,
	/* [80] = */ 255,
	/* [81] = */ 255,
	/* [82] = */ 255,
	/* [83] = */ 255,
	/* [84] = */ 255,
	/* [85] = */ 255,
	/* [86] = */ 255,
	/* [87] = */ 255,
	/* [88] = */ 255,
	/* [89] = */ 255,
	/* [90] = */ 255,
	/* [91] = */ 255,
	/* [92] = */ 255,
	/* [93] = */ 255,
	/* [94] = */ 255,
	/* [95] = */ 255,
	/* [96] = */ 255,
	/* [97] = */ 255,
	/* [98] = */ 255,
	/* [99] = */ 255,
	/* [100] = */ 255,
	/* [101] = */ 255,
	/* [102] = */ 255,
	/* [103] = */ 255,
	/* [104] = */ 255,
	/* [105] = */ 255,
	/* [106] = */ 255,
	/* [107] = */ 255,
	/* [108] = */ 255,
	/* [109] = */ 255,
	/* [110] = */ 255,
	/* [111] = */ 255,
	/* [112] = */ 255,
	/* [113] = */ 255,
	/* [114] = */ 255,
	/* [115] = */ 255,
	/* [116] = */ 255,
	/* [117] = */ 255,
	/* [118] = */ 255,
	/* [119] = */ 255
};

#endif /* CONFIG_H */

#include "cpu.generated.h"

#include "gpu-nvidia.h"
#include "cfan.h"

#define CFAN_TEMP_CPU_IDX 0

/* Add sysfs temperature files, or any file, provided that
 * it uses the same format, and is continuously updated. */
static const char *c_table_temps[] = {
	/*
	 * Temperature files from sysfs MUST start with /sys/devices/platform/,
	 * not /sys/class/, to allow the program to find the correct file
	 * across reboots. These files will then be passed to path_sysfs_resolve
	 * which finds the actual file. To get the real file from a sysfs file
	 * starting with /sys/class, use the realpath command.
	 *
	 * For example:
	 * "/sys/devices/platform/coretemp.0/hwmon/hwmon2/temp1_input",
	 * "/sys/devices/platform/coretemp.0/hwmon/hwmon2/temp2_input",
	 * */
	TEMP_FILE_CPU,
#if !CFAN_TEMP_GPU_BFS
	/* Legacy text IPC from nvspeed (millidegrees). */
	CFAN_GPU_TEMP_FILE,
#endif
};

typedef unsigned int (*fn_temp)(void);

static const fn_temp c_table_fn_temps[] = {
	c_temp_sysfs_max_get,
#if CFAN_TEMP_GPU_BFS
	/* Non-blocking binaryfs IPC from nvspeed (whole degrees C). */
	c_temp_gpu_bfs_get,
#endif
	/* nv_temp_gpu_get_max, */
};

typedef void (*fn_temp_init)(void);

static const fn_temp_init c_table_fn_init[] = {
	/* The GPU source can wait up to 9 s for nvspeed: run it before c_init
	 * switches the fans to manual so the kernel keeps regulating them. */
#if CFAN_TEMP_GPU_BFS
	c_gpu_bfs_init,
#endif
#if CFAN_TEMP_CPU_BFS
	c_cpu_bfs_init,
#endif
	c_init,
	/* nv_init, */
};

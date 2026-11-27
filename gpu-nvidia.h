/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 James Tirta Halim <tirtajames45 at gmail dot com> */

#include "config.h"

#ifndef GPU_NVIDIA_H
#	define GPU_NVIDIA_H 1

#	ifdef USE_CUDA

/**
 * @brief NVML_HEADER: NVML include path selected for CUDA builds.
 *
 * @note Tests override this path with a fake NVML shim in a generated
 *   harness overlay; production builds use the CUDA installation header.
 * @anchor spec_NVML_HEADER
 */
#		define NVML_HEADER "/opt/cuda/include/nvml.h"
#		include NVML_HEADER

#		include <stdio.h>
#		include <stdlib.h>
#		include <unistd.h>
#		include <assert.h>
#		include <time.h>
#		include <errno.h>

#		include "cfan.h"
#		include "macros.h"

/**
 * @brief NV_DIE_GRACEFUL: report an NVML error, clean up, and terminate.
 *
 * @param nv_ret NVML return code to report; success skips the error line but
 *   still cleans up and terminates (call only on failure paths).
 * @pre An NVML operation has failed and process shutdown is intended.
 * @return void The macro does not return; c_exit performs cleanup and abort.
 * @note Prints nvmlErrorString when nv_ret != NVML_SUCCESS, calls nv_cleanup,
 *   then c_exit(EXIT_FAILURE).
 * @anchor spec_NV_DIE_GRACEFUL
 */
#		define NV_DIE_GRACEFUL(nv_ret)                                                                                      \
			do {                                                                                                         \
				if (nv_ret != NVML_SUCCESS)                                                                          \
					fprintf(stderr, "%s:%d:%s: %s\n", __FILE__, __LINE__, ASSERT_FUNC, nvmlErrorString(nv_ret)); \
				nv_cleanup();                                                                                        \
				c_exit(EXIT_FAILURE);                                                                                \
			} while (0)

/* May not work for older versions of CUDA, in which case, comment it out. */
/**
 * @brief USE_NVML_DEVICEGETTEMPERATUREV: compile-time flag selecting the NVML API.
 *
 * @note Object-like macro: 1 uses nvmlDeviceGetTemperatureV with
 *   nvmlTemperature_v1; 0 uses the legacy nvmlDeviceGetTemperature call.
 *   Tests exercise both variants via the generated harness overlay.
 * @anchor spec_USE_NVML_DEVICEGETTEMPERATUREV
 */
#		define USE_NVML_DEVICEGETTEMPERATUREV 1

/**
 * @brief nv_nvmlDeviceGetTemperature: read a GPU temperature through NVML.
 *
 * @param nvmlDevice_t device NVML device handle.
 * @param nvmlTemperatureSensors_t sensorType Sensor selector (usually GPU).
 * @param unsigned int *temp Output temperature in degrees C.
 * @pre temp is writable; device is a valid handle returned by nv_init.
 * @return nvmlReturn_t NVML status from the selected temperature API.
 * @post *temp holds the versioned struct temperature on success; on failure it
 *   holds whatever the selected NVML API wrote (possibly uninitialized).
 * @note Writes no process-global state; honors USE_NVML_DEVICEGETTEMPERATUREV.
 * @anchor spec_nv_nvmlDeviceGetTemperature
 */
static nvmlReturn_t
nv_nvmlDeviceGetTemperature(nvmlDevice_t device, nvmlTemperatureSensors_t sensorType, unsigned int *temp)
{
#		if USE_NVML_DEVICEGETTEMPERATUREV
	nvmlTemperature_t tmp;
	tmp.sensorType = sensorType;
	tmp.version = nvmlTemperature_v1;
	const nvmlReturn_t ret = nvmlDeviceGetTemperatureV(device, &tmp);
	*temp = (unsigned int)tmp.temperature;
	return ret;
#		else
	return nvmlDeviceGetTemperature(device, sensorType, temp);
#		endif
}

/**
 * @brief nv_device: allocated array of NVML device handles.
 *
 * @note Owned by this translation unit; allocated in nv_init and freed in
 *   nv_cleanup. Tests inspect it through the generated harness overlay.
 * @anchor spec_nv_device
 */
static nvmlDevice_t *nv_device;

/**
 * @brief nv_device_count: number of handles reported by NVML.
 *
 * @note Set by nv_init; bounds the nv_device array and nv_temp_gpu_get_max loop.
 * @anchor spec_nv_device_count
 */

static unsigned int nv_device_count;

/**
 * @brief nv_inited: whether nvmlInit succeeded and shutdown is required.
 *
 * @note Guards nvmlShutdown in nv_cleanup; reset by tests between cases.
 * @anchor spec_nv_inited
 */
static int nv_inited;

/**
 * @brief nv_ret: most recent NVML return code.
 *
 * @note Shared by nv_init and nv_temp_gpu_get_max; used by NV_DIE_GRACEFUL.
 * @anchor spec_nv_ret
 */
static nvmlReturn_t nv_ret;

/**
 * @brief nv_cleanup: shut down NVML and release the device handle array.
 *
 * @pre Global NVML state is either initialized or safely zero-initialized.
 * @return void No value is returned.
 * @post nvmlShutdown was called iff nv_inited; nv_device is freed.
 * @note Safe to call more than once only after resetting nv_inited; does not
 *   clear the globals itself.
 * @anchor spec_nv_cleanup
 */
static void
nv_cleanup()
{
	if (nv_inited)
		nvmlShutdown();
	free(nv_device);
}

/**
 * @brief nv_init: initialize NVML and allocate all GPU device handles.
 *
 * @pre The NVML library is available; no handle array is live.
 * @return void No value is returned on success.
 * @post nv_inited=1, nv_device_count and nv_device are populated; fatal
 *   errors terminate via NV_DIE_GRACEFUL.
 * @note Performs NVML init/count/handle calls and one calloc; tests use a
 *   fake NVML shim and may inject a calloc failure.
 * @anchor spec_nv_init
 */
static void
nv_init()
{
	nv_ret = nvmlInit();
	if (unlikely(nv_ret != NVML_SUCCESS))
		NV_DIE_GRACEFUL(nv_ret);
	nv_inited = 1;
	nv_ret = nvmlDeviceGetCount(&nv_device_count);
	if (unlikely(nv_ret != NVML_SUCCESS))
		NV_DIE_GRACEFUL(nv_ret);
	nv_device = (nvmlDevice_t *)calloc(nv_device_count, sizeof(nvmlDevice_t));
	if (unlikely(nv_device == NULL))
		NV_DIE_GRACEFUL(nv_ret);
	for (unsigned int i = 0; i < nv_device_count; ++i) {
		nv_ret = nvmlDeviceGetHandleByIndex(i, nv_device + i);
		if (unlikely(nv_ret != NVML_SUCCESS))
			NV_DIE_GRACEFUL(nv_ret);
	}
}

/**
 * @brief nv_temp_gpu_get_max: return the highest GPU temperature from NVML.
 *
 * @pre nv_init completed and nv_device/nv_device_count are valid.
 * @return unsigned int Maximum GPU temperature in degrees C; 0 with no devices.
 * @post nv_ret holds the last NVML status; fatal errors terminate via
 *   NV_DIE_GRACEFUL.
 * @note Reads NVML through nv_nvmlDeviceGetTemperature for each device.
 * @anchor spec_nv_temp_gpu_get_max
 */
static unsigned int
nv_temp_gpu_get_max()
{
	unsigned int max = 0;
	unsigned int temp;
	for (unsigned int i = 0; i < nv_device_count; ++i) {
		nv_ret = nv_nvmlDeviceGetTemperature(nv_device[i], NVML_TEMPERATURE_GPU, &temp);
		if (unlikely(nv_ret != NVML_SUCCESS))
			NV_DIE_GRACEFUL(nv_ret);
		DBG(fprintf(stderr, "%s:%d:%s: getting temperature: %d from GPU%d.\n", __FILE__, __LINE__, ASSERT_FUNC, temp, i));
		if (temp > max)
			max = temp;
	}
	return max;
}

#	endif

#endif /* GPU_NVIDIA_H */

/* SPDX-License-Identifier: MIT */
/* Test-only NVML shim: no CUDA runtime or GPU is required. */
#ifndef FAKE_NVML_H
#define FAKE_NVML_H 1

#include <stddef.h>
#include <string.h>

typedef int nvmlReturn_t;
typedef unsigned int nvmlDevice_t;
typedef int nvmlTemperatureSensors_t;

#define NVML_SUCCESS 0
#define NVML_ERROR_FAKE 1
#define NVML_ERROR_FAKE_COUNT 2
#define NVML_ERROR_FAKE_HANDLE 3
#define NVML_ERROR_FAKE_TEMP 4
#define NVML_TEMPERATURE_GPU 0

typedef unsigned int nvmlTemperature_version_t;
#define nvmlTemperature_v1 1

typedef struct {
	nvmlTemperature_version_t version;
	nvmlTemperatureSensors_t sensorType;
	unsigned int temperature;
} nvmlTemperature_t;

struct fake_nvml_state {
	int init_calls;
	int shutdown_calls;
	int count_calls;
	int handle_calls;
	int temp_v_calls;
	int temp_legacy_calls;
	nvmlReturn_t init_ret;
	nvmlReturn_t count_ret;
	nvmlReturn_t handle_ret;
	nvmlReturn_t temp_ret;
	unsigned int count;
	unsigned int temps[4];
	nvmlTemperatureSensors_t last_sensor;
	nvmlTemperature_version_t last_version;
};

static struct fake_nvml_state fake_nvml;

static void
fake_nvml_reset(void)
{
	memset(&fake_nvml, 0, sizeof(fake_nvml));
	fake_nvml.temps[0] = 45;
	fake_nvml.temps[1] = 72;
	fake_nvml.count = 2;
}

static const char *
nvmlErrorString(nvmlReturn_t ret)
{
	return ret == NVML_SUCCESS ? "fake ok" : "fake nvml error";
}

static nvmlReturn_t
nvmlInit(void)
{
	++fake_nvml.init_calls;
	return fake_nvml.init_ret;
}

static nvmlReturn_t
nvmlShutdown(void)
{
	++fake_nvml.shutdown_calls;
	return NVML_SUCCESS;
}

static nvmlReturn_t
nvmlDeviceGetCount(unsigned int *count)
{
	++fake_nvml.count_calls;
	if (fake_nvml.count_ret != NVML_SUCCESS)
		return fake_nvml.count_ret;
	*count = fake_nvml.count;
	return NVML_SUCCESS;
}

static nvmlReturn_t
nvmlDeviceGetHandleByIndex(unsigned int index, nvmlDevice_t *device)
{
	++fake_nvml.handle_calls;
	if (fake_nvml.handle_ret != NVML_SUCCESS)
		return fake_nvml.handle_ret;
	*device = 100 + index;
	return NVML_SUCCESS;
}

static nvmlReturn_t
nvmlDeviceGetTemperatureV(nvmlDevice_t device, nvmlTemperature_t *temperature)
{
	++fake_nvml.temp_v_calls;
	fake_nvml.last_sensor = temperature->sensorType;
	fake_nvml.last_version = temperature->version;
	if (fake_nvml.temp_ret != NVML_SUCCESS)
		return fake_nvml.temp_ret;
	unsigned int index = device >= 100 && device < 104 ? device - 100 : 0;
	temperature->temperature = fake_nvml.temps[index];
	return NVML_SUCCESS;
}

static nvmlReturn_t
nvmlDeviceGetTemperature(nvmlDevice_t device, nvmlTemperatureSensors_t sensor, unsigned int *temp)
{
	++fake_nvml.temp_legacy_calls;
	fake_nvml.last_sensor = sensor;
	if (fake_nvml.temp_ret != NVML_SUCCESS)
		return fake_nvml.temp_ret;
	unsigned int index = device >= 100 && device < 104 ? device - 100 : 0;
	*temp = fake_nvml.temps[index];
	return NVML_SUCCESS;
}

#endif /* FAKE_NVML_H */

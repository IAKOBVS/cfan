# binaryfs shared-memory IPC header (lib/binaryfs submodule)
CPPFLAGS += -Ilib/binaryfs

# NVML (uncomment to disable)
LIB_CUDA = /opt/cuda/lib64
# LDFLAGS_CUDA = -L$(LIB_CUDA) -lnvidia-ml
# REQ_CUDA = gpu-nvidia.h

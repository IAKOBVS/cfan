.POSIX:

include config.mk

LDFLAGS += $(LDFLAGS_CUDA)
REQ += $(REQ_CUDA)

REQ += config.h cpu.generated.h table-fans.generated.h table-temp.h path.h step.h temp.h util.h

CFLAGS_DEBUG = -DDEBUG=1 -DEXIT_SLOW=1
CFLAGS = -g -O2 -march=native -flto -fanalyzer -Wno-unknown-warning-option -Warray-bounds -Wnull-dereference -Wformat -Wunused -Wwrite-strings
PROG = cfan
PREFIX = /usr/local
CC = cc

all: $(PROG) cfan-print

cfan-print: cfan-print.c $(REQ) $(PROG)
	$(CC) -o $@ cfan-print.c $(CFLAGS) $(CPPFLAGS) $(LDFLAGS)

cfan: $(PROG).c $(REQ)
	$(CC) -o $@ $(PROG).c $(CFLAGS) $(CPPFLAGS) $(LDFLAGS)

$(PROG)-debug: $(PROG).c $(REQ)
	$(CC) -o $@ $(PROG).c $(CFLAGS_DEBUG) $(CFLAGS) -g $(CPPFLAGS) $(LDFLAGS)

debug: $(PROG)-debug

config.mk:
	cp config.def.mk $@

config.h:
	cp config.def.h $@

table-temp.h:
	cp table-temp.def.h $@

TEST_NVML_LEGACY ?= 0
ifeq ($(TEST_NVML_LEGACY),1)
TEST_OVERLAY = /tmp/opencode/cfan-test-overlay-legacy
else
TEST_OVERLAY = /tmp/opencode/cfan-test-overlay
endif
TEST_SRC = cfan.c cfan-print.c curve.c test.c config.h macros.h util.h step.h temp.h path.h cfan.h gpu-nvidia.h table-temp.h table-temp.def.h cpu.generated.h table-fans.generated.h tests/fake_nvml.h
TEST_WRAP = -Wl,--wrap=access,--wrap=glob,--wrap=signal,--wrap=open,--wrap=read,--wrap=pread,--wrap=write,--wrap=pwrite,--wrap=nanosleep,--wrap=calloc

test: $(TEST_SRC)
	mkdir -p $(TEST_OVERLAY)
	cp $(filter-out tests/fake_nvml.h,$(TEST_SRC)) $(TEST_OVERLAY)/
	cp tests/fake_nvml.h $(TEST_OVERLAY)/
	sed 's|define NVML_HEADER .*|define NVML_HEADER "fake_nvml.h"|' gpu-nvidia.h > $(TEST_OVERLAY)/gpu-nvidia.h
ifeq ($(TEST_NVML_LEGACY),1)
	sed -i 's|define USE_NVML_DEVICEGETTEMPERATUREV 1|define USE_NVML_DEVICEGETTEMPERATUREV 0|' $(TEST_OVERLAY)/gpu-nvidia.h
endif
	sed 's|define CFAN_PATH .*|define CFAN_PATH "/tmp/opencode/cfan-test-runtime"|; s|define CFAN_PRINT_TEMP_CPU .*|define CFAN_PRINT_TEMP_CPU 1|' config.h > $(TEST_OVERLAY)/config.h
	sed 's|/\* nv_temp_gpu_get_max, \*/|nv_temp_gpu_get_max,|; s|/\* nv_init, \*/|nv_init,|; s|static const fn_temp c_table_fn_temps\[\]|static fn_temp c_table_fn_temps[]|' table-temp.h > $(TEST_OVERLAY)/table-temp.h
	$(CC) -o $@ $(TEST_OVERLAY)/test.c $(CFLAGS) $(CPPFLAGS) $(TEST_WRAP)

check: test
	./test

check-legacy-nvml:
	$(MAKE) TEST_NVML_LEGACY=1 check

.PHONY: all debug test check check-legacy-nvml clean config enable-cuda disable-cuda install uninstall

clean:
	rm -f $(PROG) cfan-print test

install: $(PROG) cfan-set-pwm cfan-print
	chmod 755 $^
	mkdir -p $(DESTDIR)$(PREFIX)/bin
	command -v rsync >/dev/null && rsync -a -r -c $^ $(DESTDIR)$(PREFIX)/bin || cp -f $^ $(DESTDIR)$(PREFIX)/bin

cpu.generated.h:
	./getcpufile > $@

table-fans.generated.h:
	./getpwmfiles > $@

config:
	@echo 'Automated configuration:'
	@echo 'Usage: make [OPTION]...'
	@echo ''
	@echo 'enable-cuda'
	@echo ''
	@echo 'For example, to enable CUDA, run:'
	@echo 'make enable-cuda'

# Comment out parts of the config.h and the config.mk
enable-cuda: $(config) config.mk
	@mv config.h config.h.bak
	@ # Uncomment out USE_CUDA line
	@sed 's/^.*\(#.*define USE_CUDA 1\).*/\1/' config.h.bak > config.h
	@rm config.h.bak
	@cp config.mk config.mk.bak
	@ # Uncomment out LDFLAGS_CUDA line
	@sed 's/^#.*\(LDFLAGS_CUDA.*\)/\1/; s/^#.*\(REQ_CUDA.*\)/\1/' config.mk.bak > config.mk
	@rm config.mk.bak

disable-cuda: $(config) config.mk
	@mv config.h config.h.bak
	@ # Uncomment out USE_CUDA line
	@sed 's/^\(#.*define.*USE_CUDA.*1\).*/\/\* \1 \*\//' config.h.bak > config.h
	@rm config.h.bak
	@cp config.mk config.mk.bak
	@ # Uncomment out LDFLAGS_CUDA line
	@sed 's/^\(LDFLAGS_CUDA.*\)/# \1/; s/^\(REQ_CUDA.*\)/# \1/' config.mk.bak > config.mk
	@rm config.mk.bak

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(PROG)

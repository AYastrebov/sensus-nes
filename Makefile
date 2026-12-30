# The build is the kit's: kit/app.mk has the targets (make, make test, make run, make dist). Here is only what the emulator adds.
# make test ONLY="page a9"   only these two
# make KIT=../sensus-kit     with a kit that is being changed, instead of the pinned one
KIT  ?= kit
CORE := third_party/quicknes
# host/libc.c has memcpy and memset
CRT  := start
OWN_CFLAGS := -Ilibc -I$(CORE) -I$(CORE)/include
OWN_OBJ := $(patsubst $(CORE)/%.c,build/core/%.o,$(sort $(wildcard $(CORE)/*.c)))
include $(KIT)/app.mk
build/core/%.o: $(CORE)/%.c $(wildcard $(CORE)/*.h libc/*.h) Makefile $(KIT)/app.mk $(KIT)/tools/ihu-cc.py | build
	@mkdir -p build/core
	$(CC) $(IHU_CFLAGS) -w -Ilibc -I$(CORE) -I$(CORE)/include -c $< -o $@

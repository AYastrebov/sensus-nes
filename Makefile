# make          the package folder, build/pkg
# make test     the program in the simulator and the QML in the PC's Qt, pictures in build/test
# make test ONLY=page   one part
# make dist     dist/: the package as a zip
ROOT    := ../..
IHU_SDK := $(ROOT)/OpenIHU/sdk
SHARED  := ../slint-showcase/host
CORE    := $(ROOT)/third_party/quicknes
APP     := build/unused
EXE     := build/nes.exe
QT      := build/lib
PKG     := build/pkg
VERSION := $(shell sed -n 's/^VersionName *= *\([^ ;]*\).*/\1/p' app.conf)
include $(IHU_SDK)/sdk.mk
.DEFAULT_GOAL := pkg
# a program that fails a check must not lie there as if it were good
.DELETE_ON_ERROR:
# for the Cortex-A9 of the IHU 3.0 as well, see ../slint-showcase/Makefile
IHU_CFLAGS := $(subst cortex-a15,cortex-a9,$(subst vfpv4-d16,vfpv3-d16,$(IHU_CFLAGS)))
OBJ     := $(addprefix build/,host.o game.o sound.o screen.o car.o libc.o log.o crash.o rt64.o start.o ihulib.o entry.o) \
           $(patsubst $(CORE)/%.c,build/core/%.o,$(sort $(wildcard $(CORE)/*.c)))

pkg: $(EXE) $(wildcard qml/* icons/*.png) app.conf LICENSE THIRD-PARTY.md
	rm -rf $(PKG) && mkdir -p $(PKG)
	cp -r qml $(PKG)/
	cp $(EXE) icons/*.png LICENSE THIRD-PARTY.md $(PKG)/
	python3 $(ROOT)/tools/ihu-manifest.py app.conf $(PKG)
build/host.o: host/host.cpp host/app.h $(SHARED)/qt51.h $(SHARED)/guard.h $(SHARED)/log.h app.conf Makefile | build
	clang++ $(IHU_CFLAGS) -DVERSION='L"$(VERSION)"' -I$(SHARED) -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -c $< -o $@
build/%.o: host/%.c host/app.h $(wildcard libc/*.h) Makefile | build
	$(CC) $(IHU_CFLAGS) -Ilibc -I$(SHARED) -I$(CORE) -I$(CORE)/include -c $< -o $@
build/core/%.o: $(CORE)/%.c $(wildcard $(CORE)/*.h libc/*.h) Makefile | build
	$(CC) $(IHU_CFLAGS) -w -Ilibc -I$(CORE) -I$(CORE)/include -c $< -o $@
build/%.o: $(SHARED)/%.c $(SHARED)/log.h Makefile | build
	$(CC) $(IHU_CFLAGS) -c $< -o $@
build/%.o: $(IHU_SDK)/crt/%.c Makefile | build
	$(CC) $(IHU_CFLAGS) -c $< -o $@
build/entry.o: $(IHU_SDK)/crt/entry.s | build
	$(CC) --target=thumbv7-pc-windows-msvc -c $< -o $@
build: ; mkdir -p build/core
$(QT)/libihu_qt.a: $(SHARED)/qt.imports | build
	python3 $(IHU_SDK)/tools/ihu-cxximports.py $< --lib $(QT) --tmp build/imports
$(EXE): $(OBJ) $(QT)/libihu_qt.a
	$(LD) /machine:arm /filealign:0x1000 /subsystem:windows /entry:ihu_arm_entry /nodefaultlib /base:0x10000 /Brepro /map:build/nes.map \
	  /merge:.rdata=.data /out:$@ $(OBJ) $(QT)/libihu_qt.a $(QT)/Qt5Core.lib $(QT)/Qt5Gui.lib $(QT)/Qt5Quick.lib \
	  $(IHU_SDK)/lib/libihu_coredll.a $(IHU_SDK)/lib/coredll.lib
	python3 $(IHU_SDK)/tools/ihu-cefix.py $@
	python3 $(IHU_SDK)/tools/ihu-check.py $@
	python3 $(ROOT)/tools/ihu-a9-check.py $@
test: pkg
	uv run --no-project --python 3.13 --with PySide6-Essentials tests/run.py $(PKG) build/test $(ONLY)
dist: pkg
	mkdir -p dist && rm -f dist/nes-$(VERSION).zip
	cd $(PKG) && zip -qrX $(CURDIR)/dist/nes-$(VERSION).zip . && ls -l $(CURDIR)/dist
.PHONY: pkg test dist

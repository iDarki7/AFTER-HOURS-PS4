# Invariant globalization: PkgTool.Core is a .NET tool and GitHub Actions
# runners may lack a compatible ICU package; this avoids the crash in sfo_new.
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT := 1

# AFTER HOURS - OpenOrbis PS4 build
TITLE       := AFTER HOURS - PS4 Prototype 0.1
VERSION     := 01.00
TITLE_ID    := AFTR00001
CONTENT_ID  := IV0000-AFTR00001_00-AFTERHOURS000001

# OpenOrbis PS4 libraries. SDL2 must come from the OpenOrbis toolchain,
# never from Ubuntu's libsdl2-dev package.
LIBS        := -lc -lkernel -lc++ -lSceUserService -lSceVideoOut -lSceAudioOut -lScePad -lSceSysmodule -lSceFreeType -lSDL2 -lSDL2_image

TOOLCHAIN   := $(OO_PS4_TOOLCHAIN)
PROJECT     := after_hours
BUILD       := build

# Runtime modules that must be packaged inside sce_module/
SCE_MODULES := sce_module/libc.prx sce_module/libSceFios2.prx

# Accept either main.cpp at repository root or source/*.cpp.
SRC_CPP     := $(wildcard *.cpp) $(wildcard source/*.cpp)
SRC_C       := $(wildcard *.c) $(wildcard source/*.c)
OBJS        := $(patsubst %.cpp,$(BUILD)/%.o,$(SRC_CPP)) $(patsubst %.c,$(BUILD)/%.o,$(SRC_C))

CFLAGS      := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -c -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include -isystem $(TOOLCHAIN)/include/SDL2
CXXFLAGS    := $(CFLAGS) -isystem $(TOOLCHAIN)/include/c++/v1
LDFLAGS     := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr -L$(TOOLCHAIN)/lib $(LIBS) $(TOOLCHAIN)/lib/crt1.o

UNAME_S     := $(shell uname -s)
ifeq ($(UNAME_S),Linux)
  CC  := clang
  CXX := clang++
  LD  := ld.lld
  CDIR := linux
else ifeq ($(UNAME_S),Darwin)
  CC  := /usr/local/opt/llvm/bin/clang
  CXX := /usr/local/opt/llvm/bin/clang++
  LD  := /usr/local/opt/llvm/bin/ld.lld
  CDIR := macos
else
  $(error Unsupported host OS: $(UNAME_S))
endif

.PHONY: all clean verify
all: $(CONTENT_ID).pkg

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: %.cpp | $(BUILD)
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $<

$(BUILD)/%.o: %.c | $(BUILD)
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $<

$(BUILD)/$(PROJECT).elf: $(OBJS)
	$(LD) $(OBJS) -o $@ $(LDFLAGS)

# create-fself converts the Orbis ELF to a PS4-compatible fake SELF eboot.bin.
eboot.bin: $(BUILD)/$(PROJECT).elf
	$(TOOLCHAIN)/bin/$(CDIR)/create-fself -in=$< -out=$(BUILD)/$(PROJECT).oelf --eboot "$@" --paid 0x3800000000000011

sce_sys/param.sfo: Makefile
	mkdir -p sce_sys
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_new $@
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gd'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

# Copy the runtime modules from the OpenOrbis toolchain into the package.
sce_module/%.prx:
	mkdir -p sce_module
	cp "$$(find $(TOOLCHAIN) -name $(notdir $@) | head -n1)" $@
	test -s $@

# right.sprx is supplied by the OpenOrbis sample/template. It must exist in sce_sys/about.
pkg.gp4: eboot.bin sce_sys/param.sfo sce_sys/icon0.png sce_sys/about/right.sprx $(SCE_MODULES)
	$(TOOLCHAIN)/bin/$(CDIR)/create-gp4 -out $@ --content-id=$(CONTENT_ID) --files "$^" $(wildcard assets/**/*)

$(CONTENT_ID).pkg: pkg.gp4
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core pkg_build $< .

verify: eboot.bin
	file eboot.bin
	$(TOOLCHAIN)/bin/$(CDIR)/readoelf eboot.bin || true

clean:
	rm -rf $(BUILD) eboot.bin pkg.gp4 $(CONTENT_ID).pkg sce_sys/param.sfo

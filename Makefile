# NEBULA HUB — PS4 build and package
.RECIPEPREFIX := >

TARGET      := x86_64-pc-freebsd12-elf
OO          := $(OO_PS4_TOOLCHAIN)
BINDIR      := $(OO)/bin/linux
CREATE_FSELF ?= $(BINDIR)/create-fself
CREATE_GP4   ?= $(BINDIR)/create-gp4
PKGTOOL      := $(BINDIR)/PkgTool.Core

TITLE       := NEBULA HUB
VERSION     := 01.00
TITLE_ID    := NEBU00001
CONTENT_ID  := IV0000-NEBU00001_00-NEBULAHUB0000001

STUBS       := stubs

CXX         := clang++
LD          := clang++

CXXFLAGS := \
    -Iinclude \
    --target=$(TARGET) \
    -fPIC \
    -fno-exceptions \
    -fno-asynchronous-unwind-tables \
    -fno-unwind-tables \
    -fno-rtti \
    -std=c++17 \
    -O2 \
    -D__ORBIS__ \
    -D_DEFAULT_SOURCE \
    -D_BSD_SOURCE \
    -D_POSIX_C_SOURCE=200809L \
    -isysroot $(OO) \
    -isystem $(OO)/include/c++/v1 \
    -isystem $(OO)/include \
    -Isrc \
    -rtlib=compiler-rt \
    --unwindlib=libunwind

LDFLAGS := \
    --target=$(TARGET) \
    -fuse-ld=lld \
    -isysroot $(OO) \
    -B$(STUBS) \
    -L$(STUBS) \
    --unwindlib=libunwind \
    -Wl,--eh-frame-hdr \
    -Wl,-pie \
    -Wl,-z,max-page-size=0x4000 \
    -Wl,-z,relro \
    -Wl,--script=$(OO)/link.x \
    -L$(OO)/lib

LIBS := \
    -lSDL2 \
    -lSDL2_image \
    -lfreetype \
    -lScePad \
    -lSceUserService \
    -lSceSystemService \
    -lSceVideoOut \
    -lpthread \
    -lkernel \
    -lc \
    -lc++

SRCS := \
    src/main.cpp \
    src/db/database.cpp \
    src/net/fetcher.cpp \
    src/input/controller.cpp \
    src/install/installer.cpp \
    src/ui/renderer.cpp \
    src/ui/screens.cpp \
    src/stubs/audio_stub.cpp

OBJS := $(SRCS:.cpp=.o)

.PHONY: all clean stubs pkg validate
.DELETE_ON_ERROR:

all: pkg

stubs:
>mkdir -p $(STUBS)
>cp $(OO)/lib/crt1.o $(STUBS)/crt1.o
>cp $(OO)/lib/crti.o $(STUBS)/crti.o
>cp $(OO)/lib/crtn.o $(STUBS)/crtn.o
>echo "" | $(CXX) --target=$(TARGET) -isysroot $(OO) -x c++ -c -o $(STUBS)/crtbegin.o -
>echo "" | $(CXX) --target=$(TARGET) -isysroot $(OO) -x c++ -c -o $(STUBS)/crtend.o -
>ar rc $(STUBS)/libgcc.a
>ar rc $(STUBS)/libgcc_s.a

%.o: %.cpp
>$(CXX) $(CXXFLAGS) -c $< -o $@

eboot.elf: stubs $(OBJS)
>$(LD) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

eboot.bin: eboot.elf
>$(CREATE_FSELF) -in=eboot.elf -out=eboot.oelf --eboot eboot.bin --paid 0x3800000000000011

sce_sys/param.sfo:
>mkdir -p sce_sys
>$(PKGTOOL) sfo_new $@
>$(PKGTOOL) sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
>$(PKGTOOL) sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
>$(PKGTOOL) sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
>$(PKGTOOL) sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value gd
>$(PKGTOOL) sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
>$(PKGTOOL) sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
>$(PKGTOOL) sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
>$(PKGTOOL) sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
>$(PKGTOOL) sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
>$(PKGTOOL) sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

pkg.gp4: eboot.bin sce_sys/param.sfo sce_sys/icon0.png manifest/manifest.json assets/fonts/NotoSans-Regular.ttf assets/fonts/NotoSans-Bold.ttf
>$(CREATE_GP4) -out=$@ -content-id=$(CONTENT_ID) --files "eboot.bin sce_sys/param.sfo sce_sys/icon0.png manifest/manifest.json assets/fonts/NotoSans-Regular.ttf assets/fonts/NotoSans-Bold.ttf"

pkg: pkg.gp4
>$(PKGTOOL) pkg_build $< .

validate: pkg
>$(PKGTOOL) pkg_validate --verbose $(CONTENT_ID).pkg
>$(PKGTOOL) pkg_listentries $(CONTENT_ID).pkg

clean:
>rm -rf $(OBJS) eboot.elf eboot.bin eboot.oelf pkg.gp4 $(CONTENT_ID).pkg $(STUBS) sce_sys/param.sfo

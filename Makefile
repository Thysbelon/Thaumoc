CC := gcc
CPPC := g++
MAKE := make

GB_DMG ?= 1
YM2151 ?= 1

# Do `make GB_DMG=0 YM2151=0` to build without chip modules.

CPP_SOURCES := $(shell find src/ -maxdepth 1 -name "*.cpp") # only mandatory code by default.
C_SOURCES := $(shell find src/ -maxdepth 1 -name "*.c")
LIBSAMPLERATE_SOURCES := $(shell find submodules/libsamplerate/ -name "*.c") $(shell find submodules/libsamplerate/ -name "*.cpp")
I_FLAGS := -I. -I./src/
MACROS := 

GB_DMG_CPP_SOURCES := $(shell find src/GB_DMG/ -name "*.cpp")
GB_DMG_C_SOURCES := $(shell find src/GB_DMG/ -name "*.c")

YM2151_CPP_SOURCES := $(shell find src/YM2151/ -name "*.cpp") submodules/ymfm/src/ymfm_opm.cpp
YM2151_C_SOURCES := $(shell find src/YM2151/ -name "*.c") submodules/Nuked-OPM/opm.c

ifeq ($(GB_DMG),1)
	CPP_SOURCES += $(GB_DMG_CPP_SOURCES)
	C_SOURCES += $(GB_DMG_C_SOURCES)
	I_FLAGS += -I./src/GB_DMG/furnace-tracker-sameboy-core/
	MACROS += -DUSE_GB_DMG
endif

ifeq ($(YM2151),1)
	CPP_SOURCES += $(YM2151_CPP_SOURCES)
	C_SOURCES += $(YM2151_C_SOURCES)
	I_FLAGS += -I./submodules/ymfm/src
	MACROS += -DUSE_YM2151
endif

C_OBJ := $(C_SOURCES:.c=.o)

all: Thaumoc.clap

Thaumoc.clap: $(CPP_SOURCES) $(C_OBJ) submodules/libsamplerate/build/src/libsamplerate.a
	$(CPPC) $(I_FLAGS) $(MACROS) -shared -fPIC -g -Wall -Wextra -Wno-unused-parameter -o $@ $^

$(C_OBJ): %.o: %.c
	$(CC) -c $^ -o $@ 

submodules/libsamplerate/build/src/libsamplerate.a: $(LIBSAMPLERATE_SOURCES)
	cmake -S submodules/libsamplerate -B submodules/libsamplerate/build -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DLIBSAMPLERATE_EXAMPLES=OFF -DLIBSAMPLERATE_INSTALL=OFF -DBUILD_TESTING=OFF
	$(MAKE) --directory=submodules/libsamplerate/build -j 4

clean:
	-rm -f -r *.o
	-rm -f Thaumoc.clap
	-rm -f -r submodules/libsamplerate/build
	-rm -f $(C_OBJ)
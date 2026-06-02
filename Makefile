CC := gcc
CPPC := g++

GB_DMG ?= 1
YM2151 ?= 1

# Do `make GB_DMG=0 YM2151=0` to build without chip modules.

CPP_SOURCES := $(shell find src/ -maxdepth 1 -name "*.cpp") # only mandatory code by default. TODO: add libsamplerate as mandatory code.
C_SOURCES := $(shell find src/ -maxdepth 1 -name "*.c")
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

Thaumoc.clap: $(CPP_SOURCES) $(C_OBJ)
	$(CPPC) $(I_FLAGS) $(MACROS) -shared -fPIC -g -Wall -Wextra -Wno-unused-parameter -o $@ $^

$(C_OBJ): %.o: %.c
	$(CC) -c $^ -o $@ 

#$(CPP_SOURCES):
#	echo "blank"

clean:
	rm -f -r *.o
	rm -f Thaumoc.clap
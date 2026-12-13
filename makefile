DEFAULT_NETWORK = Prelude_09.nnue

# Detect Operating System
ifeq ($(OS),Windows_NT)
    # Windows settings
    RM := del /F /Q
    EXE_EXT := .exe
else
    # Unix/Linux settings
    RM := rm -f
    EXE_EXT :=
endif

# Short commit id of HEAD (thanks to Weiss for this!)
GIT_HEAD_COMMIT_ID_RAW := $(shell git rev-parse --short HEAD)
ifneq ($(GIT_HEAD_COMMIT_ID_RAW),)
GIT_HEAD_COMMIT_ID_DEF := -DGIT_HEAD_COMMIT_ID=\""$(GIT_HEAD_COMMIT_ID_RAW)"\"
else
GIT_HEAD_COMMIT_ID_DEF :=
endif

# Compiler and flags
CXX      := clang++
CXXFLAGS := -O3 -fno-finite-math-only -funroll-loops -flto -std=c++23 -DNDEBUG

ifeq ($(OS),Windows_NT)
  ARCH := $(PROCESSOR_ARCHITECTURE)
else
  ARCH := $(shell uname -m)
endif

IS_ARM := $(filter ARM arm64 aarch64 arm%,$(ARCH))

ifeq ($(IS_ARM),)
  LINKFLAGS := -fuse-ld=lld -pthread
  ARCHFLAGS := -march=native
else
  LINKFLAGS :=
  ARCHFLAGS := -mcpu=native
endif

# Default target executable name and evaluation file path
EXE      ?= Prelude$(EXE_EXT)
EVALFILE ?= $(DEFAULT_NETWORK)

# Source and object files
SRCS     := $(wildcard ./src/*.cpp)
SRCS     += $(wildcard ./external/singularity/src/*.cpp)
SRCS     += ./external/fmt/format.cpp
SRCS     += ./external/Pyrrhic/tbprobe.cpp
OBJS     := $(SRCS:.cpp=.o)
DEPS     := $(OBJS:.o=.d)

# Default target
.DEFAULT_GOAL := all
.PHONY: all build download

all: download
	$(MAKE) build

build: $(EXE)

# Build the objects
%.o: %.cpp $(EVALFILE)
	$(CXX) $(CXXFLAGS) $(ARCHFLAGS) $(GIT_HEAD_COMMIT_ID_DEF) -DEVALFILE="\"$(EVALFILE)\"" -c $< -o $@

override CXXFLAGS += -MMD -MP
-include $(DEPS)

# Link the executable
$(EXE): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) $(LINKFLAGS) -o $@

# Net repo URL
NET_BASE_URL := https://git.nocturn9x.space/Quinniboi10/Prelude-Nets/raw/branch/main

# Files for make clean
CLEAN_STUFF := $(EXE) Prelude.exp Prelude.lib Prelude.pdb $(OBJS) $(DEPS)
ifeq ($(OS),Windows_NT)
    CLEAN_STUFF := $(subst /,\\,$(CLEAN_STUFF))
endif

# Little trick to make sure that if it cannot find the file, it fetches the submodule
external/singularity/src/assert.h:
	git submodule update --init --recursive

# Download if the net is not specified
ifeq ($(EVALFILE),$(DEFAULT_NETWORK))
download: $(DEFAULT_NETWORK) external/singularity/src/assert.h
	git submodule update --init --recursive
else
download: external/singularity/src/assert.h
	@echo "EVALFILE is set to '$(EVALFILE)', skipping download."
	git submodule update --init --recursive
endif

$(DEFAULT_NETWORK):
	curl -L -o $@ $(NET_BASE_URL)/$@

.PHONY: debug
debug:
	$(MAKE) all \
		CXXFLAGS="-march=native -std=c++23 -O3 -fsanitize=address,undefined -fno-finite-math-only -glldb -fno-omit-frame-pointer -D_GLIBCXX_DEBUG -D_GLIBCXX_DEBUG_PEDANTIC -Wall -Wextra" \
		LINKFLAGS="$(LINKFLAGS) -lstdc++exp"

.PHONY: profile
profile:
	$(MAKE) all \
		CXXFLAGS="-O3 -ggdb -fno-finite-math-only -funroll-loops -flto -std=c++23 -fno-omit-frame-pointer -DNDEBUG"

.PHONY: force
force: clean
	$(MAKE) all

# Clean up
.PHONY: clean
clean:
	$(RM) $(CLEAN_STUFF)
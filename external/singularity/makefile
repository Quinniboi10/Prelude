# Detect Operating System
ifeq ($(OS),Windows_NT)
# Windows settings
    RM := del /F /Q
    EXE_EXT := .exe
else
# Unix / Linux settings
    RM := rm -f
    EXE_EXT :=
endif

# Short commit id of HEAD(thanks to Weiss for this !)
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
EXE      ?= Singularity$(EXE_EXT)

# Source and object files
SRCS     := $(wildcard ./src/*.cpp)
OBJS     := $(SRCS:.cpp=.o)

# Default target
all: $(EXE)

# Build the objects
%.o: %.cpp
	$(CXX) $(CXXFLAGS) $(ARCHFLAGS) $(GIT_HEAD_COMMIT_ID_DEF) -DDEFINE_MAIN -c $< -o $@

CXXFLAGS += -MMD -MP
DEPS := $(OBJS:.o=.d)
-include $(DEPS)

# Link the executable
$(EXE): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) $(LINKFLAGS) -o $@

# Files for make clean
CLEAN_STUFF := $(EXE) Singularity.exp Singularity.lib Singularity.pdb $(OBJS) $(DEPS)
ifeq ($(OS),Windows_NT)
    CLEAN_STUFF := $(subst /,\\,$(CLEAN_STUFF))
endif


# Release (static) build
.PHONY: release
release: CXXFLAGS += -static
release: all

# Debug build
.PHONY: debug
debug: CXXFLAGS = -std=c++23 -O2 -fno-inline-functions -flto -ggdb -DDEBUG -fsanitize=address -fsanitize=undefined -fno-finite-math-only -fno-omit-frame-pointer -lstdc++exp -Wall -Wextra
debug: all

# Debug build
.PHONY: profile
profile: CXXFLAGS = -O3 -g -fno-finite-math-only -funroll-loops -flto -std=c++23 -fno-omit-frame-pointer -DNDEBUG
profile: all

# Debug build
.PHONY: tests
tests: CXXFLAGS = -O3 -g -fno-finite-math-only -funroll-loops -flto -std=c++23 -fno-omit-frame-pointer -DNDEBUG -DENABLE_TESTS
tests: all

# Force rebuild
.PHONY: force
force: clean
force: all

# Clean up
.PHONY: clean
clean:
	$(RM) $(CLEAN_STUFF)

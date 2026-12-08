# ------------------------------------------------------------------------------
# orsp: build, test and install
#
#   make                  optimised program: bin/orsp
#   make test             build and run the unit tests (bin/orsp-tests)
#   make MODE=debug       debug build (bin/orsp-debug, with libstdc++ assertions)
#   make MODE=sanitize    AddressSanitizer + UndefinedBehaviorSanitizer build
#   make NATIVE=1         also tune for this machine's CPU (-march=native)
#   make help             list every target and variable
#
# Requires GNU Make and a C++23 compiler: GCC >= 13 or Clang >= 18 (libstdc++ >= 13 or libc++ >= 18).
# ------------------------------------------------------------------------------

MODE   ?= release
NATIVE ?= 0
PREFIX ?= /usr/local
CXX    ?= g++

WARNINGS := -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wnon-virtual-dtor \
            -Wold-style-cast -Woverloaded-virtual -Wcast-align -Wformat=2

ifeq ($(MODE),release)
  MODE_FLAGS  := -O3 -DNDEBUG
  SUFFIX      :=
else ifeq ($(MODE),debug)
  MODE_FLAGS  := -O0 -g3 -D_GLIBCXX_ASSERTIONS
  SUFFIX      := -debug
else ifeq ($(MODE),sanitize)
  MODE_FLAGS  := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
                 -D_GLIBCXX_ASSERTIONS
  MODE_LDFLAGS := -fsanitize=address,undefined
  SUFFIX      := -sanitize
else
  $(error Unknown MODE '$(MODE)': use release, debug or sanitize)
endif
ifeq ($(NATIVE),1)
  MODE_FLAGS += -march=native
endif

# User CPPFLAGS / CXXFLAGS / LDFLAGS are appended, so they can add or override options.
ALL_CPPFLAGS := -Iinclude $(CPPFLAGS)
ALL_CXXFLAGS := -std=c++23 $(MODE_FLAGS) $(WARNINGS) -pthread $(CXXFLAGS)
ALL_LDFLAGS  := -pthread $(MODE_LDFLAGS) $(LDFLAGS)

BUILD_DIR := build/$(MODE)
BIN_DIR   := bin
PROGRAM   := $(BIN_DIR)/orsp$(SUFFIX)
TESTS     := $(BIN_DIR)/orsp-tests$(SUFFIX)

LIB_SOURCES  := $(filter-out src/app/Main.cpp,$(sort $(wildcard src/*/*.cpp)))
APP_SOURCES  := src/app/Main.cpp
TEST_SOURCES := $(sort $(wildcard tests/*.cpp))

LIB_OBJECTS  := $(LIB_SOURCES:%.cpp=$(BUILD_DIR)/%.o)
APP_OBJECTS  := $(APP_SOURCES:%.cpp=$(BUILD_DIR)/%.o)
TEST_OBJECTS := $(TEST_SOURCES:%.cpp=$(BUILD_DIR)/%.o)
DEPENDENCIES := $(LIB_OBJECTS:.o=.d) $(APP_OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d)

.PHONY: all test check clean distclean install uninstall format help
.DEFAULT_GOAL := all

all: $(PROGRAM)

# The compiler and flags of the last build are kept in $(FLAGS_FILE), which every object depends on.
# Make rewrites the file when it reads this Makefile, but only if they changed. So `make NATIVE=1` or
# `make CXX=clang++` after a plain `make` recompiles everything instead of reusing objects built with
# other flags.
FLAGS_FILE    := $(BUILD_DIR)/flags
BUILD_COMMAND := $(CXX) $(ALL_CPPFLAGS) $(ALL_CXXFLAGS) $(ALL_LDFLAGS)
ifneq ($(filter-out clean distclean help format uninstall,$(or $(MAKECMDGOALS),all)),)
  ifneq ($(strip $(shell cat $(FLAGS_FILE) 2>/dev/null)),$(strip $(BUILD_COMMAND)))
    $(shell mkdir -p $(BUILD_DIR) && echo '$(BUILD_COMMAND)' > $(FLAGS_FILE))
  endif
endif

$(FLAGS_FILE):
	@mkdir -p $(@D)
	@echo '$(BUILD_COMMAND)' > $@

$(PROGRAM): $(LIB_OBJECTS) $(APP_OBJECTS) $(FLAGS_FILE)
	@mkdir -p $(@D)
	$(CXX) $(ALL_CXXFLAGS) $(filter %.o,$^) $(ALL_LDFLAGS) -o $@

$(TESTS): $(LIB_OBJECTS) $(TEST_OBJECTS) $(FLAGS_FILE)
	@mkdir -p $(@D)
	$(CXX) $(ALL_CXXFLAGS) $(filter %.o,$^) $(ALL_LDFLAGS) -o $@

$(BUILD_DIR)/%.o: %.cpp $(FLAGS_FILE)
	@mkdir -p $(@D)
	$(CXX) $(ALL_CPPFLAGS) $(ALL_CXXFLAGS) -MMD -MP -c $< -o $@

## test: build the program and the unit tests, then run the tests (TEST=pattern runs a subset)
test: $(PROGRAM) $(TESTS)
	./$(TESTS) $(TEST)

check: test

## clean: remove the objects and binaries of the current MODE
clean:
	rm -rf $(BUILD_DIR) $(PROGRAM) $(TESTS)

## distclean: remove every build directory and binary
distclean:
	rm -rf build $(BIN_DIR)

## install: copy bin/orsp to $(PREFIX)/bin (use DESTDIR for staged installs)
install: $(PROGRAM)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(PROGRAM) $(DESTDIR)$(PREFIX)/bin/orsp

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/orsp

## format: apply .clang-format to all sources (needs clang-format)
format:
	clang-format -i $(wildcard include/*/*.h src/*/*.cpp tests/*.h tests/*.cpp)

help:
	@echo "Targets:"
	@echo "  all (default)  build $(BIN_DIR)/orsp"
	@echo "  test, check    build and run the unit tests (TEST=pattern selects tests)"
	@echo "  clean          remove objects and binaries of the current MODE"
	@echo "  distclean      remove build/ and $(BIN_DIR)/"
	@echo "  install        install orsp into PREFIX/bin (PREFIX=$(PREFIX))"
	@echo "  uninstall      remove PREFIX/bin/orsp"
	@echo "  format         run clang-format on all sources"
	@echo "Variables:"
	@echo "  MODE=release|debug|sanitize   build type (default release)"
	@echo "  NATIVE=1                      add -march=native"
	@echo "  CXX=clang++                   choose the compiler"
	@echo "  CXXFLAGS=... LDFLAGS=...      extra flags"

-include $(DEPENDENCIES)

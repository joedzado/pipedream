# Primary build uses FTLC (`revet build --ftlc` + standalone FTLC unit test).
# `make check` runs split-compile/link Clang strict warnings + ASan/UBSan tests.
FTLC ?= $(HOME)/.local/bin/ftlc
REVET_FTLC ?= $(HOME)/revet-ftlc/build/tools/revet
CXX_CHECK := $(shell command -v ccache >/dev/null 2>&1 && printf "ccache /usr/bin/clang++" || printf "/usr/bin/clang++")
STRICT_FLAGS := -std=c++23 -O1 -g -Wall -Wextra -Wpedantic -Wshadow -Wnull-dereference -Wnon-virtual-dtor -Woverloaded-virtual -Werror=return-type
SAN_FLAGS := -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all

all: ftlc

ftlc:
	$(REVET_FTLC) build --ftlc

build/ftlc/test_pipe_engine: src/pipe_engine.cpp tests/test_pipe_engine.cpp src/pipe_engine.hpp
	@mkdir -p build/ftlc
	$(FTLC) -std=c++23 -Os -Isrc src/pipe_engine.cpp tests/test_pipe_engine.cpp -o $@

test: build/ftlc/test_pipe_engine
	./build/ftlc/test_pipe_engine

build/san/%.o: src/%.cpp
	@mkdir -p build/san
	$(CXX_CHECK) $(STRICT_FLAGS) $(SAN_FLAGS) -Isrc -MMD -MP -c $< -o $@

build/san/test_pipe_engine.o: tests/test_pipe_engine.cpp
	@mkdir -p build/san
	$(CXX_CHECK) $(STRICT_FLAGS) $(SAN_FLAGS) -Isrc -MMD -MP -c $< -o $@

build/san/test_pipe_engine: build/san/pipe_engine.o build/san/test_pipe_engine.o
	/usr/bin/clang++ $(SAN_FLAGS) $^ -o $@

check: test build/san/test_pipe_engine
	./build/san/test_pipe_engine

clean:
	rm -rf build

-include build/san/*.d

.PHONY: all ftlc test check clean

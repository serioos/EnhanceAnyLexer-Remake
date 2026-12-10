CXX       ?= g++
MINGW_CXX ?= x86_64-w64-mingw32-g++
WINDRES   ?= x86_64-w64-mingw32-windres

CXXFLAGS  := -std=c++20 -O3 -Wall -Wextra -Wpedantic -Iinclude
DLL_FLAGS := -std=c++20 -O3 -flto -fno-rtti -Wall -Wextra -Wpedantic -DUNICODE -D_UNICODE -Iinclude
DLL_LD    := -shared -static-libgcc -static-libstdc++ -Wl,--gc-sections -s -luser32 -lkernel32

HEADERS   := $(wildcard include/*.hpp include/*.h)
CORE_SRCS := src/config.cpp src/fast_scanner.cpp src/plugin_engine.cpp src/scintilla_bridge.cpp
WIN_SRCS  := $(CORE_SRCS) src/notepadpp_bridge.cpp src/dll_main.cpp

.PHONY: all dll test bench clean

all: dll test

dll: prebuilt/x64/EnhanceAnyLexer.dll

prebuilt/x64/EnhanceAnyLexer.dll: $(WIN_SRCS) $(HEADERS) src/enhance_any_lexer.rc
	@mkdir -p build/win64 prebuilt/x64
	$(WINDRES) -Iinclude src/enhance_any_lexer.rc -O coff -o build/win64/version.res
	$(MINGW_CXX) $(DLL_FLAGS) $(WIN_SRCS) build/win64/version.res $(DLL_LD) -o $@

test: build/eal_tests
	./build/eal_tests

bench: build/eal_bench
	./build/eal_bench

build/eal_tests: $(CORE_SRCS) $(HEADERS) tests/test_suite.cpp tests/mock_editor.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/test_suite.cpp -o $@

build/eal_bench: $(CORE_SRCS) $(HEADERS) tests/benchmark.cpp tests/mock_editor.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/benchmark.cpp -o $@

clean:
	rm -rf build

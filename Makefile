#Plain flags are what we submit; strict adds -Werror so any warning breaks the build
cxx := g++
cxxflags := -std=c++17 -Wall -Wextra -pedantic -O2
ldflags :=

#On Windows we link statically: the exe runs outside MSYS2 and libstdc++ allocates through our tracker
ifeq ($(OS),Windows_NT)
ldflags += -static
endif

sources := $(wildcard src/*.cpp)
objects := $(patsubst src/%.cpp,build/%.o,$(sources))
libobjects := $(filter-out build/main.o,$(objects))

.PHONY: unit strict test clean submission

papertrail: $(objects)
	$(cxx) $(cxxflags) -o $@ $^ $(ldflags)

unit: unit_tests

unit_tests: build/UnitTests.o $(libobjects)
	$(cxx) $(cxxflags) -o $@ $^ $(ldflags)

build/%.o: src/%.cpp | build
	$(cxx) $(cxxflags) -MMD -MP -c -o $@ $<

build/UnitTests.o: tests/UnitTests.cpp | build
	$(cxx) $(cxxflags) -MMD -MP -c -o $@ $<

build:
	mkdir -p build

strict:
	$(MAKE) clean
	$(MAKE) papertrail unit cxxflags="$(cxxflags) -Werror"

test:
	sh tests/run_tests.sh

#Source, tests and report only: no executables, build files or fuzz files
submission:
	rm -rf submission
	mkdir -p submission/report submission/tests
	cp -r src Makefile submission/
	cp report/Report.md report/Report.pdf submission/report/
	cp -r tests/UnitTests.cpp tests/run_tests.sh tests/scripts tests/expected tests/keyboard submission/tests/

clean:
	rm -rf build tests/out papertrail papertrail.exe unit_tests unit_tests.exe

-include $(wildcard build/*.d)

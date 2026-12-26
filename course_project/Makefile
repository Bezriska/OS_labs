.PHONY: all configure demo benchmark test_allocator test sanitize analyze experiment clean
all: configure
	cmake --build build --parallel

configure:
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

demo benchmark test_allocator analyze experiment: configure
	cmake --build build --target $@

test: all
	ctest --test-dir build --output-on-failure

sanitize:
	cmake -S . -B build-san -DCMAKE_BUILD_TYPE=Debug -DENABLE_SANITIZERS=ON
	cmake --build build-san --parallel
	ctest --test-dir build-san --output-on-failure

clean:
	@if test -f build/CMakeCache.txt; then cmake --build build --target clean; fi
	@if test -f build-san/CMakeCache.txt; then cmake --build build-san --target clean; fi

BUILD_DIR ?= build/debug

.PHONY: all configure test clean

all: configure
	cmake --build $(BUILD_DIR) --target deuterium

configure:
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DBUILD_TESTING=ON

test: configure
	cmake --build $(BUILD_DIR) --target deuterium_tests
	ctest --test-dir $(BUILD_DIR) --output-on-failure

clean:
	cmake -E rm -rf build

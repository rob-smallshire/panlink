CC = cc
CFLAGS = -O2
WARNINGS = -std=c89 -pedantic -Wall -Wextra

build/panlink: core/*.c core/pl.h
	mkdir -p build
	$(CC) $(WARNINGS) $(CFLAGS) -o $@ core/*.c

# With checks of memory and arithmetic, for the tests
build/panlink-debug: core/*.c core/pl.h
	mkdir -p build
	$(CC) $(WARNINGS) -O1 -g -DPIECE=0 -fsanitize=address,undefined -o $@ core/*.c

test: build/panlink build/panlink-debug
	uv run --no-project --with pytest python -m pytest -q tests

clean:
	rm -rf build

.PHONY: test clean

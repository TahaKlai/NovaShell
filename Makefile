CPPFLAGS += -D_POSIX_C_SOURCE=200809L
CFLAGS += -std=c17 -Wall -Wextra -Wpedantic -g $(EXTRA)
SRC := $(wildcard src/*.c)
novash: $(SRC) src/shell.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SRC) -o $@
.PHONY: clean test
clean:
	rm -f novash
test: novash
	python3 tests/test.py
	python3 tests/interactive.py

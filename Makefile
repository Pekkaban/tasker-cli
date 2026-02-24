CC := gcc
CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Werror -Iinclude -O2
CFLAGS := -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -Werror -Iinclude -O2
LDFLAGS :=

APP := tasker
SRC := src/main.c src/cli.c src/log.c src/lock.c src/journal.c src/storage.c src/task.c src/util.c
OBJ := $(SRC:.c=.o)

TEST_BIN := tests_runner
TEST_SRC := tests/test_main.c src/log.c src/lock.c src/journal.c src/storage.c src/task.c src/util.c
TEST_OBJ := $(TEST_SRC:.c=.o)

.PHONY: build run test clean

build: $(APP)

$(APP): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

run: build
	./$(APP) -h

test: $(TEST_BIN)
	./$(TEST_BIN)

$(TEST_BIN): $(TEST_OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

clean:
	rm -f $(APP) $(TEST_BIN)
	rm -f $(OBJ) $(TEST_OBJ)


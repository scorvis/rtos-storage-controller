CC := gcc
CFLAGS := -Wall -Wextra -Werror -std=c11 -Iinclude
SOURCES := src/ram_backend.c tests/test_storage.c
TARGET := storage_test

.PHONY: all test sanitize clean

all: $(TARGET)

$(TARGET): $(SOURCES) include/storage_backend.h
	$(CC) $(CFLAGS) $(SOURCES) -o $@

test: $(TARGET)
	./$(TARGET)

sanitize:
	$(CC) $(CFLAGS) -fsanitize=address,undefined -g $(SOURCES) -o $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)
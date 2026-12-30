CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O2
CPPFLAGS += -Iinclude
BUILD := build/host
NOR_SOURCES := src/nor_sim.c src/nor_recovery.c
TESTS := $(BUILD)/storage_test $(BUILD)/nor_sim_test $(BUILD)/nor_fault_test $(BUILD)/nor_corruption_test $(BUILD)/nor_api_test

.PHONY: all test sanitize clean
all: $(TESTS)
$(BUILD):
	mkdir -p $@
$(BUILD)/storage_test: src/ram_backend.c tests/test_storage.c include/storage_backend.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/ram_backend.c tests/test_storage.c -o $@
$(BUILD)/nor_sim_test: src/nor_sim.c tests/nor_sim_test.c include/nor_sim.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/nor_sim.c tests/nor_sim_test.c -o $@
$(BUILD)/nor_%_test: tests/nor_%_test.c $(NOR_SOURCES) include/nor_sim.h include/nor_recovery.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(NOR_SOURCES) $< -o $@
test: all
	@set -e; for test in $(TESTS); do ./$$test; done
sanitize:
	$(MAKE) clean
	$(MAKE) test CFLAGS='-std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer'
clean:
	rm -rf $(BUILD)

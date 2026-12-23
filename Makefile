ifeq ($(origin CC), default)
CC := gcc
endif

ifeq ($(OS),Windows_NT)
EXE := .exe
else
EXE :=
endif

WARN_FLAGS := -std=c11 -Wall -Wextra -Werror -pedantic -Wshadow -Wvla -Iinclude
CFLAGS     := $(WARN_FLAGS) -O2
SANFLAGS   := $(WARN_FLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1

BUILD_DIR := build
TARGET    := $(BUILD_DIR)/lsb_steg$(EXE)
SAN_APP   := $(BUILD_DIR)/lsb_steg_san$(EXE)
TEST_BIN  := $(BUILD_DIR)/test_unit$(EXE)
SAN_BIN   := $(BUILD_DIR)/test_unit_san$(EXE)

HEADERS   := include/types.h include/common.h include/bmp.h include/encode.h include/decode.h
LIB_SRCS  := src/common.c src/bmp.c src/encode.c src/decode.c
APP_SRCS  := $(LIB_SRCS) src/main.c
APP_OBJS  := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(APP_SRCS))
TEST_SRCS := $(LIB_SRCS) tests/test_unit.c

.PHONY: all test sanitize demo clean help

all: $(TARGET)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: src/%.c $(HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET): $(APP_OBJS)
	$(CC) $(CFLAGS) $^ -o $@

$(TEST_BIN): $(TEST_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(TEST_SRCS) -o $@

$(SAN_APP): $(APP_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(CC) $(SANFLAGS) $(APP_SRCS) -o $@

$(SAN_BIN): $(TEST_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(CC) $(SANFLAGS) $(TEST_SRCS) -o $@

test: $(TARGET) $(TEST_BIN)
	./$(TEST_BIN)
	bash tests/test_cli.sh ./$(TARGET)

sanitize: $(SAN_APP) $(SAN_BIN)
	./$(SAN_BIN)
	bash tests/test_cli.sh ./$(SAN_APP)

demo: $(TARGET)
	./$(TARGET) -i sample_data/beautiful.bmp
	./$(TARGET) -e sample_data/beautiful.bmp sample_data/secret.txt $(BUILD_DIR)/demo_stego.bmp -p demo123
	./$(TARGET) -d $(BUILD_DIR)/demo_stego.bmp $(BUILD_DIR)/demo_decoded.txt -p demo123
	cmp sample_data/secret.txt $(BUILD_DIR)/demo_decoded.txt
	@echo "DEMO PASSED: Decoded file matches sample_data/secret.txt byte-for-byte!"

clean:
	rm -rf $(BUILD_DIR)

help:
	@echo "Available targets:"
	@echo "  make all       - Build release binary ($(TARGET))"
	@echo "  make test      - Build and run C unit tests + Bash CLI tests"
	@echo "  make sanitize  - Build and run all tests with ASan + UBSan"
	@echo "  make demo      - Run end-to-end sample inspect/encode/decode/verify demo"
	@echo "  make clean     - Remove build directory ($(BUILD_DIR))"

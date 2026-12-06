TARGET  := iot_monitor

PKGS    := libmosquitto libcjson

CFLAGS  += -std=c11 -Wall -Wextra -Werror -O2 -g -D_POSIX_C_SOURCE=200809L
CFLAGS  += $(shell pkg-config --cflags $(PKGS))
LDLIBS  += $(shell pkg-config --libs $(PKGS))

SRCS    := $(wildcard *.c)
OBJS    := $(SRCS:.c=.o)

# Unit tests
TEST_BIN  := tests/run_tests
TEST_SRCS := $(wildcard tests/*.c)
TEST_OBJS := $(TEST_SRCS:.c=.o)
TESTED    := telemetry.o alert.o

DEPS    := $(OBJS:.o=.d) $(TEST_OBJS:.o=.d)

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

# Test files include the program's headers from the project directory.
$(TEST_OBJS): CFLAGS += -I.

test: $(TEST_BIN)
	./$(TEST_BIN)

$(TEST_BIN): $(TEST_OBJS) $(TESTED)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

clean:
	rm -f $(TARGET) $(OBJS) $(TEST_BIN) $(TEST_OBJS) $(DEPS)

-include $(DEPS)

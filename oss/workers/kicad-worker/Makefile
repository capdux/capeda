CC ?= gcc
CFLAGS ?= -O3 -fPIC -Wall -Wextra -Werror
TARGET := libkicad_headless.so

all: $(TARGET)

$(TARGET): kicad_headless.c headless_abi.h
	$(CC) $(CFLAGS) -shared -o $@ kicad_headless.c

clean:
	rm -f $(TARGET)

.PHONY: all clean

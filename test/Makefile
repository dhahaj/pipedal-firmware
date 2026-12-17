# Host-side tests, no hardware needed:
#   test_logic    - ../src/main.c against mock SDK headers, driven with scripted
#                   footswitch presses and ADC readings
#   test_settings - ../src/settings.c against a fake flash (calibration format)
#   make -C test
CC ?= gcc
CFLAGS = -std=c11 -Wall -Wextra -Istubs -I../src
STUBS = $(wildcard stubs/*.h stubs/*/*.h)
all: test_settings test_logic
test_logic: test_logic.c ../src/main.c ../src/config.h ../src/ui.h ../src/settings.h $(STUBS)
	$(CC) $(CFLAGS) $< -o $@
	./$@
test_settings: test_settings.c ../src/settings.c ../src/settings.h $(STUBS)
	$(CC) $(CFLAGS) $< -o $@
	./$@
clean:
	rm -f test_logic test_settings
.PHONY: all clean

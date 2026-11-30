# Compiles the real helpers for the host and checks the four things that decide
# what the user walks away with: the grade, what a logged row may render as, the
# settings record, and the measured thresholds. See host_*_test.c.
#
#   make -C test

CC      ?= cc
CFLAGS  := -std=gnu2x -Wall -Wextra -Werror -O1 -g
CFLAGS  += -fsanitize=address,undefined -fno-omit-frame-pointer
CFLAGS  += -I ..

SRC_GRADE    := host_grade_test.c ../helpers/fdy_grade.c
SRC_LOG      := host_log_test.c ../helpers/fdy_log.c
SRC_SETTINGS := host_settings_test.c ../helpers/fdy_settings.c
SRC_LOGIC   := host_logic_test.c ../helpers/fdy_logic.c

.PHONY: all run clean
all: run

host_grade_test: $(SRC_GRADE) ../helpers/fdy_grade.h
	$(CC) $(CFLAGS) $(SRC_GRADE) -o $@

host_log_test: $(SRC_LOG) ../helpers/fdy_log.h
	$(CC) $(CFLAGS) $(SRC_LOG) -o $@

host_settings_test: $(SRC_SETTINGS) ../helpers/fdy_settings.h
	$(CC) $(CFLAGS) $(SRC_SETTINGS) -o $@

host_logic_test: $(SRC_LOGIC) ../helpers/fdy_logic.h
	$(CC) $(CFLAGS) $(SRC_LOGIC) -o $@

run: host_grade_test host_log_test host_settings_test host_logic_test
	./host_grade_test
	./host_log_test
	./host_settings_test
	./host_logic_test

clean:
	rm -rf host_grade_test host_log_test host_settings_test host_logic_test *.dSYM

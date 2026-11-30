# Compiles the real helpers for the host and checks the two things that decide
# what the user walks away with: the grade, and what a logged row is allowed to
# render as. See host_grade_test.c and host_log_test.c.
#
#   make -C test

CC      ?= cc
CFLAGS  := -std=gnu2x -Wall -Wextra -Werror -O1 -g
CFLAGS  += -fsanitize=address,undefined -fno-omit-frame-pointer
CFLAGS  += -I ..

SRC_GRADE    := host_grade_test.c ../helpers/fdy_grade.c
SRC_LOG      := host_log_test.c ../helpers/fdy_log.c
SRC_SETTINGS := host_settings_test.c ../helpers/fdy_settings.c

.PHONY: all run clean
all: run

host_grade_test: $(SRC_GRADE) ../helpers/fdy_grade.h
	$(CC) $(CFLAGS) $(SRC_GRADE) -o $@

host_log_test: $(SRC_LOG) ../helpers/fdy_log.h
	$(CC) $(CFLAGS) $(SRC_LOG) -o $@

host_settings_test: $(SRC_SETTINGS) ../helpers/fdy_settings.h
	$(CC) $(CFLAGS) $(SRC_SETTINGS) -o $@

run: host_grade_test host_log_test host_settings_test
	./host_grade_test
	./host_log_test
	./host_settings_test

clean:
	rm -rf host_grade_test host_log_test host_settings_test *.dSYM

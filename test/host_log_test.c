/*
 * Host tests for the results-log row parser.
 *
 * The log lives on a card the user can edit, so a row that renders has to be a
 * row that makes sense: a half-written line at a seek boundary, a hand-edited
 * month of 99 or a stray column must be dropped rather than shown as a real
 * graded measurement. Every rejection rule is pinned here.
 *
 *   make -C test
 */
#include "helpers/fdy_log.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static int checks = 0;

static void expect_reject(const char* line, const char* what) {
    checks++;
    FdyLogged e;
    memset(&e, 0, sizeof(e));
    if(fdy_log_parse(line, &e)) {
        failures++;
        printf("  FAIL  %s accepted as a row\n", what);
    }
}

static void expect_row(const char* line, const char* what) {
    checks++;
    FdyLogged e;
    memset(&e, 0, sizeof(e));
    if(!fdy_log_parse(line, &e)) {
        failures++;
        printf("  FAIL  %s rejected\n", what);
    }
}

int main(void) {
    printf("Faraday log parser\n");

    printf("- rows that must parse\n");
    expect_row("2026-11-30,14:05,SUBGHZ,433920000,-52,-96,44,0,A", "sub-ghz row");
    expect_row("2026-11-30,14:05,NFC,0,78,3,96,0,A+", "nfc row");
    expect_row("2026-11-30,14:05,SUBGHZ,433920000,-52,-96,44,1,F", "floored row");

    printf("- number of fields\n");
    expect_reject("", "empty line");
    expect_reject("2026-11-30,14:05,SUBGHZ,433920000,-52,-96,44,0", "short row");
    expect_reject("2026-11-30,14:05,SUBGHZ,433920000,-52,-96,44,0,A,extra", "long row");

    printf("- a half line at a seek boundary\n");
    /* A tail read can land mid-row. Nothing in the fragment parses as a date. */
    expect_reject("26,11:53,SUBGHZ,433920000,-52,-96,44,0,A", "no year");
    expect_reject("-30,14:05,SUBGHZ,433920000,-52,-96,44,0,A", "leading dash");

    printf("- impossible dates and times\n");
    expect_reject("2026-13-30,14:05,SUBGHZ,433920000,-52,-96,44,0,A", "month 13");
    expect_reject("2026-11-32,14:05,SUBGHZ,433920000,-52,-96,44,0,A", "day 32");
    expect_reject("2026-11-30,24:05,SUBGHZ,433920000,-52,-96,44,0,A", "hour 24");
    expect_reject("2026-11-30,14:60,SUBGHZ,433920000,-52,-96,44,0,A", "minute 60");

    printf("- out of range readings\n");
    expect_reject("2026-11-30,14:05,SUBGHZ,433920000,-201,-96,44,0,A", "base -201");
    expect_reject("2026-11-30,14:05,SUBGHZ,433920000,-52,201,44,0,A", "shield 201");
    expect_reject("2026-11-30,14:05,SUBGHZ,433920000,-52,-96,201,0,A", "atten 201");

    printf("- empty grade\n");
    expect_reject("2026-11-30,14:05,SUBGHZ,433920000,-52,-96,44,0,", "empty grade");

    printf("- parsed field values\n");
    {
        checks++;
        FdyLogged e;
        memset(&e, 0, sizeof(e));
        if(!fdy_log_parse("2026-11-30,14:05,NFC,0,78,3,96,1,A+", &e)) {
            failures++;
            printf("  FAIL  field-value row rejected\n");
        } else if(e.is_nfc != true || e.frequency != 0 || e.base_value != 78 ||
                  e.shield_value != 3 || e.atten != 96 || e.floored != 1 ||
                  strcmp(e.grade, "A+") != 0 || e.year != 2026 || e.month != 11 ||
                  e.day != 30 || e.hour != 14 || e.minute != 5) {
            failures++;
            printf("  FAIL  field values decoded wrong\n");
        }
    }

    if(failures) {
        printf("%d of %d checks FAILED\n", failures, checks);
        return 1;
    }
    printf("%d checks, 0 failures\nOK\n", checks);
    return 0;
}

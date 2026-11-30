#include "fdy_log.h"

#include <stdio.h>
#include <string.h>

/* Bound on what a row may hold: a date, a time, a radio word, and four
 * readings. A line longer than this is not one of ours. The check runs on the
 * raw line, so the ending stream_read_line keeps counts against the bound: our
 * longest row is about 50 bytes, against 160. */
#define FDY_LINE_MAX 160u

bool fdy_log_parse(const char* line, FdyLogged* out) {
    if(!line || !out) return false;
    if(strlen(line) > FDY_LINE_MAX) return false;

    unsigned year, month, day, hour, minute, floored;
    unsigned long freq;
    int base, shield, atten;
    char radio[10] = {0};
    char grade[4] = {0};
    int used = 0;

    if(sscanf(
           line,
           "%u-%u-%u,%u:%u,%9[^,],%lu,%d,%d,%d,%u,%3[^,\r\n]%n",
           &year,
           &month,
           &day,
           &hour,
           &minute,
           radio,
           &freq,
           &base,
           &shield,
           &atten,
           &floored,
           grade,
           &used) != 12) {
        return false;
    }

    /* The grade is the last field. Anything after it but a line ending means
     * the row was written by something else. This also rejects the fragment a
     * tail read leaves at the top of its window when it lands mid-row: the
     * fragment parses as a row only if it happens to start at a date. */
    const char* rest = line + used;
    while(*rest == '\r') rest++;
    if(*rest != '\0' && *rest != '\n') return false;

    if(month > 12u || day > 31u || hour > 23u || minute > 59u) return false;
    if(base < -200 || base > 200) return false;
    if(shield < -200 || shield > 200) return false;
    if(atten < -200 || atten > 200) return false;
    if(grade[0] == '\0') return false;

    out->year = (uint16_t)year;
    out->month = (uint8_t)month;
    out->day = (uint8_t)day;
    out->hour = (uint8_t)hour;
    out->minute = (uint8_t)minute;
    out->is_nfc = (strcmp(radio, "NFC") == 0);
    out->frequency = (uint32_t)freq;
    out->base_value = (int16_t)base;
    out->shield_value = (int16_t)shield;
    out->atten = (int16_t)atten;
    out->floored = (uint8_t)(floored ? 1 : 0);
    memcpy(out->grade, grade, sizeof(out->grade));
    out->grade[sizeof(out->grade) - 1] = '\0';
    return true;
}

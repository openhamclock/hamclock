/* month and day names, see TimeLib.h
 */

#include <stdio.h>
#include "TimeLib.h"

static const char *months[] = {"January", "February", "March", "April", "May", "June", "July", "August",
    "September", "October", "November", "December"};
static const char *days[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};

static char *copyName (const char *names[], int n_names, int i, int max_len)
{
    static char name[10];                       // longest is September or Wednesday
    snprintf (name, sizeof(name), "%.*s", max_len, i >= 1 && i <= n_names ? names[i-1] : "Err");
    return (name);
}

char *monthStr (uint8_t month)      { return (copyName (months, 12, month, 9)); }
char *monthShortStr (uint8_t month) { return (copyName (months, 12, month, 3)); }
char *dayStr (uint8_t day)          { return (copyName (days, 7, day, 9)); }
char *dayShortStr (uint8_t day)     { return (copyName (days, 7, day, 3)); }

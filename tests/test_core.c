#include "app/config.h"
#include "core/errors.h"
#include "ui/strings.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

static int g_failures = 0;

static void check(int cond, const char *what) {
    if (!cond) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

int main(void) {
    char line[128];
    char expected[128];
    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    int year = tm_now ? tm_now->tm_year + 1900 : 0;
    snprintf(expected, sizeof expected, "\xC2\xA9 %d " MKT_APP_AUTHOR, year);

    mkt_copyright_line(line, sizeof line);
    check(strcmp(line, expected) == 0, "copyright line uses current year");
    check(strstr(line, "Anes Diaf") != NULL, "copyright line names the author");

    check(strcmp(mkt_error_name(MKT_OK), "ok") == 0, "MKT_OK name");
    check(strcmp(mkt_error_name(MKT_ERR_IO), "io") == 0, "MKT_ERR_IO name");

    check(mkt_tr(MKT_S_ABOUT_TITLE) != NULL && mkt_tr(MKT_S_ABOUT_TITLE)[0] != '\0',
          "about title string is not empty");
    check(mkt_tr(MKT_S_COUNT)[0] == '\0', "out-of-range string id is empty");

    if (g_failures == 0) printf("test_core: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}

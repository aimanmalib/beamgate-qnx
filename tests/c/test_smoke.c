/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <string.h>

#include "beamgate/version.h"

int main(void)
{
    const char *v = bg_version();
    char want[32];
    snprintf(want, sizeof want, "%d.%d.%d", BEAMGATE_VERSION_MAJOR, BEAMGATE_VERSION_MINOR,
             BEAMGATE_VERSION_PATCH);
    if (v == NULL || strcmp(v, want) != 0) {
        fprintf(stderr, "FAIL version: %s\n", v ? v : "(null)");
        return 1;
    }
    puts("ok smoke");
    return 0;
}

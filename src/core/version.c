/* SPDX-License-Identifier: Apache-2.0 */
#include "beamgate/version.h"

#define BG_STR2(x) #x
#define BG_STR(x) BG_STR2(x)

const char *bg_version(void)
{
    return BG_STR(BEAMGATE_VERSION_MAJOR) "." BG_STR(BEAMGATE_VERSION_MINOR) "." BG_STR(
        BEAMGATE_VERSION_PATCH);
}

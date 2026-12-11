/* SPDX-License-Identifier: Apache-2.0 */
/*
 * QNX process layer. Built natively on a QNX 8.0 target only (make qnx).
 * The processes here call the rules in src/core/; no safety rule is
 * duplicated in this layer.
 */
#if defined(__QNX__)
#include "beamgate/version.h"

const char *bg_qnx_layer(void)
{
    return bg_version();
}
#else
/* Host builds compile nothing from this layer (ISO C forbids an empty unit). */
typedef int bg_qnx_host_stub;
#endif

/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_VERSION_H
#define BEAMGATE_VERSION_H

/* Portable core API. Everything under src/core/ is plain C11 + POSIX,
 * counts simulation ticks only and never reads a wall clock. */

#define BEAMGATE_VERSION_MAJOR 0
#define BEAMGATE_VERSION_MINOR 1
#define BEAMGATE_VERSION_PATCH 0

const char *bg_version(void);

#endif

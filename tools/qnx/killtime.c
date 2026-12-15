/* SPDX-License-Identifier: Apache-2.0
 * killtime: how long my own beamgate code takes to drop the beam after the
 * interlock process is killed. Runs ON the QNX target, next to a running
 * bg-launch (scripts/qnx-killtime.sh starts both and builds this file there).
 *
 *   killtime INTERLOCK_PID
 *
 * Waits until /dev/beamgate/status reads beam=on, takes CLOCK_MONOTONIC,
 * sends SIGKILL to the interlock, then reads the status file in a tight loop
 * until it says beam=off and takes the clock again. One line on stdout:
 *   kill_to_beam_off_us=<n> reads=<n>
 * The span covers my code's path (the interlock's beam connection closes,
 * bg-hw's close handler drops the beam) plus the read loop that observes it.
 * It is not a measurement of QNX itself and is never compared with another OS.
 * Exit 1 = beam never came on, 2 = kill failed, 3 = beam still on after 1 s,
 * 4 = the status file stopped answering (bg-hw gone), so no time is printed. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define STATUS "/dev/beamgate/status"

static int beam_on(void)
{
    char buf[256];
    int fd = open(STATUS, O_RDONLY);
    if (fd < 0)
        return -1;
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0)
        return -1;
    buf[n] = '\0';
    return strstr(buf, "beam=on") != NULL;
}

static long long now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: killtime INTERLOCK_PID\n");
        return 64;
    }
    pid_t pid = (pid_t)atol(argv[1]);
    struct timespec nap = {0, 1000000};
    int on = 0;
    for (int i = 0; i < 5000 && on != 1; i++) {
        on = beam_on();
        if (on != 1)
            nanosleep(&nap, NULL);
    }
    if (on != 1) {
        fprintf(stderr, "killtime: beam never came on\n");
        return 1;
    }
    long long t0 = now_ns();
    if (kill(pid, SIGKILL) != 0) {
        fprintf(stderr, "killtime: kill %ld: %s\n", (long)pid, strerror(errno));
        return 2;
    }
    long reads = 0;
    long long t1;
    do {
        on = beam_on();
        reads++;
        t1 = now_ns();
    } while (on == 1 && t1 - t0 < 1000000000LL);
    if (on == 1) {
        fprintf(stderr, "killtime: beam still on 1 s after the kill\n");
        return 3;
    }
    if (on < 0) {
        fprintf(stderr, "killtime: status file stopped answering\n");
        return 4;
    }
    printf("kill_to_beam_off_us=%lld reads=%ld\n", (t1 - t0) / 1000, reads);
    return 0;
}

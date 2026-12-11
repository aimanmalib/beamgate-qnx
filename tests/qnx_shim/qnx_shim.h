/* SPDX-License-Identifier: Apache-2.0 */
/* Host-only stand-in for the handful of QNX declarations src/qnx/ uses, written
 * from the public function reference (names and argument shapes only). It lets
 * the host gate compile the QNX layer with -fsyntax-only to catch our own C
 * mistakes. It is NOT a QNX header and proves nothing about the real API:
 * that is checked by the native build on a QNX 8.0 target (make qnx). */
#ifndef BG_QNX_SHIM_H
#define BG_QNX_SHIM_H
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <time.h>

#define EOK 0
typedef long rcvid_t;

struct _msg_info { pid_t pid; int chid; int scoid; };
struct _pulse { uint16_t type, subtype; int8_t code; uint8_t zero[3]; union sigval value; int32_t scoid; };
#define _PULSE_CODE_DISCONNECT (-33)
#define _PULSE_CODE_MINAVAIL 0
#define _NTO_TIMEOUT_SEND 1
#define _NTO_TIMEOUT_REPLY 2
#define _NTO_SIDE_CHANNEL 0x40000000
#define SIGEV_PULSE_PRIO_INHERIT (-1)
#define SIGEV_PULSE_INIT(e, c, p, k, v) ((void)(e), (void)(c), (void)(p), (void)(k), (void)(v))

#define _IO_BASE 0x100
#define _IO_CONNECT 0x100
#define _IO_MAX 0x1ff
#define _IO_FLAG_RD 1
#define _IO_FLAG_WR 2
#define _IO_XTYPE_MASK 0xff
#define _IO_XTYPE_NONE 0
#define _FTYPE_ANY 0
#define _DCMD_MISC 0x0500
#define __DIOF(c, n, t) ((int)(0x40000000 | (sizeof(t) << 16) | (c) | (n)))
#define __DIOTF(c, n, t) ((int)(0xC0000000u | (sizeof(t) << 16) | (c) | (n)))

typedef struct { int chid; } name_attach_t;
typedef struct dispatch dispatch_t;
typedef struct { struct { uint32_t ioflag; } connect; } io_open_t;
typedef struct { struct { uint32_t xtype; size_t nbytes; } i; } io_read_t;
typedef struct { struct { uint32_t xtype; size_t nbytes; } i; } io_write_t;
typedef struct { struct { int dcmd; uint32_t nbytes; } i; struct { int ret_val; uint32_t nbytes; } o; } io_devctl_t;
typedef struct { int mode; } iofunc_attr_t;
typedef struct { iofunc_attr_t *attr; uint32_t ioflag; off_t offset; } iofunc_ocb_t;
typedef struct { rcvid_t rcvid; struct _msg_info info; } resmgr_context_t;
typedef resmgr_context_t dispatch_context_t;
#define RESMGR_HANDLE_T iofunc_attr_t
#define RESMGR_OCB_T iofunc_ocb_t
typedef struct { int (*open)(resmgr_context_t *, io_open_t *, RESMGR_HANDLE_T *, void *); } resmgr_connect_funcs_t;
typedef struct {
    int (*read)(resmgr_context_t *, io_read_t *, RESMGR_OCB_T *);
    int (*write)(resmgr_context_t *, io_write_t *, RESMGR_OCB_T *);
    int (*devctl)(resmgr_context_t *, io_devctl_t *, RESMGR_OCB_T *);
    int (*close_ocb)(resmgr_context_t *, void *, RESMGR_OCB_T *);
} resmgr_io_funcs_t;
typedef struct { unsigned nparts_max; size_t msg_max_size; } resmgr_attr_t;
#define _RESMGR_CONNECT_NFUNCS 1
#define _RESMGR_IO_NFUNCS 4
#define _RESMGR_NOREPLY (-1)
#define _RESMGR_DEFAULT (-2)
#define _RESMGR_PTR(ctp, p, n) ((void)(ctp), (void)(p), (int)(n))
#define _DEVCTL_DATA(m) ((void *)(&(m) + 1))
#define _IO_READ_GET_NBYTES(m) ((m)->i.nbytes)
#define _IO_WRITE_GET_NBYTES(m) ((m)->i.nbytes)
#define _IO_SET_WRITE_NBYTES(ctp, n) ((void)(ctp), (void)(n))

name_attach_t *name_attach(dispatch_t *dpp, const char *path, unsigned flags);
int name_detach(name_attach_t *att, unsigned flags);
int name_open(const char *name, int flags);
int name_close(int coid);
long MsgSend(int coid, const void *s, size_t sb, void *r, size_t rb);
rcvid_t MsgReceive(int chid, void *m, size_t b, struct _msg_info *info);
int MsgReceivePulse(int chid, void *p, size_t b, struct _msg_info *info);
int MsgReply(rcvid_t rcvid, long status, const void *m, size_t b);
int MsgError(rcvid_t rcvid, int error);
int ConnectDetach(int coid);
int ConnectAttach(uint32_t nd, pid_t pid, int chid, unsigned index, int flags);
int ChannelCreate(unsigned flags);
int TimerTimeout(clockid_t id, int flags, const struct sigevent *n, const uint64_t *nt, uint64_t *ot);
int devctl(int fd, int dcmd, void *data, size_t n, int *info);
ssize_t resmgr_msgread(resmgr_context_t *ctp, void *m, size_t n, size_t off);
dispatch_t *dispatch_create(void);
dispatch_context_t *dispatch_context_alloc(dispatch_t *dpp);
dispatch_context_t *dispatch_block(dispatch_context_t *ctp);
int dispatch_handler(dispatch_context_t *ctp);
void iofunc_func_init(unsigned nc, resmgr_connect_funcs_t *c, unsigned ni, resmgr_io_funcs_t *i);
void iofunc_attr_init(iofunc_attr_t *a, mode_t mode, iofunc_attr_t *dattr, void *info);
int resmgr_attach(dispatch_t *dpp, resmgr_attr_t *ra, const char *path, int ftype, unsigned flags,
                  const resmgr_connect_funcs_t *c, const resmgr_io_funcs_t *i, RESMGR_HANDLE_T *h);
int iofunc_open_default(resmgr_context_t *ctp, io_open_t *msg, iofunc_attr_t *attr, void *extra);
int iofunc_close_ocb_default(resmgr_context_t *ctp, void *reserved, iofunc_ocb_t *ocb);
int iofunc_read_verify(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb, int *nonblock);
int iofunc_write_verify(resmgr_context_t *ctp, io_write_t *msg, iofunc_ocb_t *ocb, int *nonblock);
int iofunc_devctl_default(resmgr_context_t *ctp, io_devctl_t *msg, iofunc_ocb_t *ocb);

#define PROCMGR_ADN_ROOT 0x80000000u
#define PROCMGR_ADN_NONROOT 0x40000000u
#define PROCMGR_AOP_DENY 0x20000000u
#define PROCMGR_AOP_ALLOW 0x10000000u
#define PROCMGR_AOP_LOCK 0x08000000u
#define PROCMGR_AOP_INHERIT_YES 0x04000000u
#define PROCMGR_AID_EOL 0u
#define PROCMGR_AID_PATHSPACE 3u
#define PROCMGR_AID_SPAWN_SETUID 4u
#define PROCMGR_AID_SETUID 5u
#define PROCMGR_AID_MEM_PHYS 6u
#define PROCMGR_AID_IO 7u
#define PROCMGR_AID_INTERRUPT 8u
int procmgr_ability(pid_t pid, unsigned ability, ...);
#endif

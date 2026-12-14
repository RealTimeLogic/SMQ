/*
 *     ____             _________                __                _
 *    / __ \___  ____ _/ /_  __(_)___ ___  ___  / /   ____  ____ _(_)____
 *   / /_/ / _ \/ __ `/ / / / / / __ `__ \/ _ \/ /   / __ \/ __ `/ / ___/
 *  / _, _/  __/ /_/ / / / / / / / / / / /  __/ /___/ /_/ / /_/ / / /__
 * /_/ |_|\___/\__,_/_/ /_/ /_/_/ /_/ /_/\___/_____/\____/\__, /_/\___/
 *                                                       /____/
 *
 *                 SharkSSL Embedded SSL/TLS Stack
 ****************************************************************************
 *   PROGRAM MODULE
 *
 *   $Id: selib.h 7186 2026-12-14 19:18:18Z wini $
 *
 *   COPYRIGHT:  Real Time Logic LLC, 2014 - 2026
 *
 *   This software is copyrighted by and is the sole property of Real
 *   Time Logic LLC.  All rights, title, ownership, or other interests in
 *   the software remain the property of Real Time Logic LLC. This
 *   software may only be used in accordance with the terms and
 *   conditions stipulated in the corresponding license agreement under
 *   which the software has been supplied. Any unauthorized use,
 *   duplication, transmission, distribution, or disclosure of this
 *   software is expressly forbidden.
 *
 *   This Copyright notice may not be removed or modified without prior
 *   written consent of Real Time Logic LLC.
 *
 *   Real Time Logic LLC. reserves the right to modify this software
 *   without notice.
 *
 *               https://realtimelogic.com
 ****************************************************************************
 */

#ifndef _selib_h
#define _selib_h

/*
  The SharkSSL compatibility API makes it easy to write code that can
  later be upgraded to a secure version, if needed.
*/
#ifndef SHARKSSL_COMPAT
#define SHARKSSL_COMPAT 1
#endif

#ifndef SE_SHA1
#define SE_SHA1 1
#endif
#ifndef SE_SHA256
#define SE_SHA256 1
#endif


/** @addtogroup selib
@{
*/

#ifndef INTEGRAL_TYPES
#define INTEGRAL_TYPES
#ifndef XTYPES
#include <stdint.h>
typedef uint8_t            U8;
#ifndef __MBED__
typedef int8_t             S8;
#endif
typedef uint16_t           U16;
typedef int16_t            S16;
typedef uint32_t           U32;
typedef int32_t            S32;
typedef uint64_t           U64;
typedef int64_t            S64;
#endif
#endif

#ifndef BaBool
#define BaBool U8
#endif

/** Infinite wait time option for socket read functions.
 */
#define INFINITE_TMO (~((U32)0))

#include "selibplat.h"

/* Use the same clock as the SharkSSL host ports. A socket port can
   override this mapping in selibplat.h. */
#if defined(HOST_PLATFORM) && HOST_PLATFORM && !defined(baGetUnixTime)
#include <time.h>
#define baGetUnixTime() ((U32)time(0))
#endif

#ifndef SE_CTX
#define SeCtx void
#endif

#ifndef XPRINTF
#define XPRINTF 0
#endif

#ifndef TRUE
#define TRUE  1
#endif

#ifndef FALSE
#define FALSE 0
#endif

#ifndef baAssert
#ifdef NDEBUG
#define baAssert(x)
#else
#ifdef PRINT_ASSERT
#define baAssert(x) if(x) xprintf(("failed assertion %s %d\n",__FILE__, __LINE__))
#else
#include <assert.h>
#define baAssert assert
#endif
#endif
#endif

#include <string.h>
#if XPRINTF
#include <stdarg.h>
#endif

#ifdef UMM_MALLOC
#include <umm_malloc.h>
#define baMalloc(s)        umm_malloc(s)
#define baRealloc(m, s)    umm_realloc(m, s)
#define baFree(m)          umm_free(m)
#endif

#ifndef NO_BSD_SOCK
/** The SOCKET object/handle defaults to 'int' when using a BSD compatible
    TCP/IP stack. A platform may define a pointer-sized SOCKET before this
    default. Non BSD compatible TCP IP stacks must set the macro NO_BSD_SOCK
    and define the SOCKET object. See the header file selib.h for details.
*/
#ifndef SOCKET
#define SOCKET int
#endif
#endif

#ifndef INVALID_SOCKET
#define INVALID_SOCKET ((SOCKET)-1)
#endif

#ifndef SOCKET_constructor
#ifdef NO_BSD_SOCK
#define SOCKET_constructor(o, ctx) ((void)(ctx), memset((o), 0, sizeof(SOCKET)))
#else
#define SOCKET_constructor(o, ctx) ((void)(ctx), (*(o) = INVALID_SOCKET))
#endif
#endif


#ifdef __cplusplus
extern "C" {
#endif

#ifndef baGetUnixTime
/** Application clock for ports without a baGetUnixTime mapping.
    Supply this function when using a component that needs a clock.
    \return U32; advancing time in seconds. Reading the clock must not
    advance it. Supply UTC Unix time for certificate date checks.
 */
U32 baGetUnixTime(void);
#endif

/* Only the SharkSSL version emits TLS handshake traces. */
#define se_disableTrace(disable) ((void)(disable))

/** Initializes a SOCKET object connected to a remote host/address at
 * a given port.
 \return  Zero on success.
   Error codes returned:
   \li \c -1 Cannot create socket: Fatal
   \li \c -2 Cannot resolve 'address'
   \li \c -3 Cannot connect
    @param sock Required socket storage to initialize.
    @param address Required NUL-terminated host name or address.
    @param port Remote TCP port number.
 */
int se_connect(SOCKET* sock, const char* address, U16 port);

/** Initializes a SOCKET object bound to a local port, ready to accept
    client connections. Define SELIB_BIND_LOOPBACK=1 when compiling
    selib.c to restrict the default BSD listener to IPv4 loopback.
 \return Zero on success.
   Error codes returned:
   \li \c -1 Cannot create socket: Fatal
   \li \c -2 Cannot listen: Fatal
   \li \c -3 Cannot bind: socket in use
    @param sock Required socket storage to initialize.
    @param port Local TCP port number.
 */
int se_bind(SOCKET* sock, U16 port);

/** Waits for remote connections on the server SOCKET object
   'listenSock', initialized by function se_bind, and initializes
   socket object 'outSock' to represent the new connection.

   \return
   \li \c 1 Success
   \li \c 0 timeout
   \li \c -1 error
    @param listenSock Required listening-socket argument, initialized by se_bind().
    @param timeout Wait time in milliseconds, or INFINITE_TMO.
    @param outSock Required output-socket argument for the accepted connection; use the selected port's SOCKET representation.
 */
int se_accept(SOCKET** listenSock, U32 timeout, SOCKET** outSock);

/** Close a connected socket connection.
    @param sock Required socket to close and invalidate.
 */
void se_close(SOCKET* sock);

/** Check the socket representation using the selected port.
    @param sock Required socket argument to inspect.
    @return Nonzero when the port considers the socket valid, zero otherwise.
    This is not a peer-liveness probe; I/O can still report a closed connection.
 */
int se_sockValid(SOCKET* sock);

/** Sends data to the connected peer.
    @param sock Required connected socket.
    @param buf Readable payload retained through the call.
    @param len Payload length in bytes.
    @return Number of bytes sent, or a negative transport error. Check the selected port for partial-send behavior.
 */
S32 se_send(SOCKET* sock, const void* buf, U32 len);

/** Sends all bytes on a blocking transport, continuing partial sends.
    \param sock SOCKET *; required connected, caller-owned socket object.
    \param buf const void *; borrowed input, required when len is nonzero.
    \param len int; nonnegative byte count. Zero is a no-op.
    \return int; len after complete sending, or -1 on invalid arguments or
    transport failure. Zero progress, a negative socket result, or an invalid
    send count closes the socket. Invalid arguments perform no I/O.
    This helper does not wait/retry a would-block error. Use it only with the
    blocking-send contract of the example socket ports.
 */
int se_sendAll(SOCKET* sock, const void* buf, int len);

/** Waits for data sent by peer.

    \param sock the SOCKET object.
    \param buf Required writable buffer for received data.
    \param len Capacity of buf in bytes.
    \param timeout in milliseconds. The timeout can be set to #INFINITE_TMO.
    \returns the length of the data read, zero on timeout, or a
    negative value on error.
 */
S32 se_recv(SOCKET* sock, void* buf, U32 len, U32 timeout);

/* Macro function designed for IPv4
   sock: a pointer to SOCKET
   buf: storage for 4 bytes, unchanged on error
   status: int pointer: out value is negative on error and 4 (len) on success
*/
#ifndef se_getSockName
#ifdef SharkSSLPosix
typedef socklen_t SeSockLen;
#else
typedef int SeSockLen;
#endif
#define se_getSockName(sock, buf, status) do {                      \
   struct sockaddr_in in;                                          \
   SeSockLen size = sizeof(in);                                    \
   *(status) = getsockname(*(sock), (struct sockaddr *)&in, &size); \
   if(*(status) == 0)                                               \
   {                                                                \
      memcpy((buf), &in.sin_addr.s_addr, 4);                        \
      *(status) = 4;                                                \
   }                                                                \
} while(0)
#endif


#if XPRINTF == 1
/** The macro xprintf expands to function _xprintf if the code is
    compiled with XPRINTF set to 1.
    \param data is standard printf arguments enclosed in parenthesis;
    thus you must use double parenthesis when using macro xprintf.
*/
#define xprintf(data) _xprintf data
/** The example code and macro xprintf requires this function when the
    code is compiled with macro XPRINTF set to 1.
    \param fmt the format string.
    \param ... variable arguments.
*/
#ifndef _xprintf  /* to handle #define _xprintf printf */
void _xprintf(const char* fmt, ...);
#endif
#else
#ifndef xprintf
#define xprintf(data)
#endif
#endif

/** Main entry for all example programs
    @param ctx Context supplied by the example entry wrapper; bare-metal examples use it for sequential/event-driven switching.
 */
void mainTask(SeCtx* ctx);

#ifdef __cplusplus
}
#endif


#if SHARKSSL_COMPAT
typedef struct {void* x; } SharkSsl;
#define SharkSsl_constructor(sharkSsl, type, cache, inSize,outSize)
#define SharkSsl_setCAList(sharkSsl, sharkSslCAList)
#define SharkSsl_setCAListEx(sharkSsl, sharkSslCAList, caListLen) 1
#define sharkssl_entropy(entropy)
#define SharkSsl_createCon(sharkSsl) ((void*)~0)
#define SharkSsl_terminateCon(sharkSsl, scon)
#define SharkSsl_destructor(sharkSsl)
#define SharkSsl_addCertificate(sharkSsl, cert)

#define SharkSslCon void

#if SE_SHA256
/* Standalone compatibility implementation; set SE_SHA256=0 when unused. */
#define SHARKSSL_SHA256_HASH_LEN 32
typedef struct SharkSslSha256Ctx
{
   U32 total[2];
   U32 state[8];
   U8 buffer[64];
} SharkSslSha256Ctx;
#ifdef __cplusplus
extern "C" {
#endif
int seSha256Ctx_constructor(SharkSslSha256Ctx* ctx);
int seSha256Ctx_append(SharkSslSha256Ctx* ctx, const U8* data, U32 len);
int seSha256Ctx_finish(SharkSslSha256Ctx* ctx, U8 digest[SHARKSSL_SHA256_HASH_LEN]);
#define SharkSslSha256Ctx_constructor seSha256Ctx_constructor
#define SharkSslSha256Ctx_append seSha256Ctx_append
#define SharkSslSha256Ctx_finish seSha256Ctx_finish
#ifdef __cplusplus
}
#endif
#endif

#if SE_SHA1
#define SHARKSSL_SHA1_HASH_LEN      20
typedef struct SharkSslSha1Ctx
{
   U32 total[2];
   U32 state[5];
   U8  buffer[64];
} SharkSslSha1Ctx;
void  SharkSslSha1Ctx_constructor(SharkSslSha1Ctx* ctx);
void  SharkSslSha1Ctx_append(SharkSslSha1Ctx* ctx, const U8* data, U32 len);
void  SharkSslSha1Ctx_finish(SharkSslSha1Ctx*,U8 digest[SHARKSSL_SHA1_HASH_LEN]);
#endif



#endif


/** @} */ /* end group selib */

#endif

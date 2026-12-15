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
 *   $Id: SeCtx.h 7039 2026-11-30 20:47:43Z wini $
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

#define SE_CTX


/** @defgroup SeCtx Context Manager
    @ingroup BareMetal

    SeCtx lets you write sequential code for an event-driven system,
    including a bare-metal device without an RTOS. It saves and restores the
    stack with the standard C functions setjmp and longjmp.

    \if SharkSslDoc
    See [Bare Metal Systems](@ref BareMetal) for an introduction.
    \else
    See [Bare Metal Systems](../../shark/group__BareMetal.html) for an introduction.
    \endif

@{
*/




#include <setjmp.h>
#include <TargConfig.h>

#ifdef __cplusplus
extern "C" {
#endif

struct SeCtx;

/** The task/thread entry point */
typedef void (*SeCtxTask)(struct SeCtx* ctx);

/** SeCtx structure: See [Context Manager](@ref SeCtx) and
    [Bare Metal Systems](@ref BareMetal) for details.
 */
typedef struct SeCtx
{
   jmp_buf savedContext;
#ifndef NDEBUG
   U32 magic1;
#endif
   jmp_buf startContext;
#ifndef NDEBUG
   U32 magic2;
#endif
   SeCtxTask task;
   U8* stackTop;
   void* stackBuf;
#ifndef NDEBUG
   U8* currentStack;
#endif
   U32 timeout;
   U32 startTime;
   U16 stackBufLen;
   U8 hasContext;
   U8 ready;
#ifdef SECTX_EX
   SECTX_EX;
#endif
} SeCtx;

#define SeCtx_setStackTop(o, stackMark) \
  (*(stackMark)=1,(o)->stackTop=stackMark,setjmp((o)->startContext))

#ifdef DYNAMIC_SE_CTX
void SeCtx_constructor(SeCtx* o,SeCtxTask t);
/** Release the stack buffer owned by a dynamic context.
 * \param o Required initialized context that is no longer running
 * or scheduled. The context storage itself remains caller-owned.
 */
void SeCtx_destructor(SeCtx* o);
#else


/** Create a Context Manager instance.
    \param o uninitialized data of size sizeof(SeCtx).
    \param t the task/thread to call
    \param buf Buffer that holds the stack when control returns to the event
    loop.
    \param bufLen buffer length.
    \sa SeCtx_panic
 */
void SeCtx_constructor(SeCtx* o, SeCtxTask t, void* buf, int bufLen);
/** No operation for a context using a caller-supplied static stack buffer.
 * \param o Initialized context. Retire it from the scheduler before
 * releasing its caller-owned storage. With DYNAMIC_SE_CTX, this name is a
 * function that releases the dynamically allocated stack buffer.
 */
#define SeCtx_destructor(o)
#endif

void SeCtx_save(SeCtx* o); 

void SeCtx_restore(SeCtx* o);

/** Implement this callback to handle stack allocation failures or a buffer
    that is too small.
    @param o The affected context, or NULL for a dynamic stack request over
    40 KiB.
    @param size Required stack-save size in bytes.
 */
void SeCtx_panic(SeCtx* o, U32 size);

/** @} */ /* end group SeCtx */

#ifdef __cplusplus
}
#endif

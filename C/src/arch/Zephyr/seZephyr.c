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
 *   $Id: seZephyr.c 7039 2026-11-30 20:47:43Z wini $
 *
 *   COPYRIGHT:  Real Time Logic LLC, 2026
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
#include "selib.h"
#include <zephyr/net/socket.h>
#include <zephyr/posix/fcntl.h>
#include <zephyr/sys/printk.h>
#include <errno.h>
#include <stdio.h>

void _xprintf(const char* fmt, ...)
{
   va_list args;
   va_start(args, fmt);
   vprintk(fmt, args);
   va_end(args);
}

U32 getMilliSec(void)
{
   return k_uptime_get_32();
}

static int waitSocket(int sock, short events, U32 timeout)
{
   struct zsock_pollfd pfd = { .fd = sock, .events = events };
   int rc;
   int64_t deadline = k_uptime_get() + timeout;
   do
   {
      int wait = timeout == INFINITE_TMO ? -1 :
         (int)MAX(0, deadline - k_uptime_get());
      rc = zsock_poll(&pfd, 1, wait);
   } while (rc < 0 && errno == EINTR);
   return rc;
}

int se_connect(SOCKET* sock, const char* address, U16 port)
{
   struct zsock_addrinfo hints = { .ai_family = AF_INET,
      .ai_socktype = SOCK_STREAM };
   struct zsock_addrinfo *result, *p;
   char service[6];
   int rc = -3;
   *sock = -1;
   snprintf(service, sizeof(service), "%u", port);
   if (zsock_getaddrinfo(address, service, &hints, &result))
      return -2;
   for (p = result; p; p = p->ai_next)
   {
      int fd = zsock_socket(p->ai_family, p->ai_socktype, p->ai_protocol);
      int error = 0;
      socklen_t errorLen = sizeof(error);
      struct zsock_timeval tmo = { .tv_sec = 10 };
      if (fd < 0)
      {
         rc = -1;
         continue;
      }
      if (zsock_fcntl(fd, F_SETFL, O_NONBLOCK) < 0)
         goto closeSocket;
      if (zsock_connect(fd, p->ai_addr, p->ai_addrlen) < 0)
      {
         if (errno != EINPROGRESS || waitSocket(fd, ZSOCK_POLLOUT, 5000) <= 0 ||
             zsock_getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &errorLen) || error)
            goto closeSocket;
      }
      if (zsock_fcntl(fd, F_SETFL, 0) < 0 ||
          zsock_setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tmo, sizeof(tmo)))
         goto closeSocket;
      *sock = fd;
      rc = 0;
      break;
   closeSocket:
      xprintf(("Socket connection to %s:%u failed: errno=%d\n", address, port, errno));
      zsock_close(fd);
   }
   zsock_freeaddrinfo(result);
   return rc;
}

void se_close(SOCKET* sock)
{
   if (*sock >= 0)
      zsock_close(*sock);
   *sock = -1;
}

int se_sockValid(SOCKET* sock)
{
   return *sock >= 0;
}

S32 se_send(SOCKET* sock, const void* buf, U32 len)
{
   int rc;
   do
   {
      rc = zsock_send(*sock, buf, len, 0);
   } while (rc < 0 && errno == EINTR);
   return rc;
}

S32 se_recv(SOCKET* sock, void* buf, U32 len, U32 timeout)
{
   int rc = waitSocket(*sock, ZSOCK_POLLIN, timeout);
   if (rc <= 0)
      return rc;
   do
   {
      rc = zsock_recv(*sock, buf, len, 0);
   } while (rc < 0 && errno == EINTR);
   return rc > 0 ? rc : -1;
}

int se_bind(SOCKET* sock, U16 port)
{
   struct sockaddr_in addr = { .sin_family = AF_INET,
      .sin_port = htons(port), .sin_addr.s_addr = INADDR_ANY };
   *sock = zsock_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
   if (*sock < 0)
      return -1;
   if (zsock_bind(*sock, (struct sockaddr*)&addr, sizeof(addr)) ||
       zsock_listen(*sock, 4))
   {
      se_close(sock);
      return -3;
   }
   return 0;
}

int se_accept(SOCKET** listenSock, U32 timeout, SOCKET** outSock)
{
   int rc = waitSocket(**listenSock, ZSOCK_POLLIN, timeout);
   **outSock = -1;
   if (rc <= 0)
      return rc;
   **outSock = zsock_accept(**listenSock, NULL, NULL);
   return **outSock < 0 ? -1 : 1;
}

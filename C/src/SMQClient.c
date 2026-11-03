/**
 *     ____             _________                __                _
 *    / __ \___  ____ _/ /_  __(_)___ ___  ___  / /   ____  ____ _(_)____
 *   / /_/ / _ \/ __ `/ / / / / / __ `__ \/ _ \/ /   / __ \/ __ `/ / ___/
 *  / _, _/  __/ /_/ / / / / / / / / / / /  __/ /___/ /_/ / /_/ / / /__
 * /_/ |_|\___/\__,_/_/ /_/ /_/_/ /_/ /_/\___/_____/\____/\__, /_/\___/
 *                                                       /____/
 *
 ****************************************************************************
 *   PROGRAM MODULE
 *
 *   $Id: SMQClient.c 6686 2026-10-29 23:59:57Z wini $
 *
 *   COPYRIGHT:  Real Time Logic LLC, 2014 - 2026
 *
 *   This software is copyrighted by and is the sole property of Real
 *   Time Logic LLC.  All rights, title, ownership, or other interests in
 *   the software remain the property of Real Time Logic LLC.  This
 *   software may only be used in accordance with the terms and
 *   conditions stipulated in the corresponding license agreement under
 *   which the software has been supplied.  Any unauthorized use,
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
 * SMQ C library:
 *  https://realtimelogic.com/ba/doc/en/C/reference/html/group__SMQClient.html
 */


#include "SMQ.h"
#include <ctype.h>
#include <limits.h>

#define MSG_INIT         1
#define MSG_CONNECT      2
#define MSG_CONNACK      3
#define MSG_SUBSCRIBE    4
#define MSG_SUBACK       5
#define MSG_CREATE       6
#define MSG_CREATEACK    7
#define MSG_PUBLISH      8
#define MSG_UNSUBSCRIBE  9
#define MSG_DISCONNECT   11
#define MSG_PING         12
#define MSG_PONG         13
#define MSG_OBSERVE      14
#define MSG_UNOBSERVE    15
#define MSG_CHANGE       16
#define MSG_CREATESUB    17
#define MSG_CREATESUBACK 18
#define MSG_PUBFRAG      19



#define SMQ_S_VERSION 1
#define SMQ_C_VERSION 2

/* Convert native integer bytes to/from network order without relying on
   port-specific byte-order macros. */
static void
netConvU16(U8* out, const U8* in)
{
   const U16 one = 1;
   if(*(const U8*)&one) { out[0] = in[1]; out[1] = in[0]; }
   else { out[0] = in[0]; out[1] = in[1]; }
}
static void
netConvU32(U8* out, const U8* in)
{
   const U16 one = 1;
   if(*(const U8*)&one)
   {
      out[0] = in[3]; out[1] = in[2]; out[2] = in[1]; out[3] = in[0];
   }
   else memcpy(out, in, 4);
}

#define SMQ_resetRB(o) ((o)->rBufIx=0, (o)->recvPending=0)
#ifdef SMQ_ENABLE_SENDBUF
#define SMQ_resetSB(o) (o)->sBufIx=0
#define SMQSBufIx(o) o->sBufIx
#define SMQSBuf(o) o->sBuf
#else
#define SMQ_resetSB SMQ_resetRB
#define SMQSBufIx(o) o->rBufIx
#define SMQSBuf(o) o->buf
#endif

static int
SMQ_recv(SMQ* o, U8* buf, int len)
{
#ifndef SMQ_ENABLE_SENDBUF
   o->inRecv=TRUE;
#endif
   len = se_recv(&o->sock, buf, len, o->rBufIx ? INFINITE_TMO : o->timeout);
#ifndef SMQ_ENABLE_SENDBUF
   o->inRecv=FALSE;
#endif
   if(len == 0 && o->rBufIx) o->recvPending=TRUE;
   return len;
}

#ifdef SMQ_ENABLE_SENDBUF
#define SMQ_sendBlocked(o) 0
#else
#define SMQ_sendBlocked(o) ((o)->recvPending)
#endif

/* Reads and stores the 3 frame header bytes (len:2 & msg:1) in the buffer.
   Returns zero on success and a value (error code) less than zero on error
 */
static int
SMQ_readFrameHeader(SMQ* o)
{
   int x;
   if(o->bufLen < 3) return o->status = SMQE_BUF_OVERFLOW;
   while(o->rBufIx < 3)
   {
      int remaining = 3 - o->rBufIx;
      x = SMQ_recv(o, o->buf + o->rBufIx, remaining);
      if(x <= 0) return o->status = x == 0 ? SMQ_TIMEOUT : x;
      if(x > remaining) return o->status = SMQE_PROTOCOL_ERROR;
      o->rBufIx += (U16)x;
   }
   netConvU16((U8*)&o->frameLen, o->buf);
   return 0;
}



/* Reads a complete frame.
   Designed to be used by control frames.

   Returns Frame Len (FL) on success and a value (error code) less
   than zero on error.
*/
static int
SMQ_readFrame(SMQ* o, int hasFH)
{
   int x;
   if(!hasFH && SMQ_readFrameHeader(o)) return o->status;
   if(o->frameLen < 3) return o->status = SMQE_PROTOCOL_ERROR;
   if(o->frameLen > o->bufLen || o->rBufIx > o->frameLen)
      return o->status = SMQE_BUF_OVERFLOW;
   while(o->rBufIx < o->frameLen)
   {
      int remaining = o->frameLen - o->rBufIx;
      x = SMQ_recv(o, o->buf + o->rBufIx, remaining);
      if(x <= 0) return o->status = x == 0 ? SMQ_TIMEOUT : x;
      if(x > remaining) return o->status = SMQE_PROTOCOL_ERROR;
      o->rBufIx += (U16)x;
   }
   SMQ_resetRB(o);
   return 0;
}


static int
SMQ_readData(SMQ* o, U16 size)
{
   int x;
   if(size > o->bufLen || o->rBufIx > size)
      return o->status = SMQE_BUF_OVERFLOW;
   while(o->rBufIx < size)
   {
      int remaining = size - o->rBufIx;
      x = SMQ_recv(o, o->buf + o->rBufIx, remaining);
      if(x <= 0) return o->status = x == 0 ? SMQ_TIMEOUT : x;
      if(x > remaining) return o->status = SMQE_PROTOCOL_ERROR;
      o->rBufIx += (U16)x;
   }
   return o->rBufIx;
}



static int
SMQ_sendAll(SMQ* o, const void* data, int len)
{
   const U8* ptr = (const U8*)data;
   while(len > 0)
   {
      int x = se_send(&o->sock, ptr, (U32)len);
      if(x <= 0 || x > len)
      {
         se_close(&o->sock);
         return o->status = x < 0 ? x : -1;
      }
      ptr += x;
      len -= x;
   }
   return 0;
}


static int
SMQ_flushb(SMQ* o)
{
   if(SMQSBufIx(o))
   {
      int x = SMQ_sendAll(o, SMQSBuf(o), SMQSBufIx(o));
      SMQ_resetSB(o);
      if(x < 0)
      {
         o->status = x;
         return x;
      }
   }
   return 0;
}



static int
SMQ_putb(SMQ* o, const void* data, int len)
{
   if(len < 0)
   {
      size_t n = strlen((const char*)data);
      if(n > INT_MAX) return o->status = SMQE_BUF_OVERFLOW;
      len = (int)n;
   }
   if(len > o->bufLen - SMQSBufIx(o))
      return o->status = SMQE_BUF_OVERFLOW;
   if(len) memcpy(SMQSBuf(o) + SMQSBufIx(o), data, len);
   SMQSBufIx(o) += (U16)len;
   return 0;
}



static int
SMQ_writeb(SMQ* o, const void* data, int len)
{
   if(len < 0)
   {
      size_t n = strlen((const char*)data);
      if(n > INT_MAX) return o->status = SMQE_BUF_OVERFLOW;
      len = (int)n;
   }
   if(len > o->bufLen - SMQSBufIx(o))
   {
      if(SMQ_flushb(o)) return o->status;
      if(o->bufLen <= 20 || len >= o->bufLen - 20)
      {
         return SMQ_sendAll(o, data, len);
      }
   }
   if(len) memcpy(SMQSBuf(o) + SMQSBufIx(o), data, len);
   SMQSBufIx(o) += (U16)len;
   return 0;
}


void
SMQ_constructor(SMQ* o, U8* buf, U16 bufLen)
{
   memset(o, 0, sizeof(SMQ));
   SOCKET_constructor(&o->sock, 0);
   o->buf = buf;
#ifdef SMQ_ENABLE_SENDBUF
   bufLen = bufLen / 2;
   o->sBuf = buf+bufLen;
#endif
   o->bufLen = bufLen;
   o->timeout = 60 * 1000;
   o->pingTmo = 20 * 60 * 1000;
}


int
SMQ_init(SMQ* o, const char* url, U32* rnd)
{
   int x;
   const char* path;
   const char* eohn; /* End Of Hostname */
   U16 portNo=0;
   SMQ_resetRB(o);
   o->bytesRead = 0;
   o->frameLen = 0;
   o->status = 0;
   if( ! strncmp("http://",url,7) )
      url+=7;
   else if( ! strncmp("https:", url, 6) )
      return SMQE_INVALID_URL;
   path=strchr(url, '/');
   if(!path)
      path = url+strlen(url);
   eohn = path;
   {
      const char* ptr;
      for(ptr = url; ptr < path && *ptr != ':'; ptr++);
      if(ptr < path)
      {
         unsigned int port = 0;
         eohn = ptr++;
         if(ptr == path) return o->status = SMQE_INVALID_URL;
         for(; ptr < path; ptr++)
         {
            if(!ISDIGIT((unsigned char)*ptr) || port > 6553 ||
               (port == 6553 && *ptr > '5'))
               return o->status = SMQE_INVALID_URL;
            port = port * 10 + (*ptr - '0');
         }
         if(!port) return o->status = SMQE_INVALID_URL;
         portNo = (U16)port;
      }
      else portNo = 80;
   }
   if(eohn == url) return o->status = SMQE_INVALID_URL;
   /* Write hostname */

   SMQ_resetSB(o);
   if((size_t)(eohn-url) >= o->bufLen)
      return o->status = SMQE_BUF_OVERFLOW;
   SMQSBufIx(o) = (U16)(eohn-url);
   memcpy(SMQSBuf(o), url, SMQSBufIx(o)); 
   SMQSBuf(o)[SMQSBufIx(o)]=0;

   /* connect to 'hostname' */
   if( (x = se_connect(&o->sock, (char*)SMQSBuf(o), portNo)) != 0 )
      return o->status = x;

   /* Send HTTP header. Host is included for multihomed servers */
   SMQ_resetSB(o);
   if(SMQ_writeb(o, SMQSTR("GET ")) ||
      (*path == 0 ? SMQ_writeb(o, "/", -1) : SMQ_writeb(o, path, -1)) ||
      SMQ_writeb(o,SMQSTR(" HTTP/1.0\r\nHost: ")) ||
      SMQ_writeb(o, url, (int)(eohn-url)) ||
      SMQ_writeb(o, SMQSTR("\r\nSimpleMQ: 1\r\n")) ||
      SMQ_writeb(o, SMQSTR("User-Agent: SimpleMQ/1\r\n\r\n")) ||
      SMQ_flushb(o))
   {
      return o->status;
   }

   /* Get the Init message */
   if(SMQ_readFrame(o, FALSE)) return o->status;
   if(o->frameLen < 11 || o->buf[2] != MSG_INIT || o->buf[3] != SMQ_S_VERSION)
      return o->status=SMQE_PROTOCOL_ERROR;
   if(rnd)
      netConvU32((U8*)rnd,o->buf+4);
   memmove(o->buf, o->buf+8, o->frameLen-8);
   o->buf[o->frameLen-8]=0;
   return 0;
}



int
SMQ_connect(SMQ* o, const char* uid, int uidLen, const char* credentials,
            U8 credLen, const char* info, int infoLen)
{
   U8 response;
   int remaining;
   if(SMQ_sendBlocked(o)) return o->status = SMQE_PROTOCOL_ERROR;
   if(!uid || uidLen < 1 || uidLen > 255 || infoLen < 0 ||
      (credLen && !credentials) || (infoLen && !info))
      return o->status = SMQE_PROTOCOL_ERROR;
   remaining = (int)o->bufLen - 8 - uidLen - credLen;
   if(remaining < 0 || infoLen > remaining)
      return o->status = SMQE_BUF_OVERFLOW;
   SMQSBufIx(o) = 2;
   SMQSBuf(o)[SMQSBufIx(o)++] = MSG_CONNECT;
   SMQSBuf(o)[SMQSBufIx(o)++] = SMQ_C_VERSION;
   SMQSBuf(o)[SMQSBufIx(o)++] = 0;
   SMQSBuf(o)[SMQSBufIx(o)++] = 0;
   SMQSBuf(o)[SMQSBufIx(o)++] = (U8)uidLen;
   if(SMQ_putb(o,uid,uidLen)) return o->status;
   SMQSBuf(o)[SMQSBufIx(o)++] = credLen;
   if(SMQ_putb(o,credentials,credLen) || SMQ_putb(o,info,infoLen))
      return o->status;
   netConvU16(SMQSBuf(o), (U8*)&SMQSBufIx(o)); /* Frame Len */
   if(SMQ_flushb(o)) return o->status;

   /* Get the response message Connack */
   if(SMQ_readFrame(o, FALSE)) return o->status;
   if(o->frameLen < 8 || o->buf[2] != MSG_CONNACK)
      return SMQE_PROTOCOL_ERROR;
   netConvU32((U8*)&o->clientTid, o->buf+4);
   response = o->buf[3];
   if(response != 0)
   {
      memmove(o->buf, o->buf+8, o->frameLen-8);
      o->buf[o->frameLen-8]=0;
   }
   else
      o->buf[0]=0; /* No error message */
   o->status = (int)response; /* OK or error code */
   return o->status;
}


void
SMQ_disconnect(SMQ* o)
{
   if(se_sockValid(&o->sock))
   {
      if(SMQ_sendBlocked(o) || o->bufLen < 3)
      {
         se_close(&o->sock);
         return;
      }
      SMQSBufIx(o) = 3;
      netConvU16(SMQSBuf(o), (U8*)&SMQSBufIx(o)); /* Frame Len */
      SMQSBuf(o)[2] = MSG_DISCONNECT;
      SMQ_flushb(o);
      se_close(&o->sock);
   }
}


void
SMQ_destructor(SMQ* o)
{
   if(se_sockValid(&o->sock)) se_close(&o->sock);
}

/* Send MSG_SUBSCRIBE, MSG_CREATE, or MSG_CREATESUB */
static int
SMQ_subOrCreate(SMQ* o,const char* topic,int msg)
{
   size_t len;
   if(SMQ_sendBlocked(o) || !topic) return o->status = SMQE_PROTOCOL_ERROR;
   len = strlen(topic);
   if( ! len ) return SMQE_PROTOCOL_ERROR;
   if(len > o->bufLen || len + 3 > o->bufLen)
      return o->status = SMQE_BUF_OVERFLOW;
   SMQSBufIx(o) = 2;
   SMQSBuf(o)[SMQSBufIx(o)++] = (U8)msg;
   if(SMQ_putb(o,topic,(int)len)) return o->status;
   netConvU16(SMQSBuf(o), (U8*)&SMQSBufIx(o)); /* Frame Len */
   return SMQ_flushb(o);
}


int
SMQ_subscribe(SMQ* o, const char* topic)
{
   return SMQ_subOrCreate(o,topic, MSG_SUBSCRIBE);
}


int
SMQ_create(SMQ* o, const char* topic)
{
   return SMQ_subOrCreate(o,topic,MSG_CREATE);
}


int
SMQ_createsub(SMQ* o, const char* topic)
{
   return SMQ_subOrCreate(o,topic,MSG_CREATESUB);
}


static int
SMQ_sendMsgWithTid(SMQ* o, int msgType, U32 tid)
{
   if(SMQ_sendBlocked(o)) return o->status = SMQE_PROTOCOL_ERROR;
   if(o->bufLen < 7) return o->status = SMQE_BUF_OVERFLOW;
   SMQSBufIx(o)=7;
   netConvU16(SMQSBuf(o), (U8*)&SMQSBufIx(o)); /* Frame Len */
   SMQSBuf(o)[2] = (U8)msgType;
   netConvU32(SMQSBuf(o)+3, (U8*)&tid);
   return SMQ_flushb(o) ? o->status : 0;
}


int
SMQ_unsubscribe(SMQ* o, U32 tid)
{
   return SMQ_sendMsgWithTid(o, MSG_UNSUBSCRIBE, tid);
}


int
SMQ_publish(SMQ* o, const void* data, int len, U32 tid, U32 subtid)
{
   U16 tlen;
   if(SMQ_sendBlocked(o) || len < 0 || len > 65520 || (len && !data))
      return o->status = SMQE_PROTOCOL_ERROR;
   tlen = (U16)(len + 15);
   if(tlen <= o->bufLen && ! o->inRecv)
   {
      netConvU16(SMQSBuf(o), (U8*)&tlen); /* Frame Len */
      SMQSBuf(o)[2] = MSG_PUBLISH;
      netConvU32(SMQSBuf(o)+3, (U8*)&tid);
      netConvU32(SMQSBuf(o)+7,(U8*)&o->clientTid);
      netConvU32(SMQSBuf(o)+11,(U8*)&subtid);
      SMQSBufIx(o) = 15;
      if(SMQ_writeb(o, data, len) || SMQ_flushb(o)) return o->status;
   }
   else
   {
      U8 buf[15];
      netConvU16(buf, (U8*)&tlen); /* Frame Len */
      buf[2] = MSG_PUBLISH;
      netConvU32(buf+3, (U8*)&tid);
      netConvU32(buf+7,(U8*)&o->clientTid);
      netConvU32(buf+11,(U8*)&subtid);
      o->status=SMQ_sendAll(o, buf, 15);
      if(o->status < 0) return o->status;
      o->status=SMQ_sendAll(o, data, len);
      if(o->status < 0) return o->status;
      o->status=0;
   }
   return 0;
}


int
SMQ_wrtstr(SMQ* o, const char* data)
{
   size_t len = strlen(data);
   if(len > INT_MAX) return o->status = SMQE_BUF_OVERFLOW;
   return SMQ_write(o,data,(int)len);
}


int
SMQ_write(SMQ* o,  const void* data, int len)
{
   U8* ptr = (U8*)data;
   if(o->inRecv || SMQ_sendBlocked(o) || len < 0 || (len && !data))
      return o->status = SMQE_PROTOCOL_ERROR;
   if(len && o->bufLen <= 15) return o->status = SMQE_BUF_OVERFLOW;
   while(len > 0)
   {
      int chunk,left;
      if(!SMQSBufIx(o))
         SMQSBufIx(o) = 15;
      left = o->bufLen - SMQSBufIx(o);
      chunk = len > left ? left : len;
      memcpy(SMQSBuf(o)+SMQSBufIx(o), ptr, chunk);
      ptr += chunk;
      len -= chunk;
      SMQSBufIx(o) += (U16)chunk;
      if(SMQSBufIx(o) >= o->bufLen && SMQ_pubflush(o, 0, 0))
         return o->status;
   }
   return 0;
}


int
SMQ_pubflush(SMQ* o, U32 tid, U32 subtid)
{
   if(SMQ_sendBlocked(o)) return o->status = SMQE_PROTOCOL_ERROR;
   if(o->bufLen < 15) return o->status = SMQE_BUF_OVERFLOW;
   if(!SMQSBufIx(o))
      SMQSBufIx(o) = 15;
   netConvU16(SMQSBuf(o), (U8*)&SMQSBufIx(o)); /* Frame Len */
   SMQSBuf(o)[2] = MSG_PUBFRAG;
   netConvU32(SMQSBuf(o)+3, (U8*)&tid);
   netConvU32(SMQSBuf(o)+7,(U8*)&o->clientTid);
   netConvU32(SMQSBuf(o)+11,(U8*)&subtid);
   o->status=SMQ_sendAll(o, SMQSBuf(o), SMQSBufIx(o));
   SMQ_resetSB(o);
   if(o->status < 0) return o->status;
   o->status=0;
   return 0;
}



int
SMQ_observe(SMQ* o, U32 tid)
{
   return SMQ_sendMsgWithTid(o, MSG_OBSERVE, tid);
}


int
SMQ_unobserve(SMQ* o, U32 tid)
{
   return SMQ_sendMsgWithTid(o, MSG_UNOBSERVE, tid);
}


int
SMQ_getMessage(SMQ* o, U8** msg)
{
   int x;

   if(o->bytesRead)
   {
      if(o->bytesRead < o->frameLen)
      {
         U16 size = o->frameLen - o->bytesRead;
         *msg = o->buf;
         x=SMQ_readData(o, size <= o->bufLen ? size : o->bufLen);
         if(x > 0)
         {
            SMQ_resetRB(o);
            o->bytesRead += (U16)x;
         }
         return x;
      }
      o->bytesRead = 0;
   }

  L_readMore:
   if(SMQ_readFrameHeader(o))
   {
      /* Timeout is not an error in between frames */
      if(o->status == SMQ_TIMEOUT)
      {
         if(o->pingTmoCounter >= 0)
         {
            o->pingTmoCounter += o->timeout;
            if(o->pingTmoCounter >= o->pingTmo && o->rBufIx == 0)
            {
               /* Use rec buffer for sending */
               o->pingTmoCounter = -10000; /* PONG tmo hard coded to 10 sec */
               o->rBufIx=3;
               netConvU16(o->buf, (U8*)&o->rBufIx); /* Frame Len */
               o->buf[2] = MSG_PING;
               x = SMQ_sendAll(o, o->buf, o->rBufIx);
               SMQ_resetRB(o);
               if(x < 0) return x;
               o->status = SMQ_TIMEOUT;
            }
         }
         else
         {
            o->pingTmoCounter += o->timeout;
            if(o->pingTmoCounter >= 0)
               return SMQE_PONGTIMEOUT;
         }
      }
      return o->status;
   }
   o->pingTmoCounter=0;
   switch(o->buf[2])
   {
      case MSG_DISCONNECT:
         if(SMQ_readFrame(o, TRUE))
            return o->status;
         else
         {
            memmove(o->buf, o->buf+3, o->frameLen-3);
            o->buf[o->frameLen-3]=0;
         }
         return SMQE_DISCONNECT;

      case MSG_CREATEACK:
      case MSG_CREATESUBACK:
      case MSG_SUBACK:
         if(SMQ_readFrame(o, TRUE)) return o->status;
         if(o->frameLen < 9) return SMQE_PROTOCOL_ERROR;
         if(msg) *msg = o->buf; /* topic name */
         if(o->buf[3]) /* Denied */
         {
            o->ptid=0;
            o->status = -1;
         }
         else
         {
            netConvU32((U8*)&o->ptid, o->buf+4);
            o->status = 0;
         }
         switch(o->buf[2])
         {
            case MSG_CREATEACK:    x = SMQ_CREATEACK;    break;
            case MSG_CREATESUBACK: x = SMQ_CREATESUBACK; break;
            default: x = SMQ_SUBACK;
         }
         memmove(o->buf, o->buf+8, o->frameLen-8);
         o->buf[o->frameLen-8]=0;
         return x;

      case MSG_PUBLISH:
         if(o->frameLen < 15) return SMQE_PROTOCOL_ERROR;
         if(o->bufLen < 15) return SMQE_BUF_OVERFLOW;
         x=SMQ_readData(o, o->frameLen <= o->bufLen ? o->frameLen : o->bufLen);
         if(x > 0)
         {
            o->bytesRead = (U16)x;
            SMQ_resetRB(o);
            netConvU32((U8*)&o->tid, o->buf+3);
            netConvU32((U8*)&o->ptid, o->buf+7);
            netConvU32((U8*)&o->subtid, o->buf+11);
            *msg = o->buf + 15;
            return o->bytesRead - 15;
         }
         return x < 0 ? x : -1;

      case MSG_PING:
      case MSG_PONG:
         if(o->frameLen != 3) return SMQE_PROTOCOL_ERROR;
         if(o->buf[2] == MSG_PING)
         {  /* Use rec buffer for sending */
            o->buf[2] = MSG_PONG;
            o->status=SMQ_sendAll(o, o->buf, 3);
            SMQ_resetRB(o);
            if(o->status < 0) return o->status;
         }
         SMQ_resetRB(o);
         goto L_readMore;

      case MSG_CHANGE:
         if(o->frameLen != 11) return SMQE_PROTOCOL_ERROR;
         if(SMQ_readFrame(o, TRUE)) return o->status;
            netConvU32((U8*)&o->ptid, o->buf+7);
            o->status = (int)o->ptid;
            netConvU32((U8*)&o->ptid, o->buf+3);
            return SMQ_SUBCHANGE;

      default:
         return SMQE_PROTOCOL_ERROR;
   }
}

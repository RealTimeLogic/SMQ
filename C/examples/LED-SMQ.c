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
 *   $Id: LED-SMQ.c 7050 2026-12-01 19:13:16Z wini $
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

/*
 * Connect a device to an SMQ broker and exchange browser commands and LED
 * events.
 * Learn device registration, topic/subtopic IDs and routing replies to one
 * browser or all subscribers. Host builds use led-host-sim.ch; boards
 * implement ledctrl.h. Configure trust and replace demonstration entropy for
 * a product.
 * Build and browser walkthrough: examples/doc/smq-led.md.
 */

#include "SMQ.h"
#ifdef SMQ_SEC
#include "ExampleRng.h"
#endif
#define SMQ_DOMAIN "simplemq.com"
#ifdef SMQ_SEC
#define SMQ_PROTOCOL "https://"
#else
#define SMQ_PROTOCOL "http://"
#endif
/* The broker complete URL: http(s)://domain/smq.lsp */
#define SMQ_URL SMQ_PROTOCOL SMQ_DOMAIN "/smq.lsp"

#include <ctype.h>
#include <stdlib.h>
#include <stddef.h>
#include "ledctrl.h"

/*                   sharkSslCAList (Ref-CA)

The data from the include file below is a CA (Certificate Authority)
Root Certificate. The CA enables SharkSSL and this example to verify the identity of
the broker. We include data for only one CA in this example
since only the signer of simplemq.com's certificate is required
for validation in this example. See the "certcheck" example for how to
validate any type of certificate and for more options on how to store
certificates, in addition to embedding the CA as it is done in this
example.

The Certification Authority (CA) Root Certificate was
converted to 'sharkSslCAList' as follows:
SharkSSLParseCAList CA_RTL_EC_256.pem > CA_RTL_EC_256.h

An introduction to certificate management can be found here:
https://goo.gl/rjdQjg

The SMQ broker at simplemq.com uses an RSA certificate for browsers
and an ECC certificate for devices. See the following tutorial for
details:
https://realtimelogic.com/ba/doc/en/C/shark/certmngmtIoT.html

*/
#ifdef SMQ_SEC
#include <SharkSslCrypto.h>
#include "certificates/CA_RTL_EC_256.h"
#endif


/****************************************************************************
 **************************-----------------------***************************
 **************************| BOARD SPECIFIC CODE |***************************
 **************************-----------------------***************************
 ****************************************************************************/

/* The macro HOST_PLATFORM should be set if you are running the example
   on Windows or Linux. The code below provides a simulated "host" environment. 
*/
#if HOST_PLATFORM

/* Include the simulated LED environment/functions */
#include "led-host-sim.ch"

static const char* simpleMqUrl=SMQ_URL; /* Default broker; host arguments can override it. */

/* Enable simulated temperature */
#ifndef ENABLE_TEMP
#define ENABLE_TEMP
#endif

/* This example can optionally connect via a SOCKS5 or HTTP proxy.
   See proxy.ch
*/
#ifdef ENABLE_PROXY
static Proxy proxy;
/*
 * Parse the host proxy option and construct the shared proxy descriptor. The
 * copied option storage stays allocated because the descriptor refers to its
 * strings. Invalid syntax terminates through printUsage().
 */
static void extractProxyArgs(const char* arg)
{
   char* ptr = strdup(arg);
   const char* proxyName = ptr;
   ptr = strchr(ptr,':');
   if(ptr)
   {
      const char*  port;
      *ptr = 0;
      port = ++ptr;
      ptr = strchr(ptr,':');
      if(ptr)
      {
         const char* proxyUserPass=0;
         int socks=FALSE;
         int portNo;
         *ptr++ = 0;
         portNo = atoi(port);
         if(strncmp(ptr,"https",5))
         {
            if(strncmp(ptr,"socks",5))
               printUsage();
            socks=TRUE;
         }
         ptr = strchr(ptr,':');
         if(ptr)
            proxyUserPass=ptr+1;
         Proxy_constructor(&proxy,proxyName,(U16)portNo,proxyUserPass,socks);
         printf("Using %s proxy %s:%d\n",
                socks ? "SOCKS" : "HTTPS",
                proxyName,
                portNo);
         return;
      }
   }
   printUsage();
}
#else /* ENABLE_PROXY */
#define extractProxyArgs(arg) printUsage()
#endif  /*
 * Show the host broker/proxy options and stop after an invalid command line.
 * This prevents an incomplete configuration from falling through to the
 * connection loop.
 */
static void  printUsage(void)
{
   printf("m2m-led [-bURL]");
#ifdef ENABLE_PROXY
   printf(" [-pname:port:https:socks[:username:password]]");
#endif
   printf("\n");
   exit(1);
}



/*
 * Parse optional broker and proxy settings, initialize host networking and
 * run the simulated device. A board supplies its own startup and LED
 * callbacks instead of this host entry point.
 */
int main(int argc, char* argv[])
{
   int i;
#ifdef _WIN32
   WSADATA wsaData;
   /* Windows specific: Start winsock library */
    WSAStartup(MAKEWORD(1,1), &wsaData);
#endif

   printf("%sEnter %s -? for information on optional arguments.\n\n",
#ifdef SMQ_SEC
          "SharkMQ/SharkSSL SMQ LED Demo.\n"
#else
          "SMQ LED Demo.\n"
#endif
          "Copyright (c) 2026 Real Time Logic.\n",
          argv[0]);

   for(i=1 ; i < argc ; i++)
   {
      char* ptr = argv[i];
      if(*ptr++ == '-')
      {
         switch(*ptr)
         {
            case 'b':
               simpleMqUrl = ++ptr;
               xprintf(("Overriding broker URL\n\tfrom %s\n\tto %s\n%s\n\n",
                        SMQ_URL,simpleMqUrl,
                        "Note: error messages will include original "
                        "broker name"));
               break;

            case 'p':
               extractProxyArgs(++ptr);
               break;
                  
            default:
               printUsage();
         }
      }
      else
         printUsage();
   }
   if(!simpleMqUrl)
      simpleMqUrl = SMQ_URL;
   mainTask(0);
   printf("Press return key to exit\n");
   getchar();
   return 0;
}

/* This example can optionally connect via a SOCKS5 or HTTP proxy.
   See proxy.ch
*/
#ifdef ENABLE_PROXY
/*
 * Attach the configured proxy descriptor to the SMQ client when a proxy was
 * selected. Keep the descriptor and its strings alive for connection
 * attempts.
 */
static void setProxy(SharkMQ* smq)
{
   if(proxy.connect)
      SharkMQ_setProxy(smq, &proxy);
}
#else
#define setProxy(x)
#endif
#else /* HOST_PLATFORM */
#define setProxy(x)
#endif /* HOST_PLATFORM */




/****************************************************************************
 **************************----------------------****************************
 **************************| GENERIC CODE BELOW |****************************
 **************************----------------------****************************
 ****************************************************************************/

/*
 * Map a supported LED color to the text used in device-description JSON. The
 * returned string is static storage and must not be freed.
 */
static const char*
ledType2String(LedColor t)
{
   switch(t)
   {
      case LedColor_red: return "red";
      case LedColor_yellow: return "yellow";
      case LedColor_green: return "green";
      case LedColor_blue: return "blue";
   }
   baAssert(0);
   return "";
}


/*
 * Publish device metadata and current LED states so browsers can build their
 * controls. Send to the supplied topic/subtopic and return the publish-flush
 * status. Strings are inserted directly into JSON here; use JSON escaping for
 * arbitrary device or LED names.
 */
static int
sendDevInfo(SharkMQ* smq, const char* ipaddr, U32 tid, U32 subtid)
{
   int i, ledLen;
   char buf[11];
   char *ptr;
   int val;
   const LedInfo* linfo = getLedInfo(&ledLen);

   SharkMQ_wrtstr(smq, "{\"ipaddr\":\"");
   SharkMQ_wrtstr(smq, ipaddr);
   SharkMQ_wrtstr(smq, "\",\"devname\":\"");
   SharkMQ_wrtstr(smq, getDevName());
   SharkMQ_wrtstr(smq, "\",\"leds\":[");

   /* Write JSON:
     {
        "id": number,
        "name": string,
        "color": string,
        "on": boolean
     }
   */
   for(i = 0 ; i < ledLen ; i++)
   {
      ptr = &buf[(sizeof buf) - 1];
      val = linfo[i].id;
      *ptr = 0; 
      if(i != 0)
         SharkMQ_wrtstr(smq,",");
      SharkMQ_wrtstr(smq, "{\"id\":");
      do { /* convert number to string */
         int r = val % 10U;
         val /= 10U;
         *--ptr = (char)('0' + r);
      } while (val && ptr > buf); 
      SharkMQ_wrtstr(smq, ptr); /* number converted to string */
      SharkMQ_wrtstr(smq, ",\"name\":\"");
      SharkMQ_wrtstr(smq, linfo[i].name);
      SharkMQ_wrtstr(smq, "\",\"color\":\"");
      SharkMQ_wrtstr(smq, ledType2String(linfo[i].color));
      SharkMQ_wrtstr(smq, "\",\"on\":");
      SharkMQ_wrtstr(smq, getLedState(linfo[i].id)?"true":"false");
      SharkMQ_wrtstr(smq, "}");
   }
#ifdef ENABLE_TEMP
   SharkMQ_wrtstr(smq, "],\"temp\":");
   ptr = &buf[(sizeof buf) - 1];
   *ptr = 0; 
   val = getTemp();
   if(val < 0)
   {
      val = -val;
      i=TRUE;
   }
   else
      i=FALSE;
   do { /* convert number to string */
      int r = val % 10U;
      val /= 10U;
      *--ptr = (char)('0' + r);
   } while (val && ptr > buf);
   if(i)
      *--ptr='-';
   SharkMQ_wrtstr(smq, ptr); /* number converted to string */
   SharkMQ_wrtstr(smq, "}");
#else
   SharkMQ_wrtstr(smq, "]}");
#endif
   return SharkMQ_pubflush(smq,tid,subtid);
}

/*
 * Write SHA-256(password || nonce) into sha2Digest using the nonce byte order
 * shown below. This illustrates a broker-agreed challenge response; the
 * supplied password is public demonstration data, not a provisioned device
 * secret.
 */
void calculateSaltedPassword(U32 nonce, U8 sha2Digest[SHARKSSL_SHA256_HASH_LEN])
{
   /* The device secret */
   const char password[]="qwerty";

   SharkSslSha256Ctx ctx;
   U8 nonceData[4];
   SharkSslSha256Ctx_constructor(&ctx);
   /* Add salt (aka nonce) value provided by server and generate the salted
    * password hash.
    */
   nonceData[0] = (U8)nonce;
   nonceData[1] = (U8)(nonce >> 8);
   nonceData[2] = (U8)(nonce >> 16);
   nonceData[3] = (U8)(nonce >> 24);
   SharkSslSha256Ctx_append(&ctx, (const U8*)password, (U32)(sizeof(password)-1));
   SharkSslSha256Ctx_append(&ctx, nonceData, 4);
   SharkSslSha256Ctx_finish(&ctx, sha2Digest);
}


/*
 * Connect and register this device, obtain topic IDs, then exchange browser
 * commands and local LED events. Zero lets the caller reconnect; a nonzero
 * result stops its retry loop. Topic IDs belong to this broker session and
 * are obtained again after reconnecting.
 */
static int
m2mled(SharkMQ* smq, SharkSslCon* scon,
       const char* smqUniqueId, int smqUniqueIdLen)
{
   U32 displayTid=0;    /* Topic ID (Tid) for "/m2m/led/display" */
   U32 ledSubTid=0;     /* Sub Topic ID for "led" */
   U32 deviceTid=0;     /* Tid for "/m2m/led/device" */
   U32 devInfoSubTid=0; /* Sub Topic ID for "devinfo" */
#ifdef ENABLE_TEMP
   U32 tempTid=0;       /* Tid for "/m2m/temp" */
   S16 temperature = (S16)getTemp(); /* current temperature */
#endif
   char ipaddr[16];
   U32 nonce; /* Sent by server and received when SharkMQ_init() returns */
   /* See comment in function calculateSaltedPassword() */
   U8 sha2Digest[SHARKSSL_SHA256_HASH_LEN];

/* We make it possible to override the URL at the command prompt when
 * in simulation mode.
 */
#if HOST_PLATFORM
   const char* str=simpleMqUrl;
#else
   const char* str=SMQ_URL;
#endif
#ifndef SMQ_SEC
   (void)scon;
#endif

   xprintf(("Connecting to %s\n", str));
   smq->timeout = 3000; /* Bail out if the connection takes this long */
   setProgramStatus(ProgramStatus_Connecting);
   if(SharkMQ_init(smq, scon, str, &nonce) < 0)
   {
      xprintf(("Cannot establish connection, status: %d\n", smq->status));
      switch(smq->status)
      {
         case -1:
            str="Socket error!";
            setProgramStatus(ProgramStatus_SocketError);
            break;
         case -2:
            str="Cannot resolve IP address for " SMQ_DOMAIN ".";
            setProgramStatus(ProgramStatus_DnsError);
            break;
         case SMQE_INVALID_URL:
            str="Invalid URL.";
            setProgramStatus(ProgramStatus_ConnectionError);
            break;

#ifdef ENABLE_SOCKS_PROXY
         case E_PROXY_AUTH: str="E_PROXY_AUTH"; break;
         case E_PROXY_GENERAL: str="E_PROXY_GENERAL"; break;
         case E_PROXY_NOT_ALLOWED: str="E_PROXY_NOT_ALLOWED"; break;
         case E_PROXY_NETWORK: str="E_PROXY_NETWORK"; break;
         case E_PROXY_HOST: str="E_PROXY_HOST"; break;
         case E_PROXY_REFUSED: str="E_PROXY_REFUSED"; break;
         case E_PROXY_TTL: str="E_PROXY_TTL"; break;
         case E_PROXY_COMMAND_NOT_SUP: str="E_PROXY_COMMAND_NOT_SUP"; break;
         case E_PROXY_ADDRESS_NOT_SUP: str="E_PROXY_ADDRESS_NOT_SUP"; break;
         case E_PROXY_NOT_COMPATIBLE: str="E_PROXY_NOT_COMPATIBLE"; break;
         case E_PROXY_UNKNOWN: str="E_PROXY_UNKNOWN"; break;
         case E_PROXY_CLOSED: str="E_PROXY_CLOSED"; break;
         case E_PROXY_CANNOTCONNECT: str="E_PROXY_CANNOTCONNECT"; break;
#endif
         default:
            str="Cannot connect to " SMQ_DOMAIN ".";
            setProgramStatus(ProgramStatus_ConnectionError);
      }
      xprintf(("%s\n", str));
      /* Cannot reconnect if any of the following are true: */
      return
         smq->status==SMQE_BUF_OVERFLOW ||
         smq->status==SMQE_INVALID_URL ||
         smq->status <= -1000; /* Proxy error codes */
   }
#ifdef SMQ_SEC
#if SHARKSSL_CHECK_DATE
   else if(smq->status != SharkSslConTrust_CertCnDate)
#else
   else if (smq->status != SharkSslConTrust_CertCn)
#endif
   {
      setProgramStatus(ProgramStatus_CertificateNotTrustedError);
      xprintf(("%cRejected untrusted certificate from %s.\n",
               7,SMQ_DOMAIN));
      return 1;
   }
#endif

   /* Broker does not authenticate. See comment in calculateSaltedPassword. */
   calculateSaltedPassword(nonce, sha2Digest); /* Store pwd in sha2Digest */

   /* Copy the broker-supplied IP address before CONNECT reuses smq->buf.
    * The browser displays this copy in its device tab.
    */
   strncpy(ipaddr, (char*)smq->buf, 16);
   ipaddr[15]=0;
   {
      int status;
      const char* devName = getDevName();
      size_t devNameLen = strlen(devName);
#ifdef SMQ_SEC
      int attempt;
#endif
      if(devNameLen > 65535)
      {
         smq->status = SMQE_BUF_OVERFLOW;
         return 1;
      }
#ifdef SMQ_SEC
      /* A timeout is pending, not acceptance. Retry the wait at most twice;
       * SharkMQ_connect does not resend CONNECT while CONNACK is pending.
       */
      for(attempt = 0; attempt < 3; attempt++)
      {
         status = SharkMQ_connect(smq,
                      smqUniqueId, smqUniqueIdLen,
                      (char*)sha2Digest, sizeof(sha2Digest), /* credentials */
                      devName, (int)devNameLen,1420);
         if(status != SMQ_TIMEOUT) break;
      }
#else
      status = SharkMQ_connect(smq, smqUniqueId, smqUniqueIdLen,
                   (char*)sha2Digest, sizeof(sha2Digest),
                   devName, (int)devNameLen, 1420);
#endif
      if(status)
      {
         xprintf(("Connect failed, status: %d\n", status));
         return status == SMQE_BUF_OVERFLOW || status > 0;
      }
   }

   xprintf(("\nConnected to: %s\n"
            "Use a browser and navigate to this domain.\n\n",
            str));
   setProgramStatus(ProgramStatus_DeviceReady);

   /* Request broker to return a topic ID for "/m2m/led/device", the
    * topic where we publish the device capabilities as JSON data.
    * Topic names and IDs: https://realtimelogic.com/ba/doc/?url=SMQ.html#TopicNames
    */
   SharkMQ_create(smq, "/m2m/led/device");

#ifdef ENABLE_TEMP
   /* Request broker to return a topic ID for "/m2m/temp", the
    * topic where we publish the device temperature.
    */
   SharkMQ_create(smq, "/m2m/temp");
#endif

   /** Request broker to create two subtopic IDs. We use the
    * subtopic IDs to further refine the messages published to the
    * browser(s).
    * Subtopics: https://realtimelogic.com/ba/doc/?url=SMQ.html#SubTopics
    */
   SharkMQ_createsub(smq, "devinfo");
   SharkMQ_createsub(smq, "led");

   /* Subscribe to browser "hello" messages. We send the device
    * capabilities as JSON data to the browser's ephemeral ID when we
    * receive a hello message from a browser.
    */
   SharkMQ_subscribe(smq, "/m2m/led/display");

   smq->timeout=50; /* Poll so we can locally update the LED buttons. */
   for(;;)
   {
      U8* msg;
      U8 outData[2];
      int len =  SharkMQ_getMessage(smq, &msg);
      if(len < 0) /* We received a control message or an error code */
      {
         switch(len)
         {  
            /* Control messages */
            case SMQ_TIMEOUT:
            {
               int x; /* used for storing ledId and temperature */
               int on;
               if(setLedFromDevice(&x,&on)) /* If a local button was pressed */
               { /* Publish to all subscribed browsers and set the LED on/off */
                  outData[0] = (U8)x; /* x is ledId */
                  outData[1] = (U8)on;
                  /* Publish to "/m2m/led/device", subtopic "led" */
                  SharkMQ_publish(smq, outData, 2, deviceTid, ledSubTid);
                  setLed(x, on); /* set the LED on/off */
               }
#ifdef ENABLE_TEMP
               x = getTemp();
               if(x != (int)temperature)
               {
                  temperature = (S16)x;
                  outData[0] = (U8)(temperature >> 8);
                  outData[1] = (U8)temperature;
                  SharkMQ_publish(smq, outData, 2, tempTid, 0);
               }
#endif
            }
            break;

            /* Manage responses for create, createsub, and subscribe */
            case SMQ_SUBACK: /* ACK: "/m2m/led/display" */
               displayTid = smq->ptid;
               break;
            case SMQ_CREATEACK:  /* ACK: "/m2m/temp" or "/m2m/led/device" */
#ifdef ENABLE_TEMP
               if( ! strcmp("/m2m/temp", (char*)msg ) )
                  tempTid = smq->ptid;
               else
#endif
               {
                  deviceTid = smq->ptid;
                  SharkMQ_observe(smq, deviceTid);
               }
               break;

            case SMQ_CREATESUBACK: /* We get a total of two messages */
                /* We get two suback messages ("devinfo" and "led") */
               if( ! strcmp("led", (char*)msg ) )
               {  /* Ack for: SMQ_createsub(smq, "led"); */
                  ledSubTid = smq->ptid;
               }
               else /* Must be ACK for devinfo */
               {  /* Ack for: SMQ_createsub(smq, "devinfo"); */
                  baAssert( ! strcmp("devinfo", (char*)msg) );
                  baAssert(deviceTid); /* acks are in sequence */
                  devInfoSubTid = smq->ptid;
                  /* We have sufficient info for publishing the device
                     info message.  All connected browsers will
                     receive this message and update their UI accordingly.
                  */
                  sendDevInfo(smq, ipaddr, deviceTid, devInfoSubTid);
               }
               break;

            case SMQ_SUBCHANGE:
               xprintf(("Connected browsers: %d\n", smq->status));
               break;

            /* Error codes */

            case SMQE_DISCONNECT: 
               xprintf(("Disconnect request from server\n"));
               setProgramStatus(ProgramStatus_CloseCommandReceived);
               return -1;

            case SMQE_BUF_OVERFLOW:
               xprintf(("Increase buffer size\n"));
               setProgramStatus(ProgramStatus_MemoryError);
               return -1; /* Must exit */

            default:
               xprintf(("Rec Error: %d.\n",smq->status));
               setProgramStatus(ProgramStatus_InvalidCommandError);
               return 0;
         }
      }
      else
      {
         if(smq->tid == displayTid) /* topic "display" */
         {
            /* Send device info to the new display unit: Send to
             * browser's ephemeral ID (ptid).
             */
            sendDevInfo(smq, ipaddr, smq->ptid, devInfoSubTid);
         }
         else if(smq->tid == smq->clientTid) /* sent to our ephemeral tid */
         {
            if(setLed(msg[0], msg[1]))
            {
               xprintf(("ptid %X attempting to set invalid LED %d\n",
                        smq->ptid, msg[0]));
               return 0;
            }
            /* Update all display units */
            outData[0] = msg[0];
            outData[1] = msg[1];
            /* Publish to "/m2m/led/device", subtopic "led" */
            SharkMQ_publish(smq, outData, 2, deviceTid, ledSubTid);
         }
         else
         {
            xprintf(("Received unknown tid %X\n", smq->tid));
            return 0;
         }
      }
   }
}


/* Select an enabled ECDHE-ECDSA cipher for the broker's RTL ECC certificate.
   Providers without ChaCha20/Poly1305 use AES-GCM.
 */
#if SHARKSSL_ENABLE_SELECT_CIPHERSUITE == 1 && SHARKSSL_TLS_1_2
/*
 * Select an enabled ECDHE-ECDSA suite for the broker configuration:
 * ChaCha20/Poly1305 when available, otherwise AES-GCM. Certificate-chain,
 * hostname and enabled date checks are still required.
 */
static void
setEccCipher(SharkSslCon* scon)
{
   if (scon)
      SharkSslCon_selectCiphersuite(
#if SHARKSSL_USE_CHACHA20 && SHARKSSL_USE_POLY1305
         scon, TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256);
#else
         scon, TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256);
#endif
}
#else
#define setEccCipher(scon)
#endif


/*
 * Initialize the device ID, TLS trust, SMQ workspace and optional proxy, then
 * manage connection lifetimes. Release each failed connection before
 * reconnecting so its TLS and socket state are not reused accidentally.
 */
void
mainTask(SeCtx* ctx)
{
#ifdef SMQ_SEC
   static SharkSsl sharkSsl;
#endif
   static SharkSslCon* scon;
   static SharkMQ smq;
   static U8 buf[127];

   const char* smqUniqueId;
   int smqUniqueIdLen;

#ifdef SMQ_SEC
   /* Demonstration only. Replace with platform entropy in a product. */
   if (sharkssl_exampleSeed())
   {
      xprintf(("Cannot initialize example RNG.\n"));
      return;
   }
#endif

   smqUniqueIdLen = getUniqueId(&smqUniqueId);
   if(smqUniqueIdLen < 1)
   {
      xprintf(("Cannot get unique ID: aborting.\n"));
      setProgramStatus(ProgramStatus_SocketError);
      return;
   }

#ifdef SMQ_SEC
   SharkSsl_constructor(&sharkSsl,
                        SharkSsl_Client, /* Two options: client or server */
                        0,      /* Not using SSL cache */
#if DUPTR==U64 /* if 64 bit CPU: larger buffer required */
                        2000,   /* initial inBuf size: Can grow */
                        3000      /* outBuf size: Fixed */
#else
                        2000,   /* initial inBuf size: Can grow */
                        2000      /* outBuf size: Fixed */
#endif
      );
#endif

   /* (Ref-CA) Trust the configured RTL ECC root. setEccCipher requests
    * ECDSA server authentication; m2mled still checks the resulting
    * chain, hostname and enabled date policy before connecting to SMQ.
    */
   if(!SharkSsl_setCAListEx(&sharkSsl, sharkSSL_New_RTL_ECC_CA,
                          sizeof(sharkSSL_New_RTL_ECC_CA)))
   {
      xprintf(("Invalid CA list\n"));
      SharkSsl_destructor(&sharkSsl);
      setProgramStatus(ProgramStatus_SocketError);
      return;
   }

   SharkMQ_constructor(&smq, buf, sizeof(buf));
   SharkMQ_setCtx(&smq, ctx);  /* Required for bare-metal env. */
   setProxy(&smq); /* Implemented for host build (SOCKS5 or HTTP proxy) */

   scon = SharkSsl_createCon(&sharkSsl);
   setEccCipher(scon);
   setProgramStatus(ProgramStatus_Starting);
   while(scon && ! m2mled(&smq, scon, smqUniqueId, smqUniqueIdLen) )
   {
      xprintf(("Closing connection; status: %d\n",smq.status));
      SharkMQ_disconnect(&smq);
      SharkSsl_terminateCon(&sharkSsl, scon);
      scon = SharkSsl_createCon(&sharkSsl);
      setEccCipher(scon);
      setProgramStatus(ProgramStatus_Restarting);
   }
   SharkMQ_destructor(&smq);
   if(scon)
      SharkSsl_terminateCon(&sharkSsl, scon);
   else
      setProgramStatus(ProgramStatus_MemoryError);
   SharkSsl_destructor(&sharkSsl);
}

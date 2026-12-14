/**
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
 *   $Id: led-host-sim.ch 7186 2026-12-14 19:18:18Z wini $
 *
 *   COPYRIGHT:  Real Time Logic LLC, 2021 - 2026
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
 *               http://sharkssl.com
 ****************************************************************************
 */

/*
 * Shared host implementation of the device callbacks declared in ledctrl.h.
 * Learn the boundary between protocol code and LED state, buttons,
 * temperature and device identity. Include this support file from a host
 * example; it is not a standalone program. Replace it with board drivers on a
 * device. Shared static state and console access need synchronization when
 * used by multiple workers.
 */


#ifdef _WIN32
// For calculating unique ID
#include <Rpc.h>
#pragma comment(lib, "Rpcrt4.lib")
#endif

#include <stdio.h>

#ifdef MS_LED_SERVER
#ifndef USE_ZIP_FILE
#include <limits.h>
#include <sys/types.h>
#include <sys/stat.h>
/* Only the installed demo assets can be requested. Never turn a request
 * target into a filename or place it in the transport's send buffer. */
static int
fetchPage(void* hndl, MST* mst, U8* path)
{
   const char* url = (const char*)path;
   size_t n = strcspn(url, "?");
   const char* file;
   FILE* fp;
   struct stat info;
   int len, capacity = MST_getSendBufSize(mst);
   U8* buf = MST_getSendBufPtr(mst);
   (void)hndl;

   if((n == 1 && url[0] == '/') ||
      (n == 11 && !memcmp(url, "/index.html", 11)))
      file = "www/Led/index.html";
   else
      return 0;

#ifdef _WIN32
   if((GetFileAttributesA(file) & FILE_ATTRIBUTE_REPARSE_POINT) ||
      stat(file, &info) || !(info.st_mode & _S_IFREG))
#else
   if(lstat(file, &info) || !S_ISREG(info.st_mode))
#endif
      return 0;
   if(info.st_size <= 0 || info.st_size > INT_MAX) return 0;
   fp = fopen(file, "rb");
   if(!fp) return 0;
   len = capacity;
   if(msRespCT(buf, &len, (int)info.st_size, 0) &&
      MST_write(mst, 0, capacity - len) > 0)
   {
      while((len = (int)fread(buf, 1, capacity, fp)) > 0)
      {
         if(MST_write(mst, 0, len) < 0) break;
      }
   }
   fclose(fp);
   return 1;
}
#endif /* !USE_ZIP_FILE */
#endif /* MS_LED_SERVER */


/*
  The following is used by the logic managing the simulated temperature.
 */
#define KEY_UP_ARROW 1000
#define KEY_DOWN_ARROW 1001
static int currentTemperature=200; /* tenths of a degree Celsius: 20.0 C */

/*
 * Route example and socket-library diagnostics to the host console. A device
 * port can replace this output hook with its serial console or logging API.
 */
void
_xprintf(const char* fmt, ...)
{
   va_list varg;
   va_start(varg, fmt);
   vprintf(fmt, varg);
   va_end(varg);
}


/*
 * Accept the device status callback without hardware action on a host. A
 * board can map the same states to status LEDs or another visible indicator.
 */
void setProgramStatus(ProgramStatus s)
{
   (void)s;
}



/* The list of LEDs in the device, the name, color, and ID. Adapt this
   list to the LEDs on your evaluation board (Ref-LED).

   The LED name shows up in the UI, the LED type tells the UI the
   color of the LED, and the ID is used as a handle by the UI. The UI
   will send this handle to the device when sending LED control
   messages. You can use any number sequence for the ID. We use the
   sequence 1 to 4 so it's easy to map to a C array.

   This data is encoded as JSON and sent to the UI when a new UI
   requests the device capabilities.
*/
static const LedInfo ledInfo[] = {
   {
      "LED 1",
      LedColor_red,
      1
   },
   {
      "LED 2",
      LedColor_yellow,
      2
   },
   {
      "LED 3",
      LedColor_green,
      3
   },
   {
      "LED 4",
      LedColor_blue,
      4
   }
};

/*
 * Return the static LED-description table and its entry count. The caller
 * borrows this table to build browser controls; it must not free the table or
 * its strings.
 */
const LedInfo*
getLedInfo(int* len)
{
   *len = sizeof(ledInfo) / sizeof(ledInfo[0]);
   return ledInfo;
}

/* The LEDs: used by getLedState and setLed
 */
static int leds[sizeof(ledInfo)/sizeof(ledInfo[1])];

/*
 * Return the simulated on/off value for a valid one-based LED ID. The
 * assertion documents the caller's range obligation; shared access must be
 * synchronized in a concurrent port.
 */
int
getLedState(int ledId)
{
   baAssert(ledId >= 1 && ledId <= (int)(sizeof(ledInfo)/sizeof(ledInfo[0])));
   return leds[ledId-1];
} 


/*
 * Update one simulated LED and print its new state. Return zero for a valid
 * ID or -1 otherwise. A device port replaces this storage update with its
 * driver call and any required synchronization.
 */
int
setLed(int ledId, int on)
{
   if(ledId >= 1 && ledId <= (int)(sizeof(ledInfo)/sizeof(ledInfo[0])))
   {
      printf("Set LED %d %s\n", ledId, on ? "on" : "off");
      leds[ledId-1] = on;
      return 0;
   }
   return -1;
}


/* The optional function setLedFromDevice requires non blocking
 * keyboard I/O in the simulated version. The following code sets this
 * up for WIN and UNIX. Remove this code for embedded use and change
 * setLedFromDevice as explained below.
 */
#include <ctype.h>
#ifdef _WIN32

#include <conio.h>
#define xkbhit _kbhit

/*
 * Read a Windows console key and translate supported arrow-key sequences to
 * the simulator's constants. This lets the same event handler control LEDs
 * and simulated temperature.
 */
static int
xgetch()
{
   int c = _getch();
   if(c == 224)
   {
      switch(_getch())
      {
         case 72: return KEY_UP_ARROW;
         case 80: return KEY_DOWN_ARROW;
      }
      return 'A'; /* dummy value */
   }
   return c;

}


#else

#include <sys/socket.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <termios.h>
/* UNIX kbhit and getch simulation */

#if __APPLE__
#define HAVE_GETIFADDRS
#include <sys/types.h>
#include <sys/socket.h>
#include <ifaddrs.h>
#include <net/if_dl.h>
#elif __linux__
#define HAVE_SIOCGIFHWADDR
#endif

/* For backward comp. */
#define setConioTerminalMode()

/*
 * Poll standard input without waiting for a complete line. Temporarily
 * changing terminal mode lets the network loop notice individual keys, then
 * restores the terminal settings.
 */
static int
xkbhit()
{
   struct timeval tv = { 0L, 0L };
   fd_set fds;
   struct termios orgTs;
   struct termios asyncTs;
   int set;
   tcgetattr(0, &orgTs);
   memcpy(&asyncTs, &orgTs, sizeof(asyncTs));
   cfmakeraw(&asyncTs);
   asyncTs.c_oflag=orgTs.c_oflag;
   tcsetattr(0, TCSANOW, &asyncTs);
   FD_ZERO(&fds);
   FD_SET(STDIN_FILENO, &fds);
   set = select(STDIN_FILENO+1, &fds, NULL, NULL, &tv);
   tcsetattr(0, TCSANOW, &orgTs);
   return set;
}


/*
 * Read a POSIX console key and translate supported escape sequences to arrow-
 * key constants. Ctrl-C exits the host demo; this console adapter is replaced
 * by board input callbacks on a device.
 */
static int
xgetch()
{
   int r;
   unsigned char c;
   if ((r = read(0, &c, sizeof(c))) < 0)
      return r;
   if(c == 3) /* CTRL-C Linux */
      exit(0);
   if(c == 27)
   {
      U16 x;
      if(read(0, &x, sizeof(x)) > 0)
      {
         switch(x)
         {
            case 0x415B: return KEY_UP_ARROW;
            case 0x425B: return KEY_DOWN_ARROW;
         }
      }
      return 'A'; /* dummy value */
   }
   return c;
}

/*
 * Print a host setup error and terminate the program. Continuing without a
 * usable device identifier would make the messaging demonstration misleading.
 */
static void
die(const char* fmt, ...)
{
   va_list varg;
   va_start(varg, fmt);
   vprintf(fmt, varg);
   va_end(varg);
   printf("\n");
   exit(1);
}

/*
 * Find a host interface MAC address for the demonstration client identifier.
 * This host-specific discovery code exits through die() if it cannot obtain
 * an address; a device port should supply its own stable ID.
 */
static void
getMacAddr(char macaddr[6], const char* ifname)
{
   (void)ifname;
#if defined(HAVE_SIOCGIFHWADDR)
   char buf[8192] = {0};
   struct ifconf ifc = {0};
   struct ifreq *ifr = NULL;
   int sck = 0;
   int nInterfaces = 0;
   int i = 0;
   struct ifreq *item=0;
   struct sockaddr *addr;
   /* Get a socket handle. */
   sck = socket(PF_INET, SOCK_DGRAM, 0);
   if(sck < 0) 
      die("socket: %s",strerror(errno));
   /* Query available interfaces. */
   ifc.ifc_len = sizeof(buf);
   ifc.ifc_buf = buf;
   if(ioctl(sck, SIOCGIFCONF, &ifc) < 0) 
      die("ioctl(SIOCGIFCONF) %s", strerror(errno));
   /* Iterate through the list of interfaces. */
   ifr = ifc.ifc_req;
   nInterfaces = ifc.ifc_len / sizeof(struct ifreq);
   for(i = 0; i < nInterfaces; i++) 
   {
      unsigned long ipaddr;
      item = &ifr[i];
      addr = &(item->ifr_addr);
      /* Get the IP address*/
      if(ioctl(sck, SIOCGIFADDR, item) < 0) 
      {
         perror("ioctl(OSIOCGIFADDR)");
         continue;
      }
      ipaddr = ((struct sockaddr_in *)addr)->sin_addr.s_addr;
      if(0x100007F == ipaddr || 0 == ipaddr)
         continue;
      /* Get the MAC address */
      if(ioctl(sck, SIOCGIFHWADDR, item) < 0) {
         perror("ioctl(SIOCGIFHWADDR)");
         continue;
      }
      break;
   }
   close(sck);   
   if(i == nInterfaces)
      die("Cannot find a MAC address\n");
   memcpy(macaddr, item->ifr_hwaddr.sa_data, 6);
#elif defined(HAVE_GETIFADDRS)
   struct ifaddrs* iflist;
   BaBool found = FALSE;
   if (getifaddrs(&iflist) == 0)
   {
      struct ifaddrs* cur;
      for (cur = iflist; cur; cur = cur->ifa_next)
      {
         if ((cur->ifa_addr->sa_family == AF_LINK) &&
             (strcmp(cur->ifa_name, "lo0") == 0) &&
             cur->ifa_addr)
         {
            struct sockaddr_dl* sdl;
            sdl = (struct sockaddr_dl*)cur->ifa_addr;
            memcpy(macaddr, LLADDR(sdl), sdl->sdl_alen);
            found = TRUE;
            break;
         }
      }
      freeifaddrs(iflist);
   }
   if( ! found )
      die("Cannot find a MAC address\n");
#else
#error No MAC address on this platform?
#endif



}
#endif
/* Endif UNIX/Linux specific code */


/*
 * Poll for a simulated device-button event, returning 1 with ledId/on set or
 * 0 when no LED event is ready. This function reports a request; the
 * application decides when to apply and publish it. Arrow keys change the
 * simulated temperature instead.
 */
int
setLedFromDevice(int* ledId, int* on)
{
   int ledLen;
   const LedInfo* linfo = getLedInfo(&ledLen);
   if(xkbhit())
   {
      int base,i;
      int c = xgetch();
      if(c == KEY_UP_ARROW)
      {
         currentTemperature += 8; /* increment by 0.8 celcius */
         if(currentTemperature > 1000)
            currentTemperature=1000;
         return 0;
      }
      if(c == KEY_DOWN_ARROW)
      {
         currentTemperature -= 8; /* decrement by 0.8 celcius */
         if(currentTemperature < 0)
            currentTemperature=0;
         return 0;
      }
      if(isupper(c))
      {
         *on=1;
         base='A';
      }
      else
      {
         *on=0;
         base='a';
      }
      c -= base;
      base=0;
      for(i = 0 ; i < ledLen ; i++)
      {
         if(linfo[i].id == c)
         {
            base=1;
            break;
         }
      }
      if(base)
      {
         *ledId = c;
         return 1;
      }
      printf("Invalid LedId %d. Valid keys (upper/lower): ",c);
      for(i = 0 ; i < ledLen ; i++)
         printf("%c ",'A'+linfo[i].id);
      printf("\n");
   }

   { /* Print out usage info at startup */
      static int oneshot=0;
      if( ! oneshot )
      {
         oneshot = 1;
         xprintf(
            ("\nled-host-sim.ch:\n"
             "Set LED from keyboard. Uppercase = ON, lowercase = OFF.\n\n"));
      }
   }
   return 0;
}


/*
 * Return the simulated temperature in tenths of a degree Celsius. Keeping a
 * scaled integer avoids floating-point formatting in the device-message
 * examples.
 */
int getTemp(void)
{
   return currentTemperature;
}


/*
 * Build and return the simulated device display name in static storage. The
 * next call overwrites the same buffer; callers borrow it and concurrent use
 * needs serialization.
 */
const char* getDevName(void)
{
   static char devInfo[100];
   strcpy(devInfo,"Simulated Device: ");
   {
      char* ptr = devInfo + strlen(devInfo);
      gethostname(ptr, (int)(sizeof(devInfo) - (size_t)(ptr - devInfo)));
      devInfo[sizeof(devInfo)-1] = 0;
   }
   return devInfo;
}


/*
 * Display the identifier bytes so the developer can recognize this simulated
 * device. The byte count controls printing; the ID is not a C string.
 */
static void printUniqueID(const char* uuid, int uuidLen)
{
   int i;
   printf("UUID: ");
   for(i = 0 ; i < uuidLen ; i++)
      printf("%X ", (unsigned int)((U8)uuid[i]));
   printf("\n");
}

/*
 * Return the host identifier bytes through id and their length as the result.
 * The storage is static and borrowed. Windows derives eight bytes from a
 * UUID; the POSIX path obtains six MAC-address bytes. A product must supply
 * an appropriately unique device ID.
 */
int getUniqueId(const char** id)
{
#ifdef _WIN32
   UUID winid;
   static char uuid[8];
   if(RPC_S_OK == UuidCreateSequential(&winid))
      memcpy(uuid,winid.Data4,8);
   else
      memset(uuid,0,8);
   printUniqueID(uuid, 8);
   *id = uuid;
   return 8;
#else
   static char addr[6];
   getMacAddr(addr, "eth0");
   printUniqueID(addr, 6);
   *id = addr;
   return 6;
#endif
}

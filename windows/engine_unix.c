/* HamClock runs a few Unix tools to log or look up things about the computer. they do not exist on Windows, so
 * answer those here. anything else, ie curl for hams.at and Meshtastic, goes to the real popen() and system().
 *
 * this is linked with HamClock by build.sh so these are used instead of the ones in msys-2.0.dll.
 * N.B. the commands must start just as they do in ArduinoLib/ESP8266WiFi.cpp and ArduinoLib/Arduino.cpp. one that
 * is not known here just fails as "not found", which HamClock allows for.
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <sys/statvfs.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <ifaddrs.h>

extern int winGateway (char *s, int len);               // see engine_windows.c
extern int winDNS (char *s, int len);
extern void winVersion (char *s, int len);
extern int winAddrs (char ip[][16], char mask[][16], int max);
extern void *winRuntime (const char *name);             // address of the runtime's own version of a function

static int starts (const char *s, const char *w) { return (!strncmp (s, w, strlen(w))); }

/* small streams we made up, so pclose() knows
 */
static FILE *ours[8];

static FILE *answer (const char *s)
{
    FILE *fp = tmpfile();
    if (!fp)
        return (NULL);
    if (s[0])
        fprintf (fp, "%s\n", s);
    rewind (fp);
    for (int i = 0; i < 8; i++) {
        if (!__sync_val_compare_and_swap (&ours[i], NULL, fp))
            return (fp);
    }
    fclose (fp);
    return (NULL);
}

FILE *popen (const char *cmd, const char *mode)
{
    char s[64] = "";

    if (starts (cmd, "[ -x /sbin/ip ] && /sbin/ip route show default") || starts (cmd, "netstat -rn")) {
        winGateway (s, sizeof(s));
        return (answer (s));
    }
    if (starts (cmd, "awk '/nameserver/")) {
        winDNS (s, sizeof(s));
        return (answer (s));
    }
    if (starts (cmd, "[ -x /sbin/") || starts (cmd, "/usr/sbin/iw "))
        return (answer (""));

    static FILE *(*real)(const char *, const char *);
    if (!real)
        real = (FILE *(*)(const char *, const char *)) winRuntime ("popen");
    return (real ? real (cmd, mode) : NULL);
}

int pclose (FILE *fp)
{
    for (int i = 0; i < 8; i++) {
        if (fp && ours[i] == fp) {
            ours[i] = NULL;
            fclose (fp);
            return (0);
        }
    }
    static int (*real)(FILE *);
    if (!real)
        real = (int (*)(FILE *)) winRuntime ("pclose");
    return (real ? real (fp) : -1);
}

int system (const char *cmd)
{
    if (cmd && !strcmp (cmd, "date -u")) {
        time_t t = time (NULL);
        struct tm tm;
        char s[64];
        gmtime_r (&t, &tm);
        strftime (s, sizeof(s), "%a %b %e %H:%M:%S UTC %Y", &tm);
        printf ("%s\n", s);
        return (0);
    }
    if (cmd && !strcmp (cmd, "df -h .")) {
        struct statvfs v;
        if (statvfs (".", &v) < 0)
            return (1 << 8);
        double gb = (double)v.f_frsize/1e9;
        printf ("disk size %.0f GB, free %.0f GB\n", v.f_blocks*gb, v.f_bavail*gb);
        return (0);
    }
    if (cmd && !strcmp (cmd, "uname -a")) {
        char s[64] = "";
        winVersion (s, sizeof(s));
        printf ("%s\n", s);
        return (0);
    }

    static int (*real)(const char *);
    if (!real)
        real = (int (*)(const char *)) winRuntime ("system");
    return (real ? real (cmd) : -1);
}

/* the IPv4 addresses of this PC, that is all HamClock looks for. the runtime's own version also needs IPv6 to work
 */
int getifaddrs (struct ifaddrs **ifap)
{
    enum { MAX_IF = 32 };
    typedef struct { struct ifaddrs ifa; struct sockaddr_in addr, mask; char name[16]; } Node;
    static char ip[MAX_IF][16], mask[MAX_IF][16];
    int n = winAddrs (ip, mask, MAX_IF);

    *ifap = NULL;
    if (n <= 0)
        return (0);                                     // none, not an error
    Node *nodes = (Node *) calloc (n, sizeof(Node));
    if (!nodes)
        return (-1);
    for (int i = 0; i < n; i++) {
        Node *np = &nodes[i];
        snprintf (np->name, sizeof(np->name), "net%d", i);
        np->addr.sin_family = np->mask.sin_family = AF_INET;
        np->addr.sin_addr.s_addr = inet_addr (ip[i]);
        np->mask.sin_addr.s_addr = inet_addr (mask[i]);
        np->ifa.ifa_name = np->name;
        np->ifa.ifa_flags = IFF_UP|IFF_RUNNING;
        np->ifa.ifa_addr = (struct sockaddr *) &np->addr;
        np->ifa.ifa_netmask = (struct sockaddr *) &np->mask;
        np->ifa.ifa_next = i+1 < n ? &nodes[i+1].ifa : NULL;
    }
    *ifap = &nodes[0].ifa;
    return (0);
}

void freeifaddrs (struct ifaddrs *ifa)
{
    free (ifa);                                         // first in its Node
}

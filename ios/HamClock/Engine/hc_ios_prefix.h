/* Forced into every HamClock engine source file of the iOS build (project.yml: -include).
 *
 * iOS apps may not start other processes: system() does not even compile against the iOS SDK,
 * and fork(), exec*() and popen() fail at run time. HamClock uses them for desktop chores
 * (reading the OS version, display power, opening a browser, self-upgrade), none of which apply
 * inside an app. Route them to stubs that fail cleanly with ENOSYS; every caller already copes
 * with failure. Links go through hamclock_open_url_hook and HTTPS through platform_connect_http
 * instead (HamClockEngine.cpp).
 */

#ifndef HC_IOS_PREFIX_H
#define HC_IOS_PREFIX_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

int   hc_ios_system (const char *cmd);
FILE *hc_ios_popen (const char *cmd, const char *mode);
pid_t hc_ios_fork (void);
int   hc_ios_exec (const char *path, ...);

#ifdef __cplusplus
}
#endif

#define system(cmd)         hc_ios_system (cmd)
#define popen(cmd, mode)    hc_ios_popen (cmd, mode)
#define fork()              hc_ios_fork ()
#define execl(...)          hc_ios_exec (__VA_ARGS__)
#define execlp(...)         hc_ios_exec (__VA_ARGS__)
#define execv(path, argv)   hc_ios_exec (path, argv)
#define execvp(file, argv)  hc_ios_exec (file, argv)

#endif // HC_IOS_PREFIX_H

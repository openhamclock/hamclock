/* Stand-ins for the process calls iOS apps can't make; see hc_ios_prefix.h.
 */

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/types.h>

extern "C" int hc_ios_system (const char *cmd)
{
    (void) cmd;
    errno = ENOSYS;
    return (-1);
}

extern "C" FILE *hc_ios_popen (const char *cmd, const char *mode)
{
    (void) cmd;
    (void) mode;
    errno = ENOSYS;
    return (NULL);
}

extern "C" pid_t hc_ios_fork (void)
{
    errno = ENOSYS;
    return (-1);
}

extern "C" int hc_ios_exec (const char *path, ...)
{
    (void) path;
    errno = ENOSYS;
    return (-1);
}

/* Training build only: GCC 13's libgcov asks for __fcntl_time64 (glibc 2.28); the device's glibc is older. */
#include <fcntl.h>
#include <stdarg.h>
int __fcntl_time64(int fd, int cmd, ...)
{
    va_list ap;
    va_start(ap, cmd);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    return fcntl(fd, cmd, arg);
}

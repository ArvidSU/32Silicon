// sdk: 10.6
#include <errno.h>
#include <stdio.h>
#include <sys/ev.h>

int ATsocket(int);
int ATgetmsg(int, void *, void *, int *);
int ATPgetrsp(int, unsigned char *);

int main(void)
{
    struct eventreq e = {EV_FD, 0, 0, 0, 0, 0, 0};
    int flags = 0, r;
    unsigned char bytes[100];
    errno = 0;
    r = ATsocket(249);
    printf("%d %d", r, errno == ENOSYS);
    r = ATgetmsg(-1, 0, 0, &flags);
    printf(" %d", r);
    r = ATPgetrsp(-1, bytes);
    printf(" %d", r);
    errno = 0;
    r = watchevent(&e, EV_RE);
    printf(" %d %d\n", r, errno == ENOSYS);
    return 0;
}

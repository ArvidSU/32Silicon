#include <errno.h>
#include <stdio.h>
#include <sys/ptrace.h>
#include <sys/types.h>

int main(void)
{
    printf("deny attach %d\n", ptrace(PT_DENY_ATTACH, 0, 0, 0));
    errno = 0;
    int r = ptrace(PT_TRACE_ME, 0, 0, 0);
    printf("trace me %d, eperm %d\n", r, errno == EPERM);
    return 0;
}

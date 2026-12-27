#include <stdio.h>
#include <sys/select.h>

extern int __darwin_check_fd_set_overflow(int, const void *, int);

int main(void)
{
    fd_set set;
    FD_ZERO(&set);
    printf("%d %d %d\n", __darwin_check_fd_set_overflow(0, &set, 0), __darwin_check_fd_set_overflow(1023, &set, 0),
           __darwin_check_fd_set_overflow(2000, &set, 1));
    return 0;
}

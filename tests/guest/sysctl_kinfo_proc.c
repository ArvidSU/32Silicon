#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

int main(void)
{
    struct kinfo_proc info[2];
    memset(info, 0x5a, sizeof(info));
    size_t size = sizeof(info[0]);
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid()};
    int r = sysctl(mib, 4, &info[0], &size, NULL, 0);
    printf("own process %d size %d pid %d named %d\n", r, size == sizeof(info[0]), info[0].kp_proc.p_pid == getpid(),
           info[0].kp_proc.p_comm[0] != 0);
    printf("parent recorded %d\n", info[0].kp_eproc.e_ppid == getppid());
    printf("guard after the first record untouched %d\n", ((unsigned char *)&info[1])[0] == 0x5a);
    mib[3] = getppid();
    r = sysctl(mib, 4, &info[0], &size, NULL, 0);
    printf("parent process %d size %d pid %d\n", r, size == sizeof(info[0]), info[0].kp_proc.p_pid == getppid());
    printf("guard still untouched %d\n", ((unsigned char *)&info[1])[0] == 0x5a);
    size_t needed = 0;
    mib[3] = getpid();
    r = sysctl(mib, 4, NULL, &needed, NULL, 0);
    printf("size query %d leaves room for more processes %d\n", r, needed >= 5 * sizeof(info[0]));
    return 0;
}

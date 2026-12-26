#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/xattr.h>
#include <syslog.h>
#include <termios.h>
#include <unistd.h>
#include <wchar.h>
#include <libkern/OSAtomic.h>

extern int __sprintf_chk(char *, int, size_t, const char *, ...), __snprintf_chk(char *, size_t, int, size_t, const char *, ...);
extern int __vsprintf_chk(char *, int, size_t, const char *, va_list), __vsnprintf_chk(char *, size_t, int, size_t, const char *, va_list);
extern void *__memcpy_chk(void *, const void *, size_t, size_t), *__memmove_chk(void *, const void *, size_t, size_t), *__memset_chk(void *, int, size_t, size_t);
extern char *__strcpy_chk(char *, const char *, size_t), *__strncpy_chk(char *, const char *, size_t, size_t), *__strcat_chk(char *, const char *, size_t), *__strncat_chk(char *, const char *, size_t, size_t);
extern int __mb_cur_max;
extern FILE __sF[];

static char *made_end;
static void lists(const char *format, ...)
{
    char out[200], *made = NULL;
    wchar_t wide[100];
    va_list a;
    va_start(a, format);
    printf("vprintf ");
    vprintf(format, a);
    va_end(a);
    va_start(a, format);
    vfprintf(stdout, format, a);
    va_end(a);
    va_start(a, format);
    printf("vsprintf %d %s", vsprintf(out, format, a), out);
    va_end(a);
    va_start(a, format);
    printf("vasprintf %d ", vasprintf(&made, format, a));
    printf("%s", made);
    va_end(a);
    va_start(a, format);
    printf("checked %d ", __vsprintf_chk(out, 0, sizeof(out), format, a));
    va_end(a);
    va_start(a, format);
    printf("%d %.5s\n", __vsnprintf_chk(out, 6, 0, sizeof(out), format, a), out);
    va_end(a);
    va_start(a, format);
    printf("wide %d", vswprintf(wide, 100, L"%d %s %.2f", a));
    printf(" %ls\n", wide);
    va_end(a);
}

static void scans(const char *text, const char *format, ...)
{
    va_list a;
    va_start(a, format);
    printf("vsscanf %d", vsscanf(text, format, a));
    va_end(a);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    char b[100], c[100];
    lists("%d %s %.2f\n", 42, "text", 2.5);
    int n = 0;
    float f = 0;
    scans("17 2.25", "%d %f", &n, &f);
    printf(" %d %g\n", n, f);
    printf("sprintf %d", __sprintf_chk(b, 0, sizeof(b), "%05d|%-4s|", 42, "ab"));
    printf(" %s", b);
    printf(" snprintf %d", __snprintf_chk(b, 5, 0, sizeof(b), "%s", "longer text"));
    printf(" %s\n", b);
    printf("copies %s", (char *)__memcpy_chk(b, "0123456789", 11, sizeof(b)));
    printf(" %s", (char *)__memmove_chk(b + 2, b, 5, sizeof(b) - 2) - 2);
    printf(" %.4s", (char *)__memset_chk(c, 'z', 4, sizeof(c)));
    printf(" %s", __strcpy_chk(c, "one", sizeof(c)));
    printf(" %s", __strcat_chk(c, "two", sizeof(c)));
    printf(" %s", __strncat_chk(c, "three", 2, sizeof(c)));
    memset(b, '-', 10);
    printf(" %.6s %d\n", __strncpy_chk(b, "ab", 5, sizeof(b)), b[4]);
    wchar_t w[50] = L"wide";
    printf("wcs %ls", wcscat(w, L" text"));
    printf(" %ls", wcscpy(w + 20, L"copy"));
    printf(" %ls", wcsncpy(w + 30, L"short\0", 7));
    printf(" %lu", wcslcat(w, L" more and more", 12));
    printf(" %ls", w);
    printf(" coll %d %d", wcscoll(L"a", L"b") < 0, wcscoll(L"b", L"b"));
    printf(" xfrm %d", wcsxfrm(w, L"abc", 50) > 0);
    printf(" memchr %ld", (long)(wmemchr(L"abcdef", L'd', 6) ? 1 : 0));
    wmemset(w, L'x', 3);
    w[3] = 0;
    printf(" %ls", w);
    wmemmove(w + 1, L"yz", 2);
    printf(" %ls\n", w);
    printf("wprintf ");
    fflush(stdout);
    mbstate_t state;
    memset(&state, 0, sizeof(state));
    printf("wcrtomb %ld", (long)wcrtomb(b, L'A', &state));
    printf(" %ld max %d %d\n", (long)wcrtomb(b, 0xe9, &state), __mb_cur_max, (int)MB_CUR_MAX);
    printf("strtold %.4Lf", strtold("3.25e2xyz", &made_end));
    printf(" rest %s\n", made_end);
    fprintf(&__sF[1], "through the array\n");
    char name[L_tmpnam];
    char *temporary = tmpnam(name);
    printf("tmpnam %d %d %d\n", temporary == name, !strncmp(name, P_tmpdir, strlen(P_tmpdir)), access(name, F_OK));
    int fd = creat(name, 0640);
    struct stat st;
    fstat(fd, &st);
    printf("creat %d mode %o\n", fd >= 0, st.st_mode & 0777);
    printf("xattr set %d", fsetxattr(fd, "org.s32.a", "value", 5, 0, 0));
    printf(" get %ld", (long)fgetxattr(fd, "org.s32.a", b, sizeof(b), 0, 0));
    printf(" %.5s", b);
    printf(" list %ld %s", (long)flistxattr(fd, b, sizeof(b), 0), b);
    printf(" remove %d", fremovexattr(fd, "org.s32.a", 0));
    errno = 0;
    printf(" gone %ld", (long)fgetxattr(fd, "org.s32.a", b, sizeof(b), 0, 0));
    printf(" %d\n", errno);
    struct statvfs vfs;
    printf("fstatvfs %d name %lu", fstatvfs(fd, &vfs), vfs.f_namemax);
    printf(" fpathconf %ld", fpathconf(fd, _PC_NAME_MAX));
    printf(" %ld", fpathconf(fd, _PC_PIPE_BUF));
    errno = 0;
    printf(" tcflush %d", tcflush(fd, TCIOFLUSH));
    printf(" %d", errno);
    printf(" sendbreak %d", tcsendbreak(fd, 0));
    printf(" fchown %d", fchown(fd, getuid(), (gid_t)-1));
    printf(" chown %d", chown(name, (uid_t)-1, (gid_t)-1));
    printf(" lchmod %d", lchmod(name, 0600));
    stat(name, &st);
    printf(" %o\n", st.st_mode & 0777);
    FILE *file = fdopen(fd, "w");
    setbuf(file, NULL);
    fprintf(file, "abc");
    stat(name, &st);
    printf("unbuffered %lld\n", (long long)st.st_size);
    fclose(file);
    freopen(name, "r", stdin);
    printf("getchar %c%c\n", getchar(), getchar());
    unlink(name);
    struct timeval now = {0, 0};
    errno = 0;
    printf("refused: chroot %d", chroot("/tmp"));
    printf(" %d", errno);
    printf(" settimeofday %d", settimeofday(&now, NULL));
    printf(" %d", errno);
    printf(" sethostname %d", sethostname("x", 1));
    printf(" %d", errno);
    printf(" setdomainname %d", setdomainname("x", 1));
    printf(" setgroups %d", setgroups(0, NULL));
    printf(" mknod %d", mknod("/tmp/s32node", S_IFCHR | 0600, 0));
    printf(" %d", errno);
    printf(" initgroups %d\n", initgroups("nobody", 1));
    printf("ids: setegid %d setrgid %d setruid %d setpgid %d", setegid(getegid()), setrgid(getgid()), setruid(getuid()), setpgid(0, 0));
    errno = 0;
    printf(" setsid %d", (int)setsid());
    printf(" %d issetugid %d gethostid %ld\n", errno, issetugid(), gethostid());
    printf("login %d", getlogin_r(b, sizeof(b)));
    printf(" %d domain %d\n", b[0] != 0, getdomainname(b, sizeof(b)));
    setpwent();
    int users = 0, root = 0;
    for (struct passwd *p; (p = getpwent()) && users < 1000; ++users) root |= !strcmp(p->pw_name, "root");
    endpwent();
    setgrent();
    int groups = 0, wheel = 0;
    for (struct group *g; (g = getgrent()) && groups < 1000; ++groups) wheel |= !strcmp(g->gr_name, "wheel");
    endgrent();
    printf("users %d root %d groups %d wheel %d", users > 5, root, groups > 5, wheel);
    setusershell();
    char *shell = getusershell();
    printf(" shell %d\n", shell && shell[0] == '/');
    int old = setlogmask(LOG_UPTO(LOG_ERR));
    printf("log mask %x now %x", old, setlogmask(0));
    openlog("s32test", LOG_PID, LOG_USER);
    syslog(LOG_DEBUG, "not logged %d", 1);
    closelog();
    printf(" done\n");
    void *pointer = &n, *other = &f;
    void *volatile place = pointer;
    printf("swap %d %d %d\n", OSAtomicCompareAndSwapPtrBarrier(pointer, other, &place), place == other, OSAtomicCompareAndSwapPtrBarrier(pointer, other, &place));
    volatile int number = 5;
    printf("swap int %d %d\n", OSAtomicCompareAndSwapInt(5, 6, &number), number);
    OSMemoryBarrier();
    printf("runes %d %d %d %d\n", !!__maskrune('a', _CTYPE_A), !!__maskrune('1', _CTYPE_D), !!__maskrune('1', _CTYPE_A), !!(_DefaultRuneLocale.__runetype['A'] & _CTYPE_U));
    fflush(stdout);
    _Exit(0);
}

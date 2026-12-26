#ifndef S32_GABI_H
#define S32_GABI_H

#include <stdint.h>

struct __attribute__((packed, aligned(4))) g_timespec {
    int32_t tv_sec;
    int32_t tv_nsec;
};

struct __attribute__((packed, aligned(4))) g_timeval {
    int32_t tv_sec;
    int32_t tv_usec;
};

struct __attribute__((packed, aligned(4))) g_stat {
    int32_t st_dev;
    uint32_t st_ino;
    uint16_t st_mode;
    uint16_t st_nlink;
    uint32_t st_uid;
    uint32_t st_gid;
    int32_t st_rdev;
    struct g_timespec st_atimespec;
    struct g_timespec st_mtimespec;
    struct g_timespec st_ctimespec;
    int64_t st_size;
    int64_t st_blocks;
    int32_t st_blksize;
    uint32_t st_flags;
    uint32_t st_gen;
    int32_t st_lspare;
    int64_t st_qspare[2];
};
_Static_assert(sizeof(struct g_stat) == 96, "i386 struct stat");

struct __attribute__((packed, aligned(4))) g_stat64 {
    int32_t st_dev;
    uint16_t st_mode;
    uint16_t st_nlink;
    uint64_t st_ino;
    uint32_t st_uid;
    uint32_t st_gid;
    int32_t st_rdev;
    struct g_timespec st_atimespec;
    struct g_timespec st_mtimespec;
    struct g_timespec st_ctimespec;
    struct g_timespec st_birthtimespec;
    int64_t st_size;
    int64_t st_blocks;
    int32_t st_blksize;
    uint32_t st_flags;
    uint32_t st_gen;
    int32_t st_lspare;
    int64_t st_qspare[2];
};
_Static_assert(sizeof(struct g_stat64) == 108, "i386 struct stat64");

struct __attribute__((packed, aligned(4))) g_tm {
    int32_t tm_sec;
    int32_t tm_min;
    int32_t tm_hour;
    int32_t tm_mday;
    int32_t tm_mon;
    int32_t tm_year;
    int32_t tm_wday;
    int32_t tm_yday;
    int32_t tm_isdst;
    int32_t tm_gmtoff;
    uint32_t tm_zone;
};
_Static_assert(sizeof(struct g_tm) == 44, "i386 struct tm");

struct __attribute__((packed, aligned(4))) g_dirent {
    uint32_t d_ino;
    uint16_t d_reclen;
    uint8_t d_type;
    uint8_t d_namlen;
    char d_name[256];
};
_Static_assert(sizeof(struct g_dirent) == 264, "i386 struct dirent");

struct __attribute__((packed, aligned(4))) g_dirent64 {
    uint64_t d_ino;
    uint64_t d_seekoff;
    uint16_t d_reclen;
    uint16_t d_namlen;
    uint8_t d_type;
    char d_name[1024];
    uint8_t pad[3];
};
_Static_assert(sizeof(struct g_dirent64) == 1048, "i386 struct dirent (INODE64)");

struct __attribute__((packed, aligned(4))) g_passwd {
    uint32_t pw_name;
    uint32_t pw_passwd;
    uint32_t pw_uid;
    uint32_t pw_gid;
    int32_t pw_change;
    uint32_t pw_class;
    uint32_t pw_gecos;
    uint32_t pw_dir;
    uint32_t pw_shell;
    int32_t pw_expire;
};

struct __attribute__((packed, aligned(4))) g_rusage {
    struct g_timeval ru_utime;
    struct g_timeval ru_stime;
    int32_t fields[14];
};

struct __attribute__((packed, aligned(4))) g_sigaction {
    uint32_t handler;
    uint32_t mask;
    int32_t flags;
};

struct __attribute__((packed, aligned(4))) g_dl_info {
    uint32_t dli_fname;
    uint32_t dli_fbase;
    uint32_t dli_sname;
    uint32_t dli_saddr;
};

#endif

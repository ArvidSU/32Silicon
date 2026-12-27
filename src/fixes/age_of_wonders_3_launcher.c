#include "fixes.h"
#include "../loader/loader.h"
#include "../log.h"

#include <errno.h>
#include <libproc.h>
#include <mach-o/loader.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/fcntl.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <unistd.h>

/* Age of Wonders III (build 28623), the game executable and its debug twin.

   Opened without its launcher, the game wants to start the launcher and end. TApplicationMac::RunLauncher forks and
   executes "./AoW3Launcher.app", which is a folder: it leaves out the flag that makes OpenProcessUnix add the path
   of the program inside. Nothing looks at the failure, so the child goes on as a copy of the game without its
   threads and waits for one of them for ever. It also still has the locked file .AOW3[0] that tells the game that it
   is running already, and from then on every start ends at once without a word, until the Mac restarts.

   This fix sets the flag, keeps the locked file from the programs the game starts, and ends such copies when the
   game starts: they have no parent and, unlike any program someone opened, never executed one. */

static void end_stuck_copies(void)
{
    const char *home = getenv("HOME");
    if (!home) return;
    for (int number = 0; number < 16; ++number) {
        char path[PATH_MAX];
        pid_t holders[32];
        int length = snprintf(path, sizeof(path), "%s/Library/Application Support/AoW3/.AOW3[%d]", home, number);
        if (length >= (int)sizeof(path) || access(path, F_OK)) return;
        int size = proc_listpidspath(PROC_ALL_PIDS, 0, path, 0, holders, sizeof(holders));
        for (int k = 0; k < size / (int)sizeof(*holders); ++k) {
            struct kinfo_proc info;
            size_t bytes = sizeof(info);
            int name[] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, holders[k]};
            if (sysctl(name, 4, &info, &bytes, NULL, 0) || bytes != sizeof(info)) continue;
            if (info.kp_eproc.e_ppid != 1 || (info.kp_proc.p_flag & P_EXEC) || info.kp_eproc.e_ucred.cr_uid != getuid()) continue;
            if (kill(holders[k], SIGKILL)) continue;
            for (int wait = 0; wait < 100 && !(kill(holders[k], 0) && errno == ESRCH); ++wait) usleep(10000);
            s32_warn("ended a copy of Age of Wonders III that was stuck since an earlier start");
        }
    }
}

static const struct build {
    uint32_t launcher_length, launcher_hash, flags[2];
    uint32_t lock_length, lock_hash, open_mode;
} builds[] = {
    {0xe0, 0xecf977d3u, {0x50, 0xa2}, 0x150, 0x737cdcfeu, 0xc8},
    {0x104, 0xb8e748fau, {0x50, 0xa0}, 0xe0, 0x657a92e0u, 0x5c},
};

static void apply(struct gimage *image)
{
    if (image->filetype != MH_EXECUTE) return;
    uint32_t launcher = loader_local_symbol(image, "__ZN15TApplicationMac11RunLauncherEv");
    uint32_t lock = loader_local_symbol(image, "__Z28EGetApplicationInstanceCountPKcPKw");
    if (!launcher || !lock) return;
    for (size_t k = 0; k < sizeof(builds) / sizeof(*builds); ++k) {
        const struct build *b = &builds[k];
        if (fixes_code_hash(launcher, b->launcher_length) != b->launcher_hash ||
            fixes_code_hash(lock, b->lock_length) != b->lock_hash) continue;
        const uint32_t is_bundle = 1, mode = O_CREAT | O_RDWR | O_CLOEXEC;
        if (fixes_patch(launcher + b->flags[0], &is_bundle, 4) || fixes_patch(launcher + b->flags[1], &is_bundle, 4) ||
            fixes_patch(lock + b->open_mode, &mode, 4)) return;
        s32_debug("game fix: Age of Wonders III can start its launcher");
        end_stuck_copies();
        return;
    }
}

const struct game_fix fix_age_of_wonders_3 = {"Age of Wonders III", "AoW3", apply};
const struct game_fix fix_age_of_wonders_3_debug = {"Age of Wonders III", "AoW3_Debug", apply};

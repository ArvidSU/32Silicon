#include "record.h"
#include "host.h"
#include "log.h"

#include <errno.h>
#include <fcntl.h>
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <sys/resource.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

enum { MAX_MISSING = 256, MAX_ALERTS = 8, TEXT = 512, MAX_SAMPLES = 1800 };

struct memory {
    double resident;
    double footprint;
    double virtual_size;
};

static struct {
    int active;
    int written;
    char path[1024];
    char program[1024];
    char bundle[1024];
    char identifier[256];
    char version[64];
    double started;
    double first_frame;
    double first_frame_cpu;
    double first_window;
    struct memory first_frame_memory;
    struct memory memory_30s;
    unsigned long frames;
    unsigned windows;
    struct {
        char name[128];
        char library[160];
        unsigned count;
    } missing[MAX_MISSING];
    unsigned nmissing;
    char alerts[MAX_ALERTS][TEXT];
    unsigned nalerts;
    char crash[TEXT];
    char fatal[TEXT];
    char exit_how[32];
    int exit_status;
    pid_t pid;
    struct {
        float t, cpu, pcpu;
        unsigned long frames;
        double instructions;
    } samples[MAX_SAMPLES];
    unsigned nsamples;
} r;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static double now(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec + tv.tv_usec / 1e6;
}

static double cpu_seconds(void)
{
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
    return usage.ru_utime.tv_sec + usage.ru_utime.tv_usec / 1e6 + usage.ru_stime.tv_sec + usage.ru_stime.tv_usec / 1e6;
}

static void memory_now(struct memory *m, double *peak_resident, double *peak_footprint)
{
    const double mb = 1024.0 * 1024.0;
    struct mach_task_basic_info basic;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&basic, &count) == KERN_SUCCESS) {
        m->resident = basic.resident_size / mb;
        m->virtual_size = basic.virtual_size / mb;
        if (peak_resident) *peak_resident = basic.resident_size_max / mb;
    }
    task_vm_info_data_t vm;
    count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&vm, &count) == KERN_SUCCESS) {
        m->footprint = count >= TASK_VM_INFO_REV1_COUNT ? vm.phys_footprint / mb : -1;
        if (peak_footprint) *peak_footprint = count >= TASK_VM_INFO_REV3_COUNT ? vm.ledger_phys_footprint_peak / mb : -1;
    }
}

static void put_memory(FILE *f, const char *name, const struct memory *m)
{
    fprintf(f, ", \"%s\": {\"rss_mb\": %.1f, \"footprint_mb\": %.1f, \"virtual_mb\": %.0f}", name, m->resident, m->footprint,
            m->virtual_size);
}

static void copy(char *out, size_t size, const char *text)
{
    snprintf(out, size, "%s", text ? text : "");
}

static int wake[2] = {-1, -1};
static volatile sig_atomic_t pending_signal;

static void finish(int number)
{
    s32_record_exit("signal", number);
    s32_record_write();
    signal(number, SIG_DFL);
    raise(number);
}

static void on_signal(int number)
{
    if (wake[1] < 0) finish(number);
    if (!pending_signal) pending_signal = number;
    char byte = 1;
    if (write(wake[1], &byte, 1) != 1) finish(number);
}

static void at_exit(void)
{
    s32_record_write();
}

int s32_record_owns_signal(int number)
{
    return r.active && (number == SIGTERM || number == SIGINT || number == SIGHUP);
}

static void sample(double t)
{
    unsigned n = r.nsamples;
    if (n >= MAX_SAMPLES) return;
    r.samples[n].t = (float)(t - r.started);
    r.samples[n].cpu = (float)cpu_seconds();
    struct rusage_info_v6 info;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V6, (rusage_info_t *)&info) == 0) {
        mach_timebase_info_data_t tb;
        mach_timebase_info(&tb);
        r.samples[n].instructions = (double)info.ri_instructions;
        r.samples[n].pcpu = (float)((double)(info.ri_user_ptime + info.ri_system_ptime) * tb.numer / tb.denom / 1e9);
    }
    r.samples[n].frames = __atomic_load_n(&r.frames, __ATOMIC_RELAXED);
    __atomic_store_n(&r.nsamples, n + 1, __ATOMIC_RELEASE);
}

static void *refresh(void *unused)
{
    (void)unused;
    double next = now() + 5, tick = now() + 1;
    for (;;) {
        double left = (tick < next ? tick : next) - now();
        struct pollfd p = {wake[0], POLLIN, 0};
        if (left > 0 && poll(&p, 1, (int)(left * 1000) + 1) < 0 && errno != EINTR) sleep(1);
        if (pending_signal) finish(pending_signal);
        double t = now();
        if (t >= tick) {
            tick += 1;
            sample(t);
        }
        if (t < next) continue;
        next += 5;
        if (r.memory_30s.resident < 0 && now() - r.started >= 30) memory_now(&r.memory_30s, NULL, NULL);
        s32_record_write();
    }
    return NULL;
}

static void log_line(const char *text)
{
    if (s32_log_in_file() && r.pid == getpid()) s32_log_write(text);
}

static void log_start(void)
{
    char line[512], system[32] = "", date[32] = "";
    size_t size = sizeof(system);
    time_t when = time(NULL);
    struct tm local;
    sysctlbyname("kern.osproductversion", system, &size, NULL, 0);
    if (localtime_r(&when, &local)) strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", &local);
    snprintf(line, sizeof(line), "32silicon: %s: started %s%s%s on macOS %s\n", date, r.identifier[0] ? r.identifier : "a program",
             r.version[0] ? " " : "", r.version, system);
    log_line(line);
}

void s32_record_start(const char *program, const char *bundle)
{
    const char *path = getenv("S32_RECORD");
    if (!path || !*path) return;
    const char *owner = getenv("S32_RECORD_PID");
    if (owner && atoi(owner) != (int)getpid()) return;
    char pid[16];
    snprintf(pid, sizeof(pid), "%d", (int)getpid());
    setenv("S32_RECORD_PID", pid, 1);
    copy(r.path, sizeof(r.path), path);
    copy(r.program, sizeof(r.program), program);
    copy(r.bundle, sizeof(r.bundle), bundle);
    if (bundle && *bundle) s32_host_open()->bundle_info(bundle, r.identifier, sizeof(r.identifier), r.version, sizeof(r.version));
    r.started = now();
    r.pid = getpid();
    log_start();
    r.first_frame = r.first_frame_cpu = r.first_window = -1;
    r.first_frame_memory.resident = r.memory_30s.resident = -1;
    r.active = 1;
    pthread_t thread;
    if (pipe(wake) == 0) {
        fcntl(wake[1], F_SETFL, O_NONBLOCK);
        fcntl(wake[0], F_SETFD, FD_CLOEXEC);
        fcntl(wake[1], F_SETFD, FD_CLOEXEC);
        if (pthread_create(&thread, NULL, refresh, NULL) == 0) pthread_detach(thread);
        else close(wake[0]), close(wake[1]), wake[0] = wake[1] = -1;
    }
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGHUP, on_signal);
    s32_at_exit(at_exit);
}

int s32_record_missing(const char *name)
{
    int first = 0;
    if (!r.active) return 0;
    pthread_mutex_lock(&lock);
    unsigned k = 0;
    while (k < r.nmissing && strcmp(r.missing[k].name, name)) ++k;
    if (k == r.nmissing && k < MAX_MISSING) copy(r.missing[r.nmissing++].name, sizeof(r.missing[0].name), name);
    if (k < r.nmissing) first = !r.missing[k].count++;
    pthread_mutex_unlock(&lock);
    return first;
}

void s32_record_missing_library(const char *name, const char *library)
{
    pthread_mutex_lock(&lock);
    for (unsigned k = 0; library && k < r.nmissing; ++k) {
        if (!strcmp(r.missing[k].name, name)) copy(r.missing[k].library, sizeof(r.missing[k].library), library);
    }
    pthread_mutex_unlock(&lock);
}

void s32_record_frame(void)
{
    if (!r.active) return;
    if (!r.frames++) {
        r.first_frame = now() - r.started;
        r.first_frame_cpu = cpu_seconds();
        memory_now(&r.first_frame_memory, NULL, NULL);
    }
}

void s32_record_window(void)
{
    if (!r.active) return;
    if (!r.windows++) r.first_window = now() - r.started;
}

void s32_record_alert(const char *message, const char *detail)
{
    if (!r.active || r.nalerts >= MAX_ALERTS) return;
    pthread_mutex_lock(&lock);
    snprintf(r.alerts[r.nalerts++], TEXT, "%s%s%s", message ? message : "", detail && *detail ? " -- " : "",
             detail ? detail : "");
    pthread_mutex_unlock(&lock);
}

void s32_record_crash(const char *what, const char *where)
{
    if (!r.active || r.crash[0]) return;
    snprintf(r.crash, sizeof(r.crash), "%s at %s", what ? what : "?", where ? where : "?");
    s32_record_write();
}

void s32_record_fatal(const char *message)
{
    if (!r.active || r.fatal[0]) return;
    copy(r.fatal, sizeof(r.fatal), message);
    s32_record_exit("fatal", 70);
    s32_record_write();
}

void s32_record_exit(const char *how, int status)
{
    if (!r.active || r.exit_how[0]) return;
    copy(r.exit_how, sizeof(r.exit_how), how);
    r.exit_status = status;
    char line[256];
    snprintf(line, sizeof(line), "32silicon: ended (%s %d) after %.1f s with %u windows and %lu frames\n", how, status,
             now() - r.started, r.windows, r.frames);
    log_line(line);
}

static void put_string(FILE *f, const char *text)
{
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        if (*p == '"' || *p == '\\') fprintf(f, "\\%c", *p);
        else if (*p < 0x20) fprintf(f, "\\u%04x", *p);
        else fputc(*p, f);
    }
    fputc('"', f);
}

void s32_record_write(void)
{
    if (!r.active) return;
    static pthread_mutex_t writing = PTHREAD_MUTEX_INITIALIZER;
    if (pthread_mutex_trylock(&writing) != 0) return;
    char temporary[1100];
    snprintf(temporary, sizeof(temporary), "%s.%d.tmp", r.path, (int)getpid());
    FILE *f = fopen(temporary, "w");
    if (!f) {
        pthread_mutex_unlock(&writing);
        return;
    }
    fprintf(f, "{\"program\": ");
    put_string(f, r.program);
    fprintf(f, ", \"bundle\": ");
    put_string(f, r.bundle);
    fprintf(f, ", \"identifier\": ");
    put_string(f, r.identifier);
    fprintf(f, ", \"version\": ");
    put_string(f, r.version);
    fprintf(f, ", \"duration\": %.2f, \"first_window\": %.2f, \"first_frame\": %.2f, \"first_frame_cpu\": %.3f, \"frames\": %lu, \"windows\": %u, \"cpu\": %.2f",
            now() - r.started, r.first_window, r.first_frame, r.first_frame_cpu, r.frames, r.windows, cpu_seconds());
    struct memory current = {0};
    double peak_resident = -1, peak_footprint = -1;
    memory_now(&current, &peak_resident, &peak_footprint);
    put_memory(f, "memory", &current);
    if (r.first_frame_memory.resident >= 0) put_memory(f, "first_frame_memory", &r.first_frame_memory);
    if (r.memory_30s.resident >= 0) put_memory(f, "memory_30s", &r.memory_30s);
    fprintf(f, ", \"peak_rss_mb\": %.1f, \"peak_footprint_mb\": %.1f", peak_resident, peak_footprint);
    fprintf(f, ", \"timeline\": [");
    unsigned samples = __atomic_load_n(&r.nsamples, __ATOMIC_ACQUIRE);
    for (unsigned k = 0; k < samples; ++k)
        fprintf(f, "%s[%.2f, %lu, %.3f, %.0f, %.3f]", k ? ", " : "", r.samples[k].t, r.samples[k].frames, r.samples[k].cpu,
                r.samples[k].instructions / 1e6, r.samples[k].pcpu);
    fprintf(f, "]");
    fprintf(f, ", \"missing\": {");
    for (unsigned k = 0; k < r.nmissing; ++k) {
        if (k) fprintf(f, ", ");
        put_string(f, r.missing[k].name);
        fprintf(f, ": %u", r.missing[k].count);
    }
    fprintf(f, "}, \"missing_from\": {");
    for (unsigned k = 0, any = 0; k < r.nmissing; ++k) {
        if (!r.missing[k].library[0]) continue;
        if (any++) fprintf(f, ", ");
        put_string(f, r.missing[k].name);
        fprintf(f, ": ");
        put_string(f, r.missing[k].library);
    }
    fprintf(f, "}, \"alerts\": [");
    for (unsigned k = 0; k < r.nalerts; ++k) {
        if (k) fprintf(f, ", ");
        put_string(f, r.alerts[k]);
    }
    fprintf(f, "], \"crash\": ");
    put_string(f, r.crash);
    fprintf(f, ", \"fatal\": ");
    put_string(f, r.fatal);
    fprintf(f, ", \"exit\": ");
    put_string(f, r.exit_how[0] ? r.exit_how : "running");
    fprintf(f, ", \"status\": %d}\n", r.exit_status);
    fclose(f);
    rename(temporary, r.path);
    r.written = 1;
    pthread_mutex_unlock(&writing);
}

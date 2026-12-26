// sdk: 10.6
// Multiprocessing Services leftovers: notifications to semaphores and event groups, timers armed
// with deltas, durations and absolute times (preserved or not, cancelled or fired), task storage per
// task, MPAllocate and MPBlockClear, MPRemoteCall to the main task, MPExit and the library version.
// Expected output is the same program built natively for arm64.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static TaskStorageIndex slot;
static MPSemaphoreID done;
static volatile int remote_ran, task_saw, task_after_exit;

static void *remote(void *param)
{
    remote_ran = pthread_main_np();
    return (void *)((long)param + 1);
}

static OSStatus task(void *param)
{
    task_saw = (int)(long)MPGetTaskStorageValue(slot);
    MPSetTaskStorageValue(slot, (TaskStorageValue)77);
    task_saw = task_saw * 100 + (int)(long)MPGetTaskStorageValue(slot);
    void *r = MPRemoteCall(remote, (void *)41, kMPOwningProcessRemoteContext);
    task_saw = task_saw * 1000 + (int)(long)r;
    MPSignalSemaphore(done);
    MPExit(5);
    task_after_exit = 1;
    return 0;
}

int main(void)
{
    char *block = MPAllocate(64);
    memset(block, 0xab, 64);
    MPBlockClear(block + 8, 16);
    printf("allocate %d clear %d %d %d\n", block != NULL, block[7] & 0xff, block[8], block[23] | block[24] << 8);
    MPFree(block);

    MPSemaphoreID sem;
    MPEventID event;
    MPCreateSemaphore(10, 0, &sem);
    MPCreateEvent(&event);
    MPNotificationID note;
    printf("notification %d\n", (int)MPCreateNotification(&note));
    printf("modify %d %d\n", (int)MPModifyNotification(note, sem, NULL, NULL, NULL),
           (int)MPModifyNotification(note, event, (void *)0x5, NULL, NULL));
    printf("cause %d\n", (int)MPCauseNotification(note));
    MPEventFlags flags = 0;
    printf("delivered %d %d flags %lx\n", (int)MPWaitOnSemaphore(sem, kDurationImmediate),
           (int)MPWaitForEvent(event, &flags, kDurationImmediate), (unsigned long)flags);
    printf("parameters %d\n", (int)MPModifyNotificationParameters(note, kOpaqueEventID, (void *)0x30, NULL, NULL));
    MPCauseNotification(note);
    MPWaitOnSemaphore(sem, kDurationImmediate);
    MPWaitForEvent(event, &flags, kDurationImmediate);
    printf("new flags %lx\n", (unsigned long)flags);
    printf("delete %d bad %d\n", (int)MPDeleteNotification(note), (int)MPCauseNotification(note));

    MPTimerID timer;
    printf("timer %d\n", (int)MPCreateTimer(&timer));
    printf("notify %d\n", (int)MPSetTimerNotify(timer, sem, NULL, NULL, NULL));
    AbsoluteTime when = DurationToAbsolute(20 * durationMillisecond);
    printf("arm delta %d\n", (int)MPArmTimer(timer, &when, kMPTimeIsDeltaMask | kMPPreserveTimerIDMask));
    printf("fired %d\n", (int)MPWaitOnSemaphore(sem, 2 * durationSecond));
    AbsoluteTime left;
    printf("cancel after fire %d\n", (int)MPCancelTimer(timer, &left));
    MPCreateTimer(&timer);
    MPSetTimerNotify(timer, sem, NULL, NULL, NULL);
    Duration ms = 5000;
    memset(&when, 0, sizeof(when));
    memcpy(&when, &ms, sizeof(ms));
    printf("arm duration %d\n", (int)MPArmTimer(timer, &when, kMPTimeIsDeltaMask | kMPTimeIsDurationMask | kMPPreserveTimerIDMask));
    printf("cancel %d remaining %d\n", (int)MPCancelTimer(timer, &left),
           UnsignedWideToUInt64(AbsoluteToNanoseconds(left)) / 1000000000 == 4);
    printf("not fired %d\n", (int)MPWaitOnSemaphore(sem, 50 * durationMillisecond));
    AbsoluteTime now = UpTime();
    when = AddDurationToAbsolute(10 * durationMillisecond, now);
    printf("arm absolute %d\n", (int)MPArmTimer(timer, &when, 0));
    printf("fired absolute %d\n", (int)MPWaitOnSemaphore(sem, 2 * durationSecond));
    printf("deleted with fire %d\n", (int)MPDeleteTimer(timer));
    MPTimerID other;
    MPCreateTimer(&other);
    MPSetTimerNotify(other, event, (void *)0x100, NULL, NULL);
    when = DurationToAbsolute(10 * durationMillisecond);
    MPArmTimer(other, &when, kMPTimeIsDeltaMask);
    printf("event timer %d", (int)MPWaitForEvent(event, &flags, 2 * durationSecond));
    printf(" flags %lx\n", (unsigned long)flags);

    printf("storage %d", (int)MPAllocateTaskStorageIndex(&slot));
    printf(" set %d get %ld\n", (int)MPSetTaskStorageValue(slot, (TaskStorageValue)12), (long)MPGetTaskStorageValue(slot));
    MPCreateSemaphore(1, 0, &done);
    MPTaskID id;
    MPCreateTask(task, NULL, 0, NULL, NULL, NULL, 0, &id);
    for (int k = 0; k < 400 && MPWaitOnSemaphore(done, kDurationImmediate); ++k)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);
    for (int k = 0; k < 20; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);
    printf("task saw %d remote on main %d after exit %d main value %ld\n", task_saw, remote_ran, task_after_exit,
           (long)MPGetTaskStorageValue(slot));
    printf("free storage %d again %d\n", (int)MPDeallocateTaskStorageIndex(slot), (int)MPDeallocateTaskStorageIndex(slot));
    printf("main remote %ld\n", (long)MPRemoteCall(remote, (void *)1, kMPOwningProcessRemoteContext));

    const char *version = NULL;
    UInt32 major = 0, minor = 0, release = 0, revision = 0;
    _MPLibraryVersion(&version, &major, &minor, &release, &revision);
    printf("library %s %u.%u.%u.%u\n", version ? version : "(null)", (unsigned)major, (unsigned)minor, (unsigned)release,
           (unsigned)revision);
    printf("compatible %d %d\n", _MPLibraryIsCompatible(version, major, minor, release, revision),
           _MPLibraryIsCompatible(version, major + 1, 0, 0, 0));
    return 0;
}

// sdk: 10.6
// The Thread Manager's cooperative threads (Threads.h; Inside Macintosh: Thread Manager): only one
// thread runs at a time and switches happen only when the running thread yields, stops itself or
// ends. Creation, ordering of round-robin yields, results stored through threadResult, suspended
// threads, states, explicit yields, custom schedulers, switchers, terminators, debugger procs,
// disposing other threads, pools, stack sizes, task refs, and threads run from the main run loop.
// The host's Thread Manager aborts when called (a native probe raises SIGABRT), so the expected
// output follows the documentation and docs/bridges/cf-cg-misc.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static char trace[256];
static void mark(const char *s) { strncat(trace, s, sizeof(trace) - strlen(trace) - 1); }

static voidPtr worker(void *param)
{
    const char *name = param;
    for (int k = 0; k < 3; ++k) {
        char step[8];
        snprintf(step, sizeof(step), "%s%d ", name, k);
        mark(step);
        YieldToAnyThread();
    }
    return (voidPtr)(long)name[0];
}

static voidPtr stopper(void *param)
{
    mark("s0 ");
    SetThreadState(kCurrentThreadID, kStoppedThreadState, kNoThreadID);
    mark("s1 ");
    return (voidPtr)7;
}

static int switches_in, switches_out, terminated;
static ThreadID terminated_id;
static pascal void switched_in(ThreadID id, void *param) { ++switches_in; }
static pascal void switched_out(ThreadID id, void *param) { ++switches_out; }
static pascal void terminator(ThreadID id, void *param)
{
    ++terminated;
    terminated_id = id;
}

static ThreadID favourite, main_id;
static int scheduled;
static pascal ThreadID scheduler(SchedulerInfoRecPtr info)
{
    ++scheduled;
    return info->CurrentThreadID == main_id ? favourite : kNoThreadID;
}

static int debug_new, debug_dispose;
static pascal void debugger_new(ThreadID id) { ++debug_new; }
static pascal void debugger_dispose(ThreadID id) { ++debug_dispose; }

static voidPtr quiet(void *param)
{
    mark(param);
    return NULL;
}

static voidPtr looper(void *param)
{
    for (;;) {
        ++*(int *)param;
        YieldToAnyThread();
    }
    return NULL;
}

int main(void)
{
    ThreadID self = 0;
    printf("current %d %d\n", GetCurrentThread(&self), self != kNoThreadID);
    ThreadState state = 9;
    printf("main state %d %d\n", GetThreadState(kCurrentThreadID, &state), state);
    Size stack = 0;
    printf("default stack %d %ld\n", GetDefaultThreadStackSize(kCooperativeThread, &stack), (long)stack);
    ThreadID a = 0, b = 0;
    voidPtr ra = 0, rb = 0;
    printf("new %d %d\n", NewThread(kCooperativeThread, worker, "a", 0, kCreateIfNeeded, &ra, &a),
           NewThread(kCooperativeThread, worker, "b", 0, kCreateIfNeeded, &rb, &b));
    UInt32 space = 0;
    printf("stack space %d %d", ThreadCurrentStackSpace(kApplicationThreadID, &space), space > 1024);
    printf(" new thread %d %d\n", ThreadCurrentStackSpace(a, &space), space > 1024);
    printf("ids distinct %d not special %d\n", a != b, a > kApplicationThreadID && b > kApplicationThreadID);
    GetThreadState(a, &state);
    printf("new state %d trace '%s'\n", state, trace);
    for (int k = 0; k < 5; ++k) {
        mark("m ");
        YieldToAnyThread();
    }
    printf("trace '%s'\n", trace);
    printf("results %c %c gone %d\n", (char)(long)ra, (char)(long)rb, GetThreadState(a, &state));

    trace[0] = 0;
    ThreadID s = 0;
    voidPtr rs = 0;
    NewThread(kCooperativeThread, stopper, NULL, 0, kNewSuspend, &rs, &s);
    GetThreadState(s, &state);
    printf("suspended %d trace '%s'\n", state, trace);
    YieldToAnyThread();
    printf("still suspended '%s'\n", trace);
    printf("ready %d\n", SetThreadState(s, kReadyThreadState, kNoThreadID));
    YieldToThread(s);
    GetThreadState(s, &state);
    printf("stopped itself %d trace '%s'\n", state, trace);
    printf("wake %d\n", SetThreadState(s, kReadyThreadState, s));
    printf("after wake '%s' result %ld\n", trace, (long)rs);
    YieldToAnyThread();
    printf("after a yield '%s' result %ld\n", trace, (long)rs);
    printf("stop main alone %d\n", SetThreadState(kCurrentThreadID, kStoppedThreadState, kNoThreadID));
    printf("bad thread %d %d\n", GetThreadState(12345, &state), YieldToThread(12345));

    trace[0] = 0;
    ThreadID q = 0;
    NewThread(kCooperativeThread, quiet, "q ", 0, 0, NULL, &q);
    SetThreadSwitcher(q, NewThreadSwitchUPP(switched_in), NULL, true);
    SetThreadSwitcher(q, NewThreadSwitchUPP(switched_out), NULL, false);
    SetThreadTerminator(q, NewThreadTerminationUPP(terminator), NULL);
    YieldToAnyThread();
    printf("switcher in %d terminated %d same %d trace '%s'\n", switches_in, terminated, terminated_id == q, trace);

    trace[0] = 0;
    ThreadID x = 0, y = 0;
    NewThread(kCooperativeThread, quiet, "x ", 0, 0, NULL, &x);
    NewThread(kCooperativeThread, quiet, "y ", 0, 0, NULL, &y);
    favourite = y;
    main_id = self;
    SetThreadScheduler(NewThreadSchedulerUPP(scheduler));
    YieldToAnyThread();
    printf("scheduler picked '%s' called %d\n", trace, scheduled > 0);
    SetThreadScheduler(NULL);
    YieldToAnyThread();
    printf("then '%s'\n", trace);

    SetDebuggerNotificationProcs(NewDebuggerNewThreadUPP(debugger_new), NewDebuggerDisposeThreadUPP(debugger_dispose), NULL);
    ThreadID d = 0;
    voidPtr rd = (voidPtr)1;
    NewThread(kCooperativeThread, quiet, "d ", 0, kNewSuspend, &rd, &d);
    SetThreadTerminator(d, NewThreadTerminationUPP(terminator), NULL);
    printf("dispose other %d result %ld terminated %d debugger %d %d\n", DisposeThread(d, (void *)42, false), (long)rd,
           terminated, debug_new, debug_dispose);
    printf("dispose again %d main %d\n", DisposeThread(d, NULL, false), DisposeThread(kApplicationThreadID, NULL, false));
    SetDebuggerNotificationProcs(NULL, NULL, NULL);

    SInt16 count = -1;
    printf("pool %d", CreateThreadPool(kCooperativeThread, 2, 0));
    GetFreeThreadCount(kCooperativeThread, &count);
    printf(" free %d", count);
    ThreadID p = 0;
    NewThread(kCooperativeThread, quiet, "p ", 0, kUsePremadeThread, NULL, &p);
    GetSpecificFreeThreadCount(kCooperativeThread, 0, &count);
    printf(" after %d", count);
    CreateThreadPool(kCooperativeThread, 0, 0);
    ThreadID p2 = 0, p3 = 0;
    OSErr e2 = NewThread(kCooperativeThread, quiet, "p ", 0, kUsePremadeThread, NULL, &p2);
    OSErr e3 = NewThread(kCooperativeThread, quiet, "p ", 0, kUsePremadeThread, NULL, &p3);
    printf(" premade %d then %d\n", e2, e3);
    printf("preemptive %d\n", NewThread(kPreemptiveThread, quiet, "z", 0, 0, NULL, &p3));
    YieldToAnyThread();
    YieldToAnyThread();

    ThreadTaskRef task = NULL;
    printf("task %d %d\n", GetThreadCurrentTaskRef(&task), task != NULL);
    ThreadID t = 0;
    NewThread(kCooperativeThread, quiet, "t ", 0, kNewSuspend, NULL, &t);
    GetThreadStateGivenTaskRef(task, t, &state);
    printf("given task %d ready %d", state, SetThreadReadyGivenTaskRef(task, t));
    GetThreadStateGivenTaskRef(task, t, &state);
    printf(" now %d again %d bad task %d\n", state, SetThreadReadyGivenTaskRef(task, t),
           GetThreadStateGivenTaskRef((ThreadTaskRef)99, t, &state));
    printf("critical %d %d %d\n", ThreadBeginCritical(), ThreadEndCritical(),
           SetThreadStateEndCritical(kCurrentThreadID, kRunningThreadState, kNoThreadID));
    YieldToAnyThread();

    int loops = 0;
    ThreadID l = 0;
    NewThread(kCooperativeThread, looper, &loops, 0, 0, NULL, &l);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    printf("run loop gave time %d\n", loops > 0);
    DisposeThread(l, NULL, false);
    int before = loops;
    YieldToAnyThread();
    printf("disposed looper stopped %d\n", loops == before);
    return 0;
}

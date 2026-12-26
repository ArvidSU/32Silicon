// sdk: 10.6
// Cooperative threads and what their switch routines see.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
static char tr[900];

static void mark(const char *s)
{
    strncat(tr, s, sizeof tr - strlen(tr) - 1);
}

static ThreadID ids[4];
static int cnt = 3;

static voidPtr multi(void *p)
{
    int n = (int)p;
    char b[8];
    for (int i = 0; i < cnt; i++) {
        snprintf(b, 8, "%d.%d ", n, i);
        mark(b);
        YieldToAnyThread();
    }
    snprintf(b, 8, "%dx ", n);
    mark(b);
    return 0;
}

static void mk(int n)
{
    tr[0] = 0;
    for (int i = 0; i < n; i++)
        NewThread(kCooperativeThread, multi, (void *)i, 0, 0, 0, &ids[i]);
}

static void drain(void)
{
    for (int i = 0; i < 12; i++) {
        mark("| ");
        YieldToAnyThread();
    }
    int n = strlen(tr);
    while (n > 2 && !strcmp(tr + n - 4, "| | "))
        tr[n -= 2] = 0;
    printf("%s\n", tr);
}

int main(void)
{
    mk(3);
    drain();
    mk(3);
    YieldToThread(ids[0]);
    drain();
    mk(3);
    YieldToThread(ids[2]);
    drain();
    mk(3);
    YieldToThread(ids[1]);
    mark("| ");
    YieldToThread(ids[1]);
    mark("| ");
    YieldToThread(ids[1]);
    mark("| ");
    YieldToThread(ids[1]);
    drain();
    mk(3);
    SetThreadState(ids[0], kStoppedThreadState, 0);
    SetThreadState(ids[0], kReadyThreadState, 0);
    drain();
    mk(3);
    SetThreadState(ids[0], kReadyThreadState, 0);
    drain();
    mk(2);
    YieldToAnyThread();
    SetThreadState(kCurrentThreadID, kReadyThreadState, ids[1]);
    mark("| ");
    SetThreadState(kCurrentThreadID, kRunningThreadState, ids[1]);
    mark("| ");
    drain();
    mk(4);
    DisposeThread(ids[1], 0, 0);
    drain();
    mk(3);
    SetThreadState(kCurrentThreadID, kStoppedThreadState, ids[1]);
    mark("back ");
    drain();
    cnt = 0;
    mk(3);
    drain();
    mk(3);
    YieldToThread(ids[1]);
    drain();
    cnt = 1;
    mk(3);
    drain();
    mk(3);
    YieldToThread(ids[2]);
    drain();
    return 0;
}

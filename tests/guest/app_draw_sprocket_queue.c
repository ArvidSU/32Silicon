// sdk: 10.6
// framework: Carbon
// framework: DrawSprocket
// DrawSprocket contexts queued behind one another and switched, their frequency, disposing one and shutting down.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <DrawSprocket/DrawSprocket.h>
#include <stdio.h>
#include <string.h>

static DSpContextAttributes wish(int width, int height, int depth)
{
    DSpContextAttributes a;
    memset(&a, 0, sizeof(a));
    a.displayWidth = width, a.displayHeight = height;
    a.displayBestDepth = a.backBufferBestDepth = a.displayDepthMask = a.backBufferDepthMask = depth;
    a.colorNeeds = kDSpColorNeeds_Require;
    a.pageCount = 2;
    return a;
}

static void states(const char *when, DSpContextReference one, DSpContextReference two)
{
    DSpContextState a = 9, b = 9;
    DSpContextReference now = NULL;
    printf("%s: states %d", when, (int)DSpContext_GetState(one, &a));
    printf(" %d", (int)a);
    printf(" %d", (int)DSpContext_GetState(two, &b));
    printf(" %d", (int)b);
    printf(" current %d", (int)DSpGetCurrentContext((DisplayIDType)CGMainDisplayID(), &now));
    printf(" %s\n", now == one ? "first" : now == two ? "second" : now ? "other" : "none");
}

int main(void)
{
    setbuf(stdout, NULL);
    printf("startup %d\n", (int)DSpStartup());
    DSpContextAttributes a = wish(640, 480, 32), b = wish(800, 600, 32);
    DSpContextReference one = NULL, two = NULL;
    printf("find %d", (int)DSpFindBestContext(&a, &one));
    printf(" %d different %d\n", (int)DSpFindBestContext(&b, &two), one != two);
    Fixed frequency = 0;
    printf("frequency %d\n", (int)DSpContext_GetMonitorFrequency(one, &frequency));
    fprintf(stderr, "frequency %f\n", frequency / 65536.0);
    printf("frequency of nothing %d\n", (int)DSpContext_GetMonitorFrequency(NULL, &frequency));
    printf("queue before reserving %d\n", (int)DSpContext_Queue(one, two, &b));
    printf("switch before reserving %d\n", (int)DSpContext_Switch(one, two));
    states("not reserved", one, two);
    printf("reserve %d\n", (int)DSpContext_Reserve(one, &a));
    printf("queue %d", (int)DSpContext_Queue(one, two, &b));
    printf(" nothing %d", (int)DSpContext_Queue(one, NULL, &b));
    printf(" behind nothing %d\n", (int)DSpContext_Queue(NULL, two, &b));
    states("queued", one, two);
    printf("active %d\n", (int)DSpContext_SetState(one, kDSpContextState_Active));
    states("first active", one, two);
    printf("switch %d\n", (int)DSpContext_Switch(one, two));
    states("switched", one, two);
    printf("switch back %d\n", (int)DSpContext_Switch(two, one));
    states("back", one, two);
    printf("inactive %d", (int)DSpContext_SetState(one, kDSpContextState_Inactive));
    printf(" %d\n", (int)DSpContext_SetState(two, kDSpContextState_Inactive));
    printf("release %d", (int)DSpContext_Release(one));
    printf(" %d\n", (int)DSpContext_Release(two));
    printf("dispose nothing %d\n", (int)DSpContext_Dispose(NULL));
    printf("shutdown %d\n", (int)DSpShutdown());
    printf("shutdown again %d\n", (int)DSpShutdown());
    return 0;
}

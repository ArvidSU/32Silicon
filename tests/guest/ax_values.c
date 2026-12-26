// sdk: 10.6
// Accessibility values and elements that need no accessibility trust: AXValue round trips
// for every type, element creation and process IDs, observers and their run loop sources,
// Expected output is the host running the same
// program natively (clang -arch arm64), which is not trusted for accessibility. See
// docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <unistd.h>

static void callback(AXObserverRef observer, AXUIElementRef element, CFStringRef notification, void *refcon) {}

int main(void)
{
    CGPoint p = {1.5f, -2.25f}, p2 = {0, 0};
    CGSize s = {3, 4}, s2 = {0, 0};
    CGRect r = {{5, 6}, {7, 8}}, r2;
    CFRange range = {9, 10}, range2 = {0, 0};
    AXError e = kAXErrorNoValue, e2 = 0;
    AXValueRef vp = AXValueCreate(kAXValueCGPointType, &p), vs = AXValueCreate(kAXValueCGSizeType, &s);
    AXValueRef vr = AXValueCreate(kAXValueCGRectType, &r), vg = AXValueCreate(kAXValueCFRangeType, &range);
    AXValueRef ve = AXValueCreate(kAXValueAXErrorType, &e);
    printf("types %d %d %d %d %d\n", (int)AXValueGetType(vp), (int)AXValueGetType(vs), (int)AXValueGetType(vr),
           (int)AXValueGetType(vg), (int)AXValueGetType(ve));
    printf("point %d %.2f %.2f\n", AXValueGetValue(vp, kAXValueCGPointType, &p2), p2.x, p2.y);
    printf("size %d %.0f %.0f\n", AXValueGetValue(vs, kAXValueCGSizeType, &s2), s2.width, s2.height);
    printf("rect %d %.0f %.0f %.0f %.0f\n", AXValueGetValue(vr, kAXValueCGRectType, &r2), r2.origin.x, r2.origin.y,
           r2.size.width, r2.size.height);
    printf("range %d %ld %ld\n", AXValueGetValue(vg, kAXValueCFRangeType, &range2), (long)range2.location,
           (long)range2.length);
    printf("error %d %d\n", AXValueGetValue(ve, kAXValueAXErrorType, &e2), (int)e2);
    printf("wrong type %d\n", AXValueGetValue(vp, kAXValueCGSizeType, &s2));
    AXUIElementRef system = AXUIElementCreateSystemWide(), app = AXUIElementCreateApplication(getpid());
    pid_t pid = 0;
    printf("elements %d %d pid %d %d\n", system != NULL, app != NULL, (int)AXUIElementGetPid(app, &pid), pid == getpid());
    printf("timeout %d\n", (int)AXUIElementSetMessagingTimeout(app, 1.0f));
    AXObserverRef observer = NULL;
    printf("observer %d %d", (int)AXObserverCreate(getpid(), callback, &observer), observer != NULL);
    printf(" source %d\n", observer && AXObserverGetRunLoopSource(observer) != NULL);
    printf("remove missing %d\n", observer ? (int)AXObserverRemoveNotification(observer, system, kAXWindowCreatedNotification) : 0);
    return 0;
}

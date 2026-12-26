// sdk: 10.6
#include <Carbon/Carbon.h>
#include <stdio.h>

int main(void)
{
    HIViewRef view = NULL;
    OSStatus err = HITextViewCreate(NULL, 0, kTXNWantVScrollBarMask, &view);
    TXNObject txn = view ? HITextViewGetTXNObject(view) : NULL;
    static const char text[] = "The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog. "
                               "The quick brown fox jumps over the lazy dog.";
    if (txn) TXNSetData(txn, kTXNTextData, text, sizeof(text) - 1, kTXNStartOffset, kTXNEndOffset);
    HIRect frame = CGRectMake(0, 0, 300, 100);
    HIViewSetFrame(view, &frame);
    HIRect r = CGRectZero;
    OSStatus got = txn ? TXNGetHIRect(txn, kTXNTextRectKey, &r) : -1;
    printf("create %d, text rect %d, wraps at the view %d\n", (int)err, (int)got,
           r.size.width > 150 && r.size.width <= 300);
    return 0;
}

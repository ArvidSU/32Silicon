// sdk: 10.6
// Every callback type of ApplicationServices that has New, Invoke and Dispose functions: what the callback is given and what comes back.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

#undef NewATSCubicClosePathUPP
#undef InvokeATSCubicClosePathUPP
#undef DisposeATSCubicClosePathUPP
#undef NewATSCubicCurveToUPP
#undef InvokeATSCubicCurveToUPP
#undef DisposeATSCubicCurveToUPP
#undef NewATSCubicLineToUPP
#undef InvokeATSCubicLineToUPP
#undef DisposeATSCubicLineToUPP
#undef NewATSCubicMoveToUPP
#undef InvokeATSCubicMoveToUPP
#undef DisposeATSCubicMoveToUPP
#undef NewATSQuadraticClosePathUPP
#undef InvokeATSQuadraticClosePathUPP
#undef DisposeATSQuadraticClosePathUPP
#undef NewATSQuadraticCurveUPP
#undef InvokeATSQuadraticCurveUPP
#undef DisposeATSQuadraticCurveUPP
#undef NewATSQuadraticLineUPP
#undef InvokeATSQuadraticLineUPP
#undef DisposeATSQuadraticLineUPP
#undef NewATSQuadraticNewPathUPP
#undef InvokeATSQuadraticNewPathUPP
#undef DisposeATSQuadraticNewPathUPP
#undef NewCMBitmapCallBackUPP
#undef InvokeCMBitmapCallBackUPP
#undef DisposeCMBitmapCallBackUPP
extern CMBitmapCallBackUPP NewCMBitmapCallBackUPP(CMBitmapCallBackProcPtr);
extern Boolean InvokeCMBitmapCallBackUPP(SInt32 progress, void * refCon, CMBitmapCallBackUPP);
extern void DisposeCMBitmapCallBackUPP(CMBitmapCallBackUPP);
#undef NewCMConcatCallBackUPP
#undef InvokeCMConcatCallBackUPP
#undef DisposeCMConcatCallBackUPP
extern CMConcatCallBackUPP NewCMConcatCallBackUPP(CMConcatCallBackProcPtr);
extern Boolean InvokeCMConcatCallBackUPP(SInt32 progress, void * refCon, CMConcatCallBackUPP);
extern void DisposeCMConcatCallBackUPP(CMConcatCallBackUPP);
#undef NewCMFlattenUPP
#undef InvokeCMFlattenUPP
#undef DisposeCMFlattenUPP
extern CMFlattenUPP NewCMFlattenUPP(CMFlattenProcPtr);
extern OSErr InvokeCMFlattenUPP(SInt32 command, long * size, void * data, void * refCon, CMFlattenUPP);
extern void DisposeCMFlattenUPP(CMFlattenUPP);
#undef NewCMMIterateUPP
#undef InvokeCMMIterateUPP
#undef DisposeCMMIterateUPP
extern CMMIterateUPP NewCMMIterateUPP(CMMIterateProcPtr);
extern OSErr InvokeCMMIterateUPP(CMMInfo * iterateData, void * refCon, CMMIterateUPP);
extern void DisposeCMMIterateUPP(CMMIterateUPP);
#undef NewCMProfileAccessUPP
#undef InvokeCMProfileAccessUPP
#undef DisposeCMProfileAccessUPP
extern CMProfileAccessUPP NewCMProfileAccessUPP(CMProfileAccessProcPtr);
extern OSErr InvokeCMProfileAccessUPP(SInt32 command, SInt32 offset, SInt32 * size, void * data, void * refCon, CMProfileAccessUPP);
extern void DisposeCMProfileAccessUPP(CMProfileAccessUPP);
#undef NewCMProfileFilterUPP
#undef InvokeCMProfileFilterUPP
#undef DisposeCMProfileFilterUPP
extern CMProfileFilterUPP NewCMProfileFilterUPP(CMProfileFilterProcPtr);
extern Boolean InvokeCMProfileFilterUPP(CMProfileRef prof, void * refCon, CMProfileFilterUPP);
extern void DisposeCMProfileFilterUPP(CMProfileFilterUPP);
#undef NewCMProfileIterateUPP
#undef InvokeCMProfileIterateUPP
#undef DisposeCMProfileIterateUPP
extern CMProfileIterateUPP NewCMProfileIterateUPP(CMProfileIterateProcPtr);
extern OSErr InvokeCMProfileIterateUPP(CMProfileIterateData * iterateData, void * refCon, CMProfileIterateUPP);
extern void DisposeCMProfileIterateUPP(CMProfileIterateUPP);
#undef NewCalcColorTableUPP
#undef InvokeCalcColorTableUPP
#undef DisposeCalcColorTableUPP
#undef NewColorComplementUPP
#undef InvokeColorComplementUPP
#undef DisposeColorComplementUPP
#undef NewColorSearchUPP
#undef InvokeColorSearchUPP
#undef DisposeColorSearchUPP
#undef NewDMComponentListIteratorUPP
#undef InvokeDMComponentListIteratorUPP
#undef DisposeDMComponentListIteratorUPP
#undef NewDMDisplayListIteratorUPP
#undef InvokeDMDisplayListIteratorUPP
#undef DisposeDMDisplayListIteratorUPP
#undef NewDMDisplayModeListIteratorUPP
#undef InvokeDMDisplayModeListIteratorUPP
#undef DisposeDMDisplayModeListIteratorUPP
#undef NewDMExtendedNotificationUPP
#undef InvokeDMExtendedNotificationUPP
#undef DisposeDMExtendedNotificationUPP
#undef NewDMNotificationUPP
#undef InvokeDMNotificationUPP
#undef DisposeDMNotificationUPP
#undef NewDMProfileListIteratorUPP
#undef InvokeDMProfileListIteratorUPP
#undef DisposeDMProfileListIteratorUPP
#undef NewDeviceLoopDrawingUPP
#undef InvokeDeviceLoopDrawingUPP
#undef DisposeDeviceLoopDrawingUPP
#undef NewDisposeColorPickMethodUPP
#undef InvokeDisposeColorPickMethodUPP
#undef DisposeDisposeColorPickMethodUPP
#undef NewDragGrayRgnUPP
#undef InvokeDragGrayRgnUPP
#undef DisposeDragGrayRgnUPP
#undef NewFMFontCallbackFilterUPP
#undef InvokeFMFontCallbackFilterUPP
#undef DisposeFMFontCallbackFilterUPP
#undef NewInitPickMethodUPP
#undef InvokeInitPickMethodUPP
#undef DisposeInitPickMethodUPP
#undef NewPMIdleUPP
#undef InvokePMIdleUPP
#undef DisposePMIdleUPP
extern PMIdleUPP NewPMIdleUPP(PMIdleProcPtr);
extern void InvokePMIdleUPP(PMIdleUPP);
extern void DisposePMIdleUPP(PMIdleUPP);
#undef NewQDArcUPP
#undef InvokeQDArcUPP
#undef DisposeQDArcUPP
#undef NewQDBitsUPP
#undef InvokeQDBitsUPP
#undef DisposeQDBitsUPP
#undef NewQDCommentUPP
#undef InvokeQDCommentUPP
#undef DisposeQDCommentUPP
#undef NewQDGetPicUPP
#undef InvokeQDGetPicUPP
#undef DisposeQDGetPicUPP
#undef NewQDJShieldCursorUPP
#undef InvokeQDJShieldCursorUPP
#undef DisposeQDJShieldCursorUPP
#undef NewQDLineUPP
#undef InvokeQDLineUPP
#undef DisposeQDLineUPP
#undef NewQDOpcodeUPP
#undef InvokeQDOpcodeUPP
#undef DisposeQDOpcodeUPP
#undef NewQDOvalUPP
#undef InvokeQDOvalUPP
#undef DisposeQDOvalUPP
#undef NewQDPolyUPP
#undef InvokeQDPolyUPP
#undef DisposeQDPolyUPP
#undef NewQDPutPicUPP
#undef InvokeQDPutPicUPP
#undef DisposeQDPutPicUPP
#undef NewQDRRectUPP
#undef InvokeQDRRectUPP
#undef DisposeQDRRectUPP
#undef NewQDRectUPP
#undef InvokeQDRectUPP
#undef DisposeQDRectUPP
#undef NewQDRgnUPP
#undef InvokeQDRgnUPP
#undef DisposeQDRgnUPP
#undef NewQDStdGlyphsUPP
#undef InvokeQDStdGlyphsUPP
#undef DisposeQDStdGlyphsUPP
#undef NewQDTextUPP
#undef InvokeQDTextUPP
#undef DisposeQDTextUPP
#undef NewQDTxMeasUPP
#undef InvokeQDTxMeasUPP
#undef DisposeQDTxMeasUPP
#undef NewRecordColorsUPP
#undef InvokeRecordColorsUPP
#undef DisposeRecordColorsUPP
#undef NewRedrawBackgroundUPP
#undef InvokeRedrawBackgroundUPP
#undef DisposeRedrawBackgroundUPP
#undef NewRegionToRectsUPP
#undef InvokeRegionToRectsUPP
#undef DisposeRegionToRectsUPP
#undef NewSpeechDoneUPP
#undef InvokeSpeechDoneUPP
#undef DisposeSpeechDoneUPP
#undef NewSpeechErrorUPP
#undef InvokeSpeechErrorUPP
#undef DisposeSpeechErrorUPP
#undef NewSpeechPhonemeUPP
#undef InvokeSpeechPhonemeUPP
#undef DisposeSpeechPhonemeUPP
#undef NewSpeechSyncUPP
#undef InvokeSpeechSyncUPP
#undef DisposeSpeechSyncUPP
#undef NewSpeechTextDoneUPP
#undef InvokeSpeechTextDoneUPP
#undef DisposeSpeechTextDoneUPP
#undef NewSpeechWordUPP
#undef InvokeSpeechWordUPP
#undef DisposeSpeechWordUPP

static char block[256];
static long at(const void *p) { return (const char *)p - block; }

static OSStatus myATSCubicClosePathUPP(void * callBackDataPtr)
{
    printf("  called +%ld\n", at(callBackDataPtr));
    return -654321;
}

static void testATSCubicClosePathUPP(void)
{
    ATSCubicClosePathUPP upp = NewATSCubicClosePathUPP(myATSCubicClosePathUPP);
    printf("ATSCubicClosePathUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeATSCubicClosePathUPP((void *)(block + 8), upp));
    DisposeATSCubicClosePathUPP(upp);
}

static OSStatus myATSCubicCurveToUPP(const Float32Point * pt1, const Float32Point * pt2, const Float32Point * pt3, void * callBackDataPtr)
{
    printf("  called +%ld +%ld +%ld +%ld\n", at(pt1), at(pt2), at(pt3), at(callBackDataPtr));
    return -654321;
}

static void testATSCubicCurveToUPP(void)
{
    ATSCubicCurveToUPP upp = NewATSCubicCurveToUPP(myATSCubicCurveToUPP);
    printf("ATSCubicCurveToUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeATSCubicCurveToUPP((void *)(block + 8), (void *)(block + 16), (void *)(block + 24), (void *)(block + 32), upp));
    DisposeATSCubicCurveToUPP(upp);
}

static OSStatus myATSCubicLineToUPP(const Float32Point * pt, void * callBackDataPtr)
{
    printf("  called +%ld +%ld\n", at(pt), at(callBackDataPtr));
    return -654321;
}

static void testATSCubicLineToUPP(void)
{
    ATSCubicLineToUPP upp = NewATSCubicLineToUPP(myATSCubicLineToUPP);
    printf("ATSCubicLineToUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeATSCubicLineToUPP((void *)(block + 8), (void *)(block + 16), upp));
    DisposeATSCubicLineToUPP(upp);
}

static OSStatus myATSCubicMoveToUPP(const Float32Point * pt, void * callBackDataPtr)
{
    printf("  called +%ld +%ld\n", at(pt), at(callBackDataPtr));
    return -654321;
}

static void testATSCubicMoveToUPP(void)
{
    ATSCubicMoveToUPP upp = NewATSCubicMoveToUPP(myATSCubicMoveToUPP);
    printf("ATSCubicMoveToUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeATSCubicMoveToUPP((void *)(block + 8), (void *)(block + 16), upp));
    DisposeATSCubicMoveToUPP(upp);
}

static OSStatus myATSQuadraticClosePathUPP(void * callBackDataPtr)
{
    printf("  called +%ld\n", at(callBackDataPtr));
    return -654321;
}

static void testATSQuadraticClosePathUPP(void)
{
    ATSQuadraticClosePathUPP upp = NewATSQuadraticClosePathUPP(myATSQuadraticClosePathUPP);
    printf("ATSQuadraticClosePathUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeATSQuadraticClosePathUPP((void *)(block + 8), upp));
    DisposeATSQuadraticClosePathUPP(upp);
}

static OSStatus myATSQuadraticCurveUPP(const Float32Point * pt1, const Float32Point * controlPt, const Float32Point * pt2, void * callBackDataPtr)
{
    printf("  called +%ld +%ld +%ld +%ld\n", at(pt1), at(controlPt), at(pt2), at(callBackDataPtr));
    return -654321;
}

static void testATSQuadraticCurveUPP(void)
{
    ATSQuadraticCurveUPP upp = NewATSQuadraticCurveUPP(myATSQuadraticCurveUPP);
    printf("ATSQuadraticCurveUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeATSQuadraticCurveUPP((void *)(block + 8), (void *)(block + 16), (void *)(block + 24), (void *)(block + 32), upp));
    DisposeATSQuadraticCurveUPP(upp);
}

static OSStatus myATSQuadraticLineUPP(const Float32Point * pt1, const Float32Point * pt2, void * callBackDataPtr)
{
    printf("  called +%ld +%ld +%ld\n", at(pt1), at(pt2), at(callBackDataPtr));
    return -654321;
}

static void testATSQuadraticLineUPP(void)
{
    ATSQuadraticLineUPP upp = NewATSQuadraticLineUPP(myATSQuadraticLineUPP);
    printf("ATSQuadraticLineUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeATSQuadraticLineUPP((void *)(block + 8), (void *)(block + 16), (void *)(block + 24), upp));
    DisposeATSQuadraticLineUPP(upp);
}

static OSStatus myATSQuadraticNewPathUPP(void * callBackDataPtr)
{
    printf("  called +%ld\n", at(callBackDataPtr));
    return -654321;
}

static void testATSQuadraticNewPathUPP(void)
{
    ATSQuadraticNewPathUPP upp = NewATSQuadraticNewPathUPP(myATSQuadraticNewPathUPP);
    printf("ATSQuadraticNewPathUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeATSQuadraticNewPathUPP((void *)(block + 8), upp));
    DisposeATSQuadraticNewPathUPP(upp);
}

static Boolean myCMBitmapCallBackUPP(SInt32 progress, void * refCon)
{
    printf("  called %ld +%ld\n", (long)progress, at(refCon));
    return true;
}

static void testCMBitmapCallBackUPP(void)
{
    CMBitmapCallBackUPP upp = NewCMBitmapCallBackUPP(myCMBitmapCallBackUPP);
    printf("CMBitmapCallBackUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeCMBitmapCallBackUPP(-100000, (void *)(block + 16), upp));
    DisposeCMBitmapCallBackUPP(upp);
}

static Boolean myCMConcatCallBackUPP(SInt32 progress, void * refCon)
{
    printf("  called %ld +%ld\n", (long)progress, at(refCon));
    return true;
}

static void testCMConcatCallBackUPP(void)
{
    CMConcatCallBackUPP upp = NewCMConcatCallBackUPP(myCMConcatCallBackUPP);
    printf("CMConcatCallBackUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeCMConcatCallBackUPP(-100000, (void *)(block + 16), upp));
    DisposeCMConcatCallBackUPP(upp);
}

static OSErr myCMFlattenUPP(SInt32 command, long * size, void * data, void * refCon)
{
    printf("  called %ld +%ld +%ld +%ld\n", (long)command, at(size), at(data), at(refCon));
    return -321;
}

static void testCMFlattenUPP(void)
{
    CMFlattenUPP upp = NewCMFlattenUPP(myCMFlattenUPP);
    printf("CMFlattenUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeCMFlattenUPP(-100000, (void *)(block + 16), (void *)(block + 24), (void *)(block + 32), upp));
    DisposeCMFlattenUPP(upp);
}

static OSErr myCMMIterateUPP(CMMInfo * iterateData, void * refCon)
{
    printf("  called +%ld +%ld\n", at(iterateData), at(refCon));
    return -321;
}

static void testCMMIterateUPP(void)
{
    CMMIterateUPP upp = NewCMMIterateUPP(myCMMIterateUPP);
    printf("CMMIterateUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeCMMIterateUPP((void *)(block + 8), (void *)(block + 16), upp));
    DisposeCMMIterateUPP(upp);
}

static OSErr myCMProfileAccessUPP(SInt32 command, SInt32 offset, SInt32 * size, void * data, void * refCon)
{
    printf("  called %ld %ld +%ld +%ld +%ld\n", (long)command, (long)offset, at(size), at(data), at(refCon));
    return -321;
}

static void testCMProfileAccessUPP(void)
{
    CMProfileAccessUPP upp = NewCMProfileAccessUPP(myCMProfileAccessUPP);
    printf("CMProfileAccessUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeCMProfileAccessUPP(-100000, -100001, (void *)(block + 24), (void *)(block + 32), (void *)(block + 40), upp));
    DisposeCMProfileAccessUPP(upp);
}

static Boolean myCMProfileFilterUPP(CMProfileRef prof, void * refCon)
{
    printf("  called +%ld +%ld\n", at(prof), at(refCon));
    return true;
}

static void testCMProfileFilterUPP(void)
{
    CMProfileFilterUPP upp = NewCMProfileFilterUPP(myCMProfileFilterUPP);
    printf("CMProfileFilterUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeCMProfileFilterUPP((void *)(block + 8), (void *)(block + 16), upp));
    DisposeCMProfileFilterUPP(upp);
}

static OSErr myCMProfileIterateUPP(CMProfileIterateData * iterateData, void * refCon)
{
    printf("  called +%ld +%ld\n", at(iterateData), at(refCon));
    return -321;
}

static void testCMProfileIterateUPP(void)
{
    CMProfileIterateUPP upp = NewCMProfileIterateUPP(myCMProfileIterateUPP);
    printf("CMProfileIterateUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeCMProfileIterateUPP((void *)(block + 8), (void *)(block + 16), upp));
    DisposeCMProfileIterateUPP(upp);
}

static OSErr myCalcColorTableUPP(UInt32 dataRef, SInt16 colorsRequested, void * colorBankPtr, CSpecArray resultPtr)
{
    printf("  called %ld %ld +%ld +%ld\n", (long)dataRef, (long)colorsRequested, at(colorBankPtr), at(resultPtr));
    return -321;
}

static void testCalcColorTableUPP(void)
{
    CalcColorTableUPP upp = NewCalcColorTableUPP(myCalcColorTableUPP);
    printf("CalcColorTableUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeCalcColorTableUPP(-100000, -1001, (void *)(block + 24), (void *)(block + 32), upp));
    DisposeCalcColorTableUPP(upp);
}

static Boolean myColorComplementUPP(RGBColor * rgb)
{
    printf("  called +%ld\n", at(rgb));
    return true;
}

static void testColorComplementUPP(void)
{
    ColorComplementUPP upp = NewColorComplementUPP(myColorComplementUPP);
    printf("ColorComplementUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeColorComplementUPP((void *)(block + 8), upp));
    DisposeColorComplementUPP(upp);
}

static Boolean myColorSearchUPP(RGBColor * rgb, long * position)
{
    printf("  called +%ld +%ld\n", at(rgb), at(position));
    return true;
}

static void testColorSearchUPP(void)
{
    ColorSearchUPP upp = NewColorSearchUPP(myColorSearchUPP);
    printf("ColorSearchUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeColorSearchUPP((void *)(block + 8), (void *)(block + 16), upp));
    DisposeColorSearchUPP(upp);
}

static void myDMComponentListIteratorUPP(void * userData, DMListIndexType itemIndex, DMComponentListEntryPtr componentInfo)
{
    printf("  called +%ld %ld +%ld\n", at(userData), (long)itemIndex, at(componentInfo));
}

static void testDMComponentListIteratorUPP(void)
{
    DMComponentListIteratorUPP upp = NewDMComponentListIteratorUPP(myDMComponentListIteratorUPP);
    printf("DMComponentListIteratorUPP %d\n", upp != NULL);
    InvokeDMComponentListIteratorUPP((void *)(block + 8), -100001, (void *)(block + 24), upp);
    DisposeDMComponentListIteratorUPP(upp);
}

static void myDMDisplayListIteratorUPP(void * userData, DMListIndexType itemIndex, DisplayListEntryPtr displaymodeInfo)
{
    printf("  called +%ld %ld +%ld\n", at(userData), (long)itemIndex, at(displaymodeInfo));
}

static void testDMDisplayListIteratorUPP(void)
{
    DMDisplayListIteratorUPP upp = NewDMDisplayListIteratorUPP(myDMDisplayListIteratorUPP);
    printf("DMDisplayListIteratorUPP %d\n", upp != NULL);
    InvokeDMDisplayListIteratorUPP((void *)(block + 8), -100001, (void *)(block + 24), upp);
    DisposeDMDisplayListIteratorUPP(upp);
}

static void myDMDisplayModeListIteratorUPP(void * userData, DMListIndexType itemIndex, DMDisplayModeListEntryPtr displaymodeInfo)
{
    printf("  called +%ld %ld +%ld\n", at(userData), (long)itemIndex, at(displaymodeInfo));
}

static void testDMDisplayModeListIteratorUPP(void)
{
    DMDisplayModeListIteratorUPP upp = NewDMDisplayModeListIteratorUPP(myDMDisplayModeListIteratorUPP);
    printf("DMDisplayModeListIteratorUPP %d\n", upp != NULL);
    InvokeDMDisplayModeListIteratorUPP((void *)(block + 8), -100001, (void *)(block + 24), upp);
    DisposeDMDisplayModeListIteratorUPP(upp);
}

static void myDMExtendedNotificationUPP(void * userData, short theMessage, void * notifyData)
{
    printf("  called +%ld %ld +%ld\n", at(userData), (long)theMessage, at(notifyData));
}

static void testDMExtendedNotificationUPP(void)
{
    DMExtendedNotificationUPP upp = NewDMExtendedNotificationUPP(myDMExtendedNotificationUPP);
    printf("DMExtendedNotificationUPP %d\n", upp != NULL);
    InvokeDMExtendedNotificationUPP((void *)(block + 8), -1001, (void *)(block + 24), upp);
    DisposeDMExtendedNotificationUPP(upp);
}

static void myDMNotificationUPP(AppleEvent * theEvent)
{
    printf("  called +%ld\n", at(theEvent));
}

static void testDMNotificationUPP(void)
{
    DMNotificationUPP upp = NewDMNotificationUPP(myDMNotificationUPP);
    printf("DMNotificationUPP %d\n", upp != NULL);
    InvokeDMNotificationUPP((void *)(block + 8), upp);
    DisposeDMNotificationUPP(upp);
}

static void myDMProfileListIteratorUPP(void * userData, DMListIndexType itemIndex, DMProfileListEntryPtr profileInfo)
{
    printf("  called +%ld %ld +%ld\n", at(userData), (long)itemIndex, at(profileInfo));
}

static void testDMProfileListIteratorUPP(void)
{
    DMProfileListIteratorUPP upp = NewDMProfileListIteratorUPP(myDMProfileListIteratorUPP);
    printf("DMProfileListIteratorUPP %d\n", upp != NULL);
    InvokeDMProfileListIteratorUPP((void *)(block + 8), -100001, (void *)(block + 24), upp);
    DisposeDMProfileListIteratorUPP(upp);
}

static void myDeviceLoopDrawingUPP(short depth, short deviceFlags, GDHandle targetDevice, SRefCon userData)
{
    printf("  called %ld %ld +%ld %ld\n", (long)depth, (long)deviceFlags, at(targetDevice), (long)userData);
}

static void testDeviceLoopDrawingUPP(void)
{
    DeviceLoopDrawingUPP upp = NewDeviceLoopDrawingUPP(myDeviceLoopDrawingUPP);
    printf("DeviceLoopDrawingUPP %d\n", upp != NULL);
    InvokeDeviceLoopDrawingUPP(-1000, -1001, (void *)(block + 24), -100003, upp);
    DisposeDeviceLoopDrawingUPP(upp);
}

static OSErr myDisposeColorPickMethodUPP(UInt32 dataRef)
{
    printf("  called %ld\n", (long)dataRef);
    return -321;
}

static void testDisposeColorPickMethodUPP(void)
{
    DisposeColorPickMethodUPP upp = NewDisposeColorPickMethodUPP(myDisposeColorPickMethodUPP);
    printf("DisposeColorPickMethodUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeDisposeColorPickMethodUPP(-100000, upp));
    DisposeDisposeColorPickMethodUPP(upp);
}

static void myDragGrayRgnUPP(void)
{
    printf("  called\n");
}

static void testDragGrayRgnUPP(void)
{
    DragGrayRgnUPP upp = NewDragGrayRgnUPP(myDragGrayRgnUPP);
    printf("DragGrayRgnUPP %d\n", upp != NULL);
    InvokeDragGrayRgnUPP(upp);
    DisposeDragGrayRgnUPP(upp);
}

static OSStatus myFMFontCallbackFilterUPP(FMFont iFont, void * iRefCon)
{
    printf("  called %ld +%ld\n", (long)iFont, at(iRefCon));
    return -654321;
}

static void testFMFontCallbackFilterUPP(void)
{
    FMFontCallbackFilterUPP upp = NewFMFontCallbackFilterUPP(myFMFontCallbackFilterUPP);
    printf("FMFontCallbackFilterUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeFMFontCallbackFilterUPP(-100000, (void *)(block + 16), upp));
    DisposeFMFontCallbackFilterUPP(upp);
}

static OSErr myInitPickMethodUPP(SInt16 colorsRequested, UInt32 * dataRef, SInt16 * colorBankType)
{
    printf("  called %ld +%ld +%ld\n", (long)colorsRequested, at(dataRef), at(colorBankType));
    return -321;
}

static void testInitPickMethodUPP(void)
{
    InitPickMethodUPP upp = NewInitPickMethodUPP(myInitPickMethodUPP);
    printf("InitPickMethodUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeInitPickMethodUPP(-1000, (void *)(block + 16), (void *)(block + 24), upp));
    DisposeInitPickMethodUPP(upp);
}

static void myPMIdleUPP(void)
{
    printf("  called\n");
}

static void testPMIdleUPP(void)
{
    PMIdleUPP upp = NewPMIdleUPP(myPMIdleUPP);
    printf("PMIdleUPP %d\n", upp != NULL);
    InvokePMIdleUPP(upp);
    DisposePMIdleUPP(upp);
}

static void myQDArcUPP(GrafVerb verb, const Rect * r, short startAngle, short arcAngle)
{
    printf("  called %lu +%ld %ld %ld\n", (unsigned long)verb, at(r), (long)startAngle, (long)arcAngle);
}

static void testQDArcUPP(void)
{
    QDArcUPP upp = NewQDArcUPP(myQDArcUPP);
    printf("QDArcUPP %d\n", upp != NULL);
    InvokeQDArcUPP(100, (void *)(block + 16), -1002, -1003, upp);
    DisposeQDArcUPP(upp);
}

static void myQDBitsUPP(const BitMap * srcBits, const Rect * srcRect, const Rect * dstRect, short mode, RgnHandle maskRgn)
{
    printf("  called +%ld +%ld +%ld %ld +%ld\n", at(srcBits), at(srcRect), at(dstRect), (long)mode, at(maskRgn));
}

static void testQDBitsUPP(void)
{
    QDBitsUPP upp = NewQDBitsUPP(myQDBitsUPP);
    printf("QDBitsUPP %d\n", upp != NULL);
    InvokeQDBitsUPP((void *)(block + 8), (void *)(block + 16), (void *)(block + 24), -1003, (void *)(block + 40), upp);
    DisposeQDBitsUPP(upp);
}

static void myQDCommentUPP(short kind, short dataSize, Handle dataHandle)
{
    printf("  called %ld %ld +%ld\n", (long)kind, (long)dataSize, at(dataHandle));
}

static void testQDCommentUPP(void)
{
    QDCommentUPP upp = NewQDCommentUPP(myQDCommentUPP);
    printf("QDCommentUPP %d\n", upp != NULL);
    InvokeQDCommentUPP(-1000, -1001, (void *)(block + 24), upp);
    DisposeQDCommentUPP(upp);
}

static void myQDGetPicUPP(void * dataPtr, short byteCount)
{
    printf("  called +%ld %ld\n", at(dataPtr), (long)byteCount);
}

static void testQDGetPicUPP(void)
{
    QDGetPicUPP upp = NewQDGetPicUPP(myQDGetPicUPP);
    printf("QDGetPicUPP %d\n", upp != NULL);
    InvokeQDGetPicUPP((void *)(block + 8), -1001, upp);
    DisposeQDGetPicUPP(upp);
}

static void myQDJShieldCursorUPP(short left, short top, short right, short bottom)
{
    printf("  called %ld %ld %ld %ld\n", (long)left, (long)top, (long)right, (long)bottom);
}

static void testQDJShieldCursorUPP(void)
{
    QDJShieldCursorUPP upp = NewQDJShieldCursorUPP(myQDJShieldCursorUPP);
    printf("QDJShieldCursorUPP %d\n", upp != NULL);
    InvokeQDJShieldCursorUPP(-1000, -1001, -1002, -1003, upp);
    DisposeQDJShieldCursorUPP(upp);
}

static void myQDLineUPP(Point newPt)
{
    printf("  called (%d %d)\n", newPt.v, newPt.h);
}

static void testQDLineUPP(void)
{
    QDLineUPP upp = NewQDLineUPP(myQDLineUPP);
    printf("QDLineUPP %d\n", upp != NULL);
    InvokeQDLineUPP((Point){10, -20}, upp);
    DisposeQDLineUPP(upp);
}

static void myQDOpcodeUPP(const Rect * fromRect, const Rect * toRect, UInt16 opcode, SInt16 version)
{
    printf("  called +%ld +%ld %lu %ld\n", at(fromRect), at(toRect), (unsigned long)opcode, (long)version);
}

static void testQDOpcodeUPP(void)
{
    QDOpcodeUPP upp = NewQDOpcodeUPP(myQDOpcodeUPP);
    printf("QDOpcodeUPP %d\n", upp != NULL);
    InvokeQDOpcodeUPP((void *)(block + 8), (void *)(block + 16), 60002, -1003, upp);
    DisposeQDOpcodeUPP(upp);
}

static void myQDOvalUPP(GrafVerb verb, const Rect * r)
{
    printf("  called %lu +%ld\n", (unsigned long)verb, at(r));
}

static void testQDOvalUPP(void)
{
    QDOvalUPP upp = NewQDOvalUPP(myQDOvalUPP);
    printf("QDOvalUPP %d\n", upp != NULL);
    InvokeQDOvalUPP(100, (void *)(block + 16), upp);
    DisposeQDOvalUPP(upp);
}

static void myQDPolyUPP(GrafVerb verb, PolyHandle poly)
{
    printf("  called %lu +%ld\n", (unsigned long)verb, at(poly));
}

static void testQDPolyUPP(void)
{
    QDPolyUPP upp = NewQDPolyUPP(myQDPolyUPP);
    printf("QDPolyUPP %d\n", upp != NULL);
    InvokeQDPolyUPP(100, (void *)(block + 16), upp);
    DisposeQDPolyUPP(upp);
}

static void myQDPutPicUPP(const void * dataPtr, short byteCount)
{
    printf("  called +%ld %ld\n", at(dataPtr), (long)byteCount);
}

static void testQDPutPicUPP(void)
{
    QDPutPicUPP upp = NewQDPutPicUPP(myQDPutPicUPP);
    printf("QDPutPicUPP %d\n", upp != NULL);
    InvokeQDPutPicUPP((void *)(block + 8), -1001, upp);
    DisposeQDPutPicUPP(upp);
}

static void myQDRRectUPP(GrafVerb verb, const Rect * r, short ovalWidth, short ovalHeight)
{
    printf("  called %lu +%ld %ld %ld\n", (unsigned long)verb, at(r), (long)ovalWidth, (long)ovalHeight);
}

static void testQDRRectUPP(void)
{
    QDRRectUPP upp = NewQDRRectUPP(myQDRRectUPP);
    printf("QDRRectUPP %d\n", upp != NULL);
    InvokeQDRRectUPP(100, (void *)(block + 16), -1002, -1003, upp);
    DisposeQDRRectUPP(upp);
}

static void myQDRectUPP(GrafVerb verb, const Rect * r)
{
    printf("  called %lu +%ld\n", (unsigned long)verb, at(r));
}

static void testQDRectUPP(void)
{
    QDRectUPP upp = NewQDRectUPP(myQDRectUPP);
    printf("QDRectUPP %d\n", upp != NULL);
    InvokeQDRectUPP(100, (void *)(block + 16), upp);
    DisposeQDRectUPP(upp);
}

static void myQDRgnUPP(GrafVerb verb, RgnHandle rgn)
{
    printf("  called %lu +%ld\n", (unsigned long)verb, at(rgn));
}

static void testQDRgnUPP(void)
{
    QDRgnUPP upp = NewQDRgnUPP(myQDRgnUPP);
    printf("QDRgnUPP %d\n", upp != NULL);
    InvokeQDRgnUPP(100, (void *)(block + 16), upp);
    DisposeQDRgnUPP(upp);
}

static OSStatus myQDStdGlyphsUPP(void * dataStream, ByteCount size)
{
    printf("  called +%ld %ld\n", at(dataStream), (long)size);
    return -654321;
}

static void testQDStdGlyphsUPP(void)
{
    QDStdGlyphsUPP upp = NewQDStdGlyphsUPP(myQDStdGlyphsUPP);
    printf("QDStdGlyphsUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeQDStdGlyphsUPP((void *)(block + 8), -100001, upp));
    DisposeQDStdGlyphsUPP(upp);
}

static void myQDTextUPP(short byteCount, const void * textBuf, Point numer, Point denom)
{
    printf("  called %ld +%ld (%d %d) (%d %d)\n", (long)byteCount, at(textBuf), numer.v, numer.h, denom.v, denom.h);
}

static void testQDTextUPP(void)
{
    QDTextUPP upp = NewQDTextUPP(myQDTextUPP);
    printf("QDTextUPP %d\n", upp != NULL);
    InvokeQDTextUPP(-1000, (void *)(block + 16), (Point){12, -22}, (Point){13, -23}, upp);
    DisposeQDTextUPP(upp);
}

static short myQDTxMeasUPP(short byteCount, const void * textAddr, Point * numer, Point * denom, FontInfo * info)
{
    printf("  called %ld +%ld +%ld +%ld +%ld\n", (long)byteCount, at(textAddr), at(numer), at(denom), at(info));
    return -321;
}

static void testQDTxMeasUPP(void)
{
    QDTxMeasUPP upp = NewQDTxMeasUPP(myQDTxMeasUPP);
    printf("QDTxMeasUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeQDTxMeasUPP(-1000, (void *)(block + 16), (void *)(block + 24), (void *)(block + 32), (void *)(block + 40), upp));
    DisposeQDTxMeasUPP(upp);
}

static OSErr myRecordColorsUPP(UInt32 dataRef, RGBColor * colorsArray, SInt32 colorCount, SInt32 * uniqueColors)
{
    printf("  called %ld +%ld %ld +%ld\n", (long)dataRef, at(colorsArray), (long)colorCount, at(uniqueColors));
    return -321;
}

static void testRecordColorsUPP(void)
{
    RecordColorsUPP upp = NewRecordColorsUPP(myRecordColorsUPP);
    printf("RecordColorsUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeRecordColorsUPP(-100000, (void *)(block + 16), -100002, (void *)(block + 32), upp));
    DisposeRecordColorsUPP(upp);
}

static Boolean myRedrawBackgroundUPP(ATSUTextLayout iLayout, UniCharArrayOffset iTextOffset, UniCharCount iTextLength, ATSTrapezoid iUnhighlightArea[], ItemCount iTrapezoidCount)
{
    printf("  called +%ld %ld %ld +%ld %ld\n", at(iLayout), (long)iTextOffset, (long)iTextLength, at(iUnhighlightArea), (long)iTrapezoidCount);
    return true;
}

static void testRedrawBackgroundUPP(void)
{
    RedrawBackgroundUPP upp = NewRedrawBackgroundUPP(myRedrawBackgroundUPP);
    printf("RedrawBackgroundUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeRedrawBackgroundUPP((void *)(block + 8), -100001, -100002, (void *)(block + 32), -100004, upp));
    DisposeRedrawBackgroundUPP(upp);
}

static OSStatus myRegionToRectsUPP(UInt16 message, RgnHandle rgn, const Rect * rect, void * refCon)
{
    printf("  called %lu +%ld +%ld +%ld\n", (unsigned long)message, at(rgn), at(rect), at(refCon));
    return -654321;
}

static void testRegionToRectsUPP(void)
{
    RegionToRectsUPP upp = NewRegionToRectsUPP(myRegionToRectsUPP);
    printf("RegionToRectsUPP %d\n", upp != NULL);
    printf("  returns %ld\n", (long)InvokeRegionToRectsUPP(60000, (void *)(block + 16), (void *)(block + 24), (void *)(block + 32), upp));
    DisposeRegionToRectsUPP(upp);
}

static void mySpeechDoneUPP(SpeechChannel chan, SRefCon refCon)
{
    printf("  called +%ld %ld\n", at(chan), (long)refCon);
}

static void testSpeechDoneUPP(void)
{
    SpeechDoneUPP upp = NewSpeechDoneUPP(mySpeechDoneUPP);
    printf("SpeechDoneUPP %d\n", upp != NULL);
    InvokeSpeechDoneUPP((void *)(block + 8), -100001, upp);
    DisposeSpeechDoneUPP(upp);
}

static void mySpeechErrorUPP(SpeechChannel chan, SRefCon refCon, OSErr theError, long bytePos)
{
    printf("  called +%ld %ld %ld %ld\n", at(chan), (long)refCon, (long)theError, (long)bytePos);
}

static void testSpeechErrorUPP(void)
{
    SpeechErrorUPP upp = NewSpeechErrorUPP(mySpeechErrorUPP);
    printf("SpeechErrorUPP %d\n", upp != NULL);
    InvokeSpeechErrorUPP((void *)(block + 8), -100001, -202, -100003, upp);
    DisposeSpeechErrorUPP(upp);
}

static void mySpeechPhonemeUPP(SpeechChannel chan, SRefCon refCon, SInt16 phonemeOpcode)
{
    printf("  called +%ld %ld %ld\n", at(chan), (long)refCon, (long)phonemeOpcode);
}

static void testSpeechPhonemeUPP(void)
{
    SpeechPhonemeUPP upp = NewSpeechPhonemeUPP(mySpeechPhonemeUPP);
    printf("SpeechPhonemeUPP %d\n", upp != NULL);
    InvokeSpeechPhonemeUPP((void *)(block + 8), -100001, -1002, upp);
    DisposeSpeechPhonemeUPP(upp);
}

static void mySpeechSyncUPP(SpeechChannel chan, SRefCon refCon, OSType syncMessage)
{
    printf("  called +%ld %ld %ld\n", at(chan), (long)refCon, (long)syncMessage);
}

static void testSpeechSyncUPP(void)
{
    SpeechSyncUPP upp = NewSpeechSyncUPP(mySpeechSyncUPP);
    printf("SpeechSyncUPP %d\n", upp != NULL);
    InvokeSpeechSyncUPP((void *)(block + 8), -100001, -100002, upp);
    DisposeSpeechSyncUPP(upp);
}

static void mySpeechTextDoneUPP(SpeechChannel chan, SRefCon refCon, const void ** nextBuf, unsigned long * byteLen, SInt32 * controlFlags)
{
    printf("  called +%ld %ld +%ld +%ld +%ld\n", at(chan), (long)refCon, at(nextBuf), at(byteLen), at(controlFlags));
}

static void testSpeechTextDoneUPP(void)
{
    SpeechTextDoneUPP upp = NewSpeechTextDoneUPP(mySpeechTextDoneUPP);
    printf("SpeechTextDoneUPP %d\n", upp != NULL);
    InvokeSpeechTextDoneUPP((void *)(block + 8), -100001, (void *)(block + 24), (void *)(block + 32), (void *)(block + 40), upp);
    DisposeSpeechTextDoneUPP(upp);
}

static void mySpeechWordUPP(SpeechChannel chan, SRefCon refCon, unsigned long wordPos, UInt16 wordLen)
{
    printf("  called +%ld %ld %ld %lu\n", at(chan), (long)refCon, (long)wordPos, (unsigned long)wordLen);
}

static void testSpeechWordUPP(void)
{
    SpeechWordUPP upp = NewSpeechWordUPP(mySpeechWordUPP);
    printf("SpeechWordUPP %d\n", upp != NULL);
    InvokeSpeechWordUPP((void *)(block + 8), -100001, -100002, 60003, upp);
    DisposeSpeechWordUPP(upp);
}

int main(void)
{
    testATSCubicClosePathUPP();
    testATSCubicCurveToUPP();
    testATSCubicLineToUPP();
    testATSCubicMoveToUPP();
    testATSQuadraticClosePathUPP();
    testATSQuadraticCurveUPP();
    testATSQuadraticLineUPP();
    testATSQuadraticNewPathUPP();
    testCMBitmapCallBackUPP();
    testCMConcatCallBackUPP();
    testCMFlattenUPP();
    testCMMIterateUPP();
    testCMProfileAccessUPP();
    testCMProfileFilterUPP();
    testCMProfileIterateUPP();
    testCalcColorTableUPP();
    testColorComplementUPP();
    testColorSearchUPP();
    testDMComponentListIteratorUPP();
    testDMDisplayListIteratorUPP();
    testDMDisplayModeListIteratorUPP();
    testDMExtendedNotificationUPP();
    testDMNotificationUPP();
    testDMProfileListIteratorUPP();
    testDeviceLoopDrawingUPP();
    testDisposeColorPickMethodUPP();
    testDragGrayRgnUPP();
    testFMFontCallbackFilterUPP();
    testInitPickMethodUPP();
    testPMIdleUPP();
    testQDArcUPP();
    testQDBitsUPP();
    testQDCommentUPP();
    testQDGetPicUPP();
    testQDJShieldCursorUPP();
    testQDLineUPP();
    testQDOpcodeUPP();
    testQDOvalUPP();
    testQDPolyUPP();
    testQDPutPicUPP();
    testQDRRectUPP();
    testQDRectUPP();
    testQDRgnUPP();
    testQDStdGlyphsUPP();
    testQDTextUPP();
    testQDTxMeasUPP();
    testRecordColorsUPP();
    testRedrawBackgroundUPP();
    testRegionToRectsUPP();
    testSpeechDoneUPP();
    testSpeechErrorUPP();
    testSpeechPhonemeUPP();
    testSpeechSyncUPP();
    testSpeechTextDoneUPP();
    testSpeechWordUPP();
    return 0;
}

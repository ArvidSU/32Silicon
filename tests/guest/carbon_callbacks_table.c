// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wincompatible-function-pointer-types"
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>
#include <stdio.h>

typedef void *(*maker)(void *);
typedef void (*breaker)(void *);
typedef int (*caller)();

static int seen[12], calls;

static int callback(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j, int k, int l)
{
    int all[] = {a, b, c, d, e, f, g, h, i, j, k, l};
    for (int n = 0; n < 12; ++n)
        seen[n] = all[n];
    ++calls;
    return 1;
}

static const struct {
    const char *name;
    maker create;
    breaker dispose;
    caller invoke;
    int words, result;
} table[] = {
    {"AEFilter", (maker)NewAEFilterUPP, (breaker)DisposeAEFilterUPP, (caller)InvokeAEFilterUPP, 4, 1},
    {"AEIdle", (maker)NewAEIdleUPP, (breaker)DisposeAEIdleUPP, (caller)InvokeAEIdleUPP, 3, 1},
    {"CalibrateEvent", (maker)NewCalibrateEventUPP, (breaker)DisposeCalibrateEventUPP, (caller)InvokeCalibrateEventUPP, 1, 0},
    {"CaretHook", (maker)NewCaretHookUPP, (breaker)DisposeCaretHookUPP, (caller)InvokeCaretHookUPP, 2, 0},
    {"ControlAction", (maker)NewControlActionUPP, (breaker)DisposeControlActionUPP, (caller)InvokeControlActionUPP, 2, 0},
    {"ControlCNTLToCollection", (maker)NewControlCNTLToCollectionUPP, (breaker)DisposeControlCNTLToCollectionUPP, (caller)InvokeControlCNTLToCollectionUPP, 9, 1},
    {"ControlColor", (maker)NewControlColorUPP, (breaker)DisposeControlColorUPP, (caller)InvokeControlColorUPP, 4, 1},
    {"ControlDef", (maker)NewControlDefUPP, (breaker)DisposeControlDefUPP, (caller)InvokeControlDefUPP, 4, 1},
    {"ControlEditTextValidation", (maker)NewControlEditTextValidationUPP, (breaker)DisposeControlEditTextValidationUPP, (caller)InvokeControlEditTextValidationUPP, 1, 0},
    {"ControlKeyFilter", (maker)NewControlKeyFilterUPP, (breaker)DisposeControlKeyFilterUPP, (caller)InvokeControlKeyFilterUPP, 4, 1},
    {"ControlUserPaneActivate", (maker)NewControlUserPaneActivateUPP, (breaker)DisposeControlUserPaneActivateUPP, (caller)InvokeControlUserPaneActivateUPP, 2, 0},
    {"ControlUserPaneBackground", (maker)NewControlUserPaneBackgroundUPP, (breaker)DisposeControlUserPaneBackgroundUPP, (caller)InvokeControlUserPaneBackgroundUPP, 2, 0},
    {"ControlUserPaneDraw", (maker)NewControlUserPaneDrawUPP, (breaker)DisposeControlUserPaneDrawUPP, (caller)InvokeControlUserPaneDrawUPP, 2, 0},
    {"ControlUserPaneFocus", (maker)NewControlUserPaneFocusUPP, (breaker)DisposeControlUserPaneFocusUPP, (caller)InvokeControlUserPaneFocusUPP, 2, 1},
    {"ControlUserPaneHitTest", (maker)NewControlUserPaneHitTestUPP, (breaker)DisposeControlUserPaneHitTestUPP, (caller)InvokeControlUserPaneHitTestUPP, 2, 1},
    {"ControlUserPaneIdle", (maker)NewControlUserPaneIdleUPP, (breaker)DisposeControlUserPaneIdleUPP, (caller)InvokeControlUserPaneIdleUPP, 1, 0},
    {"ControlUserPaneKeyDown", (maker)NewControlUserPaneKeyDownUPP, (breaker)DisposeControlUserPaneKeyDownUPP, (caller)InvokeControlUserPaneKeyDownUPP, 4, 1},
    {"ControlUserPaneTracking", (maker)NewControlUserPaneTrackingUPP, (breaker)DisposeControlUserPaneTrackingUPP, (caller)InvokeControlUserPaneTrackingUPP, 3, 1},
    {"DataBrowserAcceptDrag", (maker)NewDataBrowserAcceptDragUPP, (breaker)DisposeDataBrowserAcceptDragUPP, (caller)InvokeDataBrowserAcceptDragUPP, 3, 1},
    {"DataBrowserAddDragItem", (maker)NewDataBrowserAddDragItemUPP, (breaker)DisposeDataBrowserAddDragItemUPP, (caller)InvokeDataBrowserAddDragItemUPP, 4, 1},
    {"DataBrowserDrawItem", (maker)NewDataBrowserDrawItemUPP, (breaker)DisposeDataBrowserDrawItemUPP, (caller)InvokeDataBrowserDrawItemUPP, 7, 0},
    {"DataBrowserEditItem", (maker)NewDataBrowserEditItemUPP, (breaker)DisposeDataBrowserEditItemUPP, (caller)InvokeDataBrowserEditItemUPP, 6, 1},
    {"DataBrowserGetContextualMenu", (maker)NewDataBrowserGetContextualMenuUPP, (breaker)DisposeDataBrowserGetContextualMenuUPP, (caller)InvokeDataBrowserGetContextualMenuUPP, 5, 0},
    {"DataBrowserHitTest", (maker)NewDataBrowserHitTestUPP, (breaker)DisposeDataBrowserHitTestUPP, (caller)InvokeDataBrowserHitTestUPP, 5, 1},
    {"DataBrowserItemAcceptDrag", (maker)NewDataBrowserItemAcceptDragUPP, (breaker)DisposeDataBrowserItemAcceptDragUPP, (caller)InvokeDataBrowserItemAcceptDragUPP, 5, 1},
    {"DataBrowserItemCompare", (maker)NewDataBrowserItemCompareUPP, (breaker)DisposeDataBrowserItemCompareUPP, (caller)InvokeDataBrowserItemCompareUPP, 4, 1},
    {"DataBrowserItemData", (maker)NewDataBrowserItemDataUPP, (breaker)DisposeDataBrowserItemDataUPP, (caller)InvokeDataBrowserItemDataUPP, 5, 1},
    {"DataBrowserItemDragRgn", (maker)NewDataBrowserItemDragRgnUPP, (breaker)DisposeDataBrowserItemDragRgnUPP, (caller)InvokeDataBrowserItemDragRgnUPP, 5, 0},
    {"DataBrowserItemHelpContent", (maker)NewDataBrowserItemHelpContentUPP, (breaker)DisposeDataBrowserItemHelpContentUPP, (caller)InvokeDataBrowserItemHelpContentUPP, 6, 0},
    {"DataBrowserItemNotification", (maker)NewDataBrowserItemNotificationUPP, (breaker)DisposeDataBrowserItemNotificationUPP, (caller)InvokeDataBrowserItemNotificationUPP, 3, 0},
    {"DataBrowserItemNotificationWithItem", (maker)NewDataBrowserItemNotificationWithItemUPP, (breaker)DisposeDataBrowserItemNotificationWithItemUPP, (caller)InvokeDataBrowserItemNotificationWithItemUPP, 4, 0},
    {"DataBrowserItemReceiveDrag", (maker)NewDataBrowserItemReceiveDragUPP, (breaker)DisposeDataBrowserItemReceiveDragUPP, (caller)InvokeDataBrowserItemReceiveDragUPP, 5, 1},
    {"DataBrowserItem", (maker)NewDataBrowserItemUPP, (breaker)DisposeDataBrowserItemUPP, (caller)InvokeDataBrowserItemUPP, 3, 0},
    {"DataBrowserPostProcessDrag", (maker)NewDataBrowserPostProcessDragUPP, (breaker)DisposeDataBrowserPostProcessDragUPP, (caller)InvokeDataBrowserPostProcessDragUPP, 3, 0},
    {"DataBrowserReceiveDrag", (maker)NewDataBrowserReceiveDragUPP, (breaker)DisposeDataBrowserReceiveDragUPP, (caller)InvokeDataBrowserReceiveDragUPP, 3, 1},
    {"DataBrowserSelectContextualMenu", (maker)NewDataBrowserSelectContextualMenuUPP, (breaker)DisposeDataBrowserSelectContextualMenuUPP, (caller)InvokeDataBrowserSelectContextualMenuUPP, 5, 0},
    {"DataBrowserTracking", (maker)NewDataBrowserTrackingUPP, (breaker)DisposeDataBrowserTrackingUPP, (caller)InvokeDataBrowserTrackingUPP, 6, 1},
    {"DragDrawing", (maker)NewDragDrawingUPP, (breaker)DisposeDragDrawingUPP, (caller)InvokeDragDrawingUPP, 7, 1},
    {"DragInput", (maker)NewDragInputUPP, (breaker)DisposeDragInputUPP, (caller)InvokeDragInputUPP, 4, 1},
    {"DragReceiveHandler", (maker)NewDragReceiveHandlerUPP, (breaker)DisposeDragReceiveHandlerUPP, (caller)InvokeDragReceiveHandlerUPP, 3, 1},
    {"DragSendData", (maker)NewDragSendDataUPP, (breaker)DisposeDragSendDataUPP, (caller)InvokeDragSendDataUPP, 4, 1},
    {"DragTrackingHandler", (maker)NewDragTrackingHandlerUPP, (breaker)DisposeDragTrackingHandlerUPP, (caller)InvokeDragTrackingHandlerUPP, 4, 1},
    {"DrawHook", (maker)NewDrawHookUPP, (breaker)DisposeDrawHookUPP, (caller)InvokeDrawHookUPP, 5, 0},
    {"EOLHook", (maker)NewEOLHookUPP, (breaker)DisposeEOLHookUPP, (caller)InvokeEOLHookUPP, 3, 1},
    {"EditUnicodePostUpdate", (maker)NewEditUnicodePostUpdateUPP, (breaker)DisposeEditUnicodePostUpdateUPP, (caller)InvokeEditUnicodePostUpdateUPP, 5, 1},
    {"EventComparator", (maker)NewEventComparatorUPP, (breaker)DisposeEventComparatorUPP, (caller)InvokeEventComparatorUPP, 2, 1},
    {"EventHandler", (maker)NewEventHandlerUPP, (breaker)DisposeEventHandlerUPP, (caller)InvokeEventHandlerUPP, 3, 1},
    {"EventLoopIdleTimer", (maker)NewEventLoopIdleTimerUPP, (breaker)DisposeEventLoopIdleTimerUPP, (caller)InvokeEventLoopIdleTimerUPP, 3, 0},
    {"GetScrapData", (maker)NewGetScrapDataUPP, (breaker)DisposeGetScrapDataUPP, (caller)InvokeGetScrapDataUPP, 3, 1},
    {"HMControlContent", (maker)NewHMControlContentUPP, (breaker)DisposeHMControlContentUPP, (caller)InvokeHMControlContentUPP, 5, 1},
    {"HMMenuItemContent", (maker)NewHMMenuItemContentUPP, (breaker)DisposeHMMenuItemContentUPP, (caller)InvokeHMMenuItemContentUPP, 4, 1},
    {"HMMenuTitleContent", (maker)NewHMMenuTitleContentUPP, (breaker)DisposeHMMenuTitleContentUPP, (caller)InvokeHMMenuTitleContentUPP, 4, 1},
    {"HMWindowContent", (maker)NewHMWindowContentUPP, (breaker)DisposeHMWindowContentUPP, (caller)InvokeHMWindowContentUPP, 5, 1},
    {"HRNewCFURL", (maker)NewHRNewCFURLUPP, (breaker)DisposeHRNewCFURLUPP, (caller)InvokeHRNewCFURLUPP, 4, 1},
    {"HRNewURL", (maker)NewHRNewURLUPP, (breaker)DisposeHRNewURLUPP, (caller)InvokeHRNewURLUPP, 4, 1},
    {"HRURLToFSRef", (maker)NewHRURLToFSRefUPP, (breaker)DisposeHRURLToFSRefUPP, (caller)InvokeHRURLToFSRefUPP, 5, 1},
    {"HRURLToFSSpec", (maker)NewHRURLToFSSpecUPP, (breaker)DisposeHRURLToFSSpecUPP, (caller)InvokeHRURLToFSSpecUPP, 5, 1},
    {"HRWasCFURLVisited", (maker)NewHRWasCFURLVisitedUPP, (breaker)DisposeHRWasCFURLVisitedUPP, (caller)InvokeHRWasCFURLVisitedUPP, 2, 1},
    {"HighHook", (maker)NewHighHookUPP, (breaker)DisposeHighHookUPP, (caller)InvokeHighHookUPP, 2, 0},
    {"HitTestHook", (maker)NewHitTestHookUPP, (breaker)DisposeHitTestHookUPP, (caller)InvokeHitTestHookUPP, 9, 1},
    {"IndexToString", (maker)NewIndexToStringUPP, (breaker)DisposeIndexToStringUPP, (caller)InvokeIndexToStringUPP, 4, 1},
    {"ListClickLoop", (maker)NewListClickLoopUPP, (breaker)DisposeListClickLoopUPP, (caller)InvokeListClickLoopUPP, 0, 1},
    {"ListDef", (maker)NewListDefUPP, (breaker)DisposeListDefUPP, (caller)InvokeListDefUPP, 7, 0},
    {"ListSearch", (maker)NewListSearchUPP, (breaker)DisposeListSearchUPP, (caller)InvokeListSearchUPP, 4, 1},
    {"MenuDef", (maker)NewMenuDefUPP, (breaker)DisposeMenuDefUPP, (caller)InvokeMenuDefUPP, 5, 0},
    {"MenuItemDrawing", (maker)NewMenuItemDrawingUPP, (breaker)DisposeMenuItemDrawingUPP, (caller)InvokeMenuItemDrawingUPP, 4, 0},
    {"MenuTitleDrawing", (maker)NewMenuTitleDrawingUPP, (breaker)DisposeMenuTitleDrawingUPP, (caller)InvokeMenuTitleDrawingUPP, 4, 0},
    {"ModalFilter", (maker)NewModalFilterUPP, (breaker)DisposeModalFilterUPP, (caller)InvokeModalFilterUPP, 3, 1},
    {"ModalFilterYD", (maker)NewModalFilterYDUPP, (breaker)DisposeModalFilterYDUPP, (caller)InvokeModalFilterYDUPP, 4, 1},
    {"NColorChanged", (maker)NewNColorChangedUPP, (breaker)DisposeNColorChangedUPP, (caller)InvokeNColorChangedUPP, 2, 0},
    {"NWidthHook", (maker)NewNWidthHookUPP, (breaker)DisposeNWidthHookUPP, (caller)InvokeNWidthHookUPP, 8, 1},
    {"NavEvent", (maker)NewNavEventUPP, (breaker)DisposeNavEventUPP, (caller)InvokeNavEventUPP, 3, 0},
    {"NavObjectFilter", (maker)NewNavObjectFilterUPP, (breaker)DisposeNavObjectFilterUPP, (caller)InvokeNavObjectFilterUPP, 4, 1},
    {"NavPreview", (maker)NewNavPreviewUPP, (breaker)DisposeNavPreviewUPP, (caller)InvokeNavPreviewUPP, 2, 1},
    {"OSACreateAppleEvent", (maker)NewOSACreateAppleEventUPP, (breaker)DisposeOSACreateAppleEventUPP, (caller)InvokeOSACreateAppleEventUPP, 7, 1},
    {"OSASend", (maker)NewOSASendUPP, (breaker)DisposeOSASendUPP, (caller)InvokeOSASendUPP, 8, 1},
    {"PMItem", (maker)NewPMItemUPP, (breaker)DisposePMItemUPP, (caller)InvokePMItemUPP, 2, 0},
    {"PMPageSetupDialogInit", (maker)NewPMPageSetupDialogInitUPP, (breaker)DisposePMPageSetupDialogInitUPP, (caller)InvokePMPageSetupDialogInitUPP, 2, 0},
    {"PMPrintDialogInit", (maker)NewPMPrintDialogInitUPP, (breaker)DisposePMPrintDialogInitUPP, (caller)InvokePMPrintDialogInitUPP, 2, 0},
    {"SICompletion", (maker)NewSICompletionUPP, (breaker)DisposeSICompletionUPP, (caller)InvokeSICompletionUPP, 1, 0},
    {"SIInterrupt", (maker)NewSIInterruptUPP, (breaker)DisposeSIInterruptUPP, (caller)InvokeSIInterruptUPP, 4, 0},
    {"SRCallBack", (maker)NewSRCallBackUPP, (breaker)DisposeSRCallBackUPP, (caller)InvokeSRCallBackUPP, 1, 0},
    {"ScrapPromiseKeeper", (maker)NewScrapPromiseKeeperUPP, (breaker)DisposeScrapPromiseKeeperUPP, (caller)InvokeScrapPromiseKeeperUPP, 3, 1},
    {"SoundConverterFillBufferData", (maker)NewSoundConverterFillBufferDataUPP, (breaker)DisposeSoundConverterFillBufferDataUPP, (caller)InvokeSoundConverterFillBufferDataUPP, 2, 1},
    {"SoundParam", (maker)NewSoundParamUPP, (breaker)DisposeSoundParamUPP, (caller)InvokeSoundParamUPP, 1, 1},
    {"TEClickLoop", (maker)NewTEClickLoopUPP, (breaker)DisposeTEClickLoopUPP, (caller)InvokeTEClickLoopUPP, 1, 1},
    {"TEDoText", (maker)NewTEDoTextUPP, (breaker)DisposeTEDoTextUPP, (caller)InvokeTEDoTextUPP, 6, 0},
    {"TEFindWord", (maker)NewTEFindWordUPP, (breaker)DisposeTEFindWordUPP, (caller)InvokeTEFindWordUPP, 6, 0},
    {"TERecalc", (maker)NewTERecalcUPP, (breaker)DisposeTERecalcUPP, (caller)InvokeTERecalcUPP, 5, 0},
    {"TSMTEPostUpdate", (maker)NewTSMTEPostUpdateUPP, (breaker)DisposeTSMTEPostUpdateUPP, (caller)InvokeTSMTEPostUpdateUPP, 7, 0},
    {"TSMTEPreUpdate", (maker)NewTSMTEPreUpdateUPP, (breaker)DisposeTSMTEPreUpdateUPP, (caller)InvokeTSMTEPreUpdateUPP, 2, 0},
    {"TXNActionKeyMapper", (maker)NewTXNActionKeyMapperUPP, (breaker)DisposeTXNActionKeyMapperUPP, (caller)InvokeTXNActionKeyMapperUPP, 2, 1},
    {"TXNActionNameMapper", (maker)NewTXNActionNameMapperUPP, (breaker)DisposeTXNActionNameMapperUPP, (caller)InvokeTXNActionNameMapperUPP, 3, 1},
    {"TXNContextualMenuSetup", (maker)NewTXNContextualMenuSetupUPP, (breaker)DisposeTXNContextualMenuSetupUPP, (caller)InvokeTXNContextualMenuSetupUPP, 3, 0},
    {"TXNFind", (maker)NewTXNFindUPP, (breaker)DisposeTXNFindUPP, (caller)InvokeTXNFindUPP, 11, 1},
    {"TXNScrollInfo", (maker)NewTXNScrollInfoUPP, (breaker)DisposeTXNScrollInfoUPP, (caller)InvokeTXNScrollInfoUPP, 4, 0},
    {"TextWidthHook", (maker)NewTextWidthHookUPP, (breaker)DisposeTextWidthHookUPP, (caller)InvokeTextWidthHookUPP, 5, 1},
    {"ThemeButtonDraw", (maker)NewThemeButtonDrawUPP, (breaker)DisposeThemeButtonDrawUPP, (caller)InvokeThemeButtonDrawUPP, 6, 0},
    {"ThemeErase", (maker)NewThemeEraseUPP, (breaker)DisposeThemeEraseUPP, (caller)InvokeThemeEraseUPP, 4, 0},
    {"ThemeIterator", (maker)NewThemeIteratorUPP, (breaker)DisposeThemeIteratorUPP, (caller)InvokeThemeIteratorUPP, 4, 1},
    {"ThemeTabTitleDraw", (maker)NewThemeTabTitleDrawUPP, (breaker)DisposeThemeTabTitleDrawUPP, (caller)InvokeThemeTabTitleDrawUPP, 6, 0},
    {"URLNotify", (maker)NewURLNotifyUPP, (breaker)DisposeURLNotifyUPP, (caller)InvokeURLNotifyUPP, 3, 1},
    {"URLSystemEvent", (maker)NewURLSystemEventUPP, (breaker)DisposeURLSystemEventUPP, (caller)InvokeURLSystemEventUPP, 2, 1},
    {"UserItem", (maker)NewUserItemUPP, (breaker)DisposeUserItemUPP, (caller)InvokeUserItemUPP, 2, 0},
    {"WidthHook", (maker)NewWidthHookUPP, (breaker)DisposeWidthHookUPP, (caller)InvokeWidthHookUPP, 5, 1},
    {"WindowDef", (maker)NewWindowDefUPP, (breaker)DisposeWindowDefUPP, (caller)InvokeWindowDefUPP, 4, 1},
    {"WindowPaint", (maker)NewWindowPaintUPP, (breaker)DisposeWindowPaintUPP, (caller)InvokeWindowPaintUPP, 6, 1},
    {"WindowTitleDrawing", (maker)NewWindowTitleDrawingUPP, (breaker)DisposeWindowTitleDrawingUPP, (caller)InvokeWindowTitleDrawingUPP, 4, 0},
    {"EventLoopTimer", (maker)NewEventLoopTimerUPP, (breaker)DisposeEventLoopTimerUPP, (caller)InvokeEventLoopTimerUPP, 2, 0},
    {"SndCallBack", (maker)NewSndCallBackUPP, (breaker)DisposeSndCallBackUPP, (caller)InvokeSndCallBackUPP, 2, 0},
    {"AECoerceDesc", (maker)NewAECoerceDescUPP, (breaker)DisposeAECoerceDescUPP, (caller)InvokeAECoerceDescUPP, 4, 1},
    {"AECoercePtr", (maker)NewAECoercePtrUPP, (breaker)DisposeAECoercePtrUPP, (caller)InvokeAECoercePtrUPP, 6, 1},
    {"AEDisposeExternal", (maker)NewAEDisposeExternalUPP, (breaker)DisposeAEDisposeExternalUPP, (caller)InvokeAEDisposeExternalUPP, 3, 0},
    {"AVLCompareItems", (maker)NewAVLCompareItemsUPP, (breaker)DisposeAVLCompareItemsUPP, (caller)InvokeAVLCompareItemsUPP, 4, 1},
    {"AVLDisposeItem", (maker)NewAVLDisposeItemUPP, (breaker)DisposeAVLDisposeItemUPP, (caller)InvokeAVLDisposeItemUPP, 2, 0},
    {"AVLItemSize", (maker)NewAVLItemSizeUPP, (breaker)DisposeAVLItemSizeUPP, (caller)InvokeAVLItemSizeUPP, 2, 1},
    {"AVLWalk", (maker)NewAVLWalkUPP, (breaker)DisposeAVLWalkUPP, (caller)InvokeAVLWalkUPP, 7, 1},
    {"CollectionException", (maker)NewCollectionExceptionUPP, (breaker)DisposeCollectionExceptionUPP, (caller)InvokeCollectionExceptionUPP, 2, 1},
    {"CollectionFlatten", (maker)NewCollectionFlattenUPP, (breaker)DisposeCollectionFlattenUPP, (caller)InvokeCollectionFlattenUPP, 3, 1},
    {"ComponentFunction", (maker)NewComponentFunctionUPP, (breaker)DisposeComponentFunctionUPP, NULL, 0, 0},
    {"ComponentMPWorkFunction", (maker)NewComponentMPWorkFunctionUPP, (breaker)DisposeComponentMPWorkFunctionUPP, (caller)InvokeComponentMPWorkFunctionUPP, 2, 1},
    {"ComponentRoutine", (maker)NewComponentRoutineUPP, (breaker)DisposeComponentRoutineUPP, (caller)InvokeComponentRoutineUPP, 2, 1},
    {"DebugAssertOutputHandler", (maker)NewDebugAssertOutputHandlerUPP, (breaker)DisposeDebugAssertOutputHandlerUPP, (caller)InvokeDebugAssertOutputHandlerUPP, 9, 0},
    {"DebuggerDisposeThread", (maker)NewDebuggerDisposeThreadUPP, (breaker)DisposeDebuggerDisposeThreadUPP, (caller)InvokeDebuggerDisposeThreadUPP, 1, 0},
    {"DebuggerNewThread", (maker)NewDebuggerNewThreadUPP, (breaker)DisposeDebuggerNewThreadUPP, (caller)InvokeDebuggerNewThreadUPP, 1, 0},
    {"DebuggerThreadScheduler", (maker)NewDebuggerThreadSchedulerUPP, (breaker)DisposeDebuggerThreadSchedulerUPP, (caller)InvokeDebuggerThreadSchedulerUPP, 1, 1},
    {"DeferredTask", (maker)NewDeferredTaskUPP, (breaker)DisposeDeferredTaskUPP, (caller)InvokeDeferredTaskUPP, 1, 0},
    {"ExceptionHandler", (maker)NewExceptionHandlerUPP, (breaker)DisposeExceptionHandlerUPP, (caller)InvokeExceptionHandlerUPP, 1, 1},
    {"FNSubscription", (maker)NewFNSubscriptionUPP, (breaker)DisposeFNSubscriptionUPP, (caller)InvokeFNSubscriptionUPP, 4, 0},
    {"FSVolumeEject", (maker)NewFSVolumeEjectUPP, (breaker)DisposeFSVolumeEjectUPP, (caller)InvokeFSVolumeEjectUPP, 5, 0},
    {"FSVolumeMount", (maker)NewFSVolumeMountUPP, (breaker)DisposeFSVolumeMountUPP, (caller)InvokeFSVolumeMountUPP, 4, 0},
    {"FSVolumeUnmount", (maker)NewFSVolumeUnmountUPP, (breaker)DisposeFSVolumeUnmountUPP, (caller)InvokeFSVolumeUnmountUPP, 5, 0},
    {"FolderManagerNotification", (maker)NewFolderManagerNotificationUPP, (breaker)DisposeFolderManagerNotificationUPP, (caller)InvokeFolderManagerNotificationUPP, 3, 1},
    {"GetMissingComponentResource", (maker)NewGetMissingComponentResourceUPP, (breaker)DisposeGetMissingComponentResourceUPP, (caller)InvokeGetMissingComponentResourceUPP, 5, 1},
    {"IOCompletion", (maker)NewIOCompletionUPP, (breaker)DisposeIOCompletionUPP, (caller)InvokeIOCompletionUPP, 1, 0},
    {"IndexToUCString", (maker)NewIndexToUCStringUPP, (breaker)DisposeIndexToUCStringUPP, (caller)InvokeIndexToUCStringUPP, 5, 1},
    {"KCCallback", (maker)NewKCCallbackUPP, (breaker)DisposeKCCallbackUPP, (caller)InvokeKCCallbackUPP, 3, 1},
    {"OSLAccessor", (maker)NewOSLAccessorUPP, (breaker)DisposeOSLAccessorUPP, (caller)InvokeOSLAccessorUPP, 7, 1},
    {"OSLAdjustMarks", (maker)NewOSLAdjustMarksUPP, (breaker)DisposeOSLAdjustMarksUPP, (caller)InvokeOSLAdjustMarksUPP, 3, 1},
    {"OSLCompare", (maker)NewOSLCompareUPP, (breaker)DisposeOSLCompareUPP, (caller)InvokeOSLCompareUPP, 4, 1},
    {"OSLCount", (maker)NewOSLCountUPP, (breaker)DisposeOSLCountUPP, (caller)InvokeOSLCountUPP, 4, 1},
    {"OSLDisposeToken", (maker)NewOSLDisposeTokenUPP, (breaker)DisposeOSLDisposeTokenUPP, (caller)InvokeOSLDisposeTokenUPP, 1, 1},
    {"OSLGetErrDesc", (maker)NewOSLGetErrDescUPP, (breaker)DisposeOSLGetErrDescUPP, (caller)InvokeOSLGetErrDescUPP, 1, 1},
    {"OSLGetMarkToken", (maker)NewOSLGetMarkTokenUPP, (breaker)DisposeOSLGetMarkTokenUPP, (caller)InvokeOSLGetMarkTokenUPP, 3, 1},
    {"OSLMark", (maker)NewOSLMarkUPP, (breaker)DisposeOSLMarkUPP, (caller)InvokeOSLMarkUPP, 3, 1},
    {"ResErr", (maker)NewResErrUPP, (breaker)DisposeResErrUPP, (caller)InvokeResErrUPP, 1, 0},
    {"SCSICallback", (maker)NewSCSICallbackUPP, (breaker)DisposeSCSICallbackUPP, (caller)InvokeSCSICallbackUPP, 1, 0},
    {"SelectorFunction", (maker)NewSelectorFunctionUPP, (breaker)DisposeSelectorFunctionUPP, (caller)InvokeSelectorFunctionUPP, 2, 1},
    {"SleepQ", (maker)NewSleepQUPP, (breaker)DisposeSleepQUPP, (caller)InvokeSleepQUPP, 2, 1},
    {"SystemSoundCompletion", (maker)NewSystemSoundCompletionUPP, (breaker)DisposeSystemSoundCompletionUPP, (caller)InvokeSystemSoundCompletionUPP, 2, 1},
    {"ThreadScheduler", (maker)NewThreadSchedulerUPP, (breaker)DisposeThreadSchedulerUPP, (caller)InvokeThreadSchedulerUPP, 1, 1},
    {"ThreadSwitch", (maker)NewThreadSwitchUPP, (breaker)DisposeThreadSwitchUPP, (caller)InvokeThreadSwitchUPP, 2, 0},
    {"ThreadTermination", (maker)NewThreadTerminationUPP, (breaker)DisposeThreadTerminationUPP, (caller)InvokeThreadTerminationUPP, 2, 0},
    {"UnicodeToTextFallback", (maker)NewUnicodeToTextFallbackUPP, (breaker)DisposeUnicodeToTextFallbackUPP, (caller)InvokeUnicodeToTextFallbackUPP, 8, 1},
    {"Timer", (maker)NewTimerUPP, (breaker)DisposeTimerUPP, (caller)InvokeTimerUPP, 1, 0},
};

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (unsigned k = 0; k < sizeof(table) / sizeof(*table); ++k) {
        void *upp = table[k].create((void *)callback);
        int a[13] = {0}, result = 0, right = 1;
        calls = 0;
        for (int i = 0; i < table[k].words; ++i)
            a[i] = 11 + i;
        if (table[k].invoke) {
            a[table[k].words] = (int)upp;
            result = table[k].invoke(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12]);
        }
        for (int i = 0; i < table[k].words; ++i)
            right &= seen[i] == 11 + i;
        printf("%s: same address %d called %d arguments %d result %d\n", table[k].name, upp == (void *)callback, calls, right,
               table[k].result ? result & 0xFF : 0);
        table[k].dispose(upp);
    }
    return 0;
}

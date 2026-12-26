// sdk: 10.6
// The text of string constants that programs compare, look up or register for.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <Cocoa/Cocoa.h>
#include <Carbon/Carbon.h>

#define S(name) {#name, (CFStringRef *)&name}
static const struct {
    const char *label;
    CFStringRef *at;
} constants[] = {
    S(kSpeechCharacterModeProperty),
    S(kSpeechCommandDelimiterProperty),
    S(kSpeechCommandPrefix),
    S(kSpeechCommandSuffix),
    S(kSpeechCurrentVoiceProperty),
    S(kSpeechErrorCFCallBack),
    S(kSpeechErrorCallbackCharacterOffset),
    S(kSpeechErrorCallbackSpokenString),
    S(kSpeechErrorCount),
    S(kSpeechErrorNewest),
    S(kSpeechErrorNewestCharacterOffset),
    S(kSpeechErrorOldest),
    S(kSpeechErrorOldestCharacterOffset),
    S(kSpeechErrorsProperty),
    S(kSpeechInputModeProperty),
    S(kSpeechModeLiteral),
    S(kSpeechModeNormal),
    S(kSpeechModePhoneme),
    S(kSpeechModeText),
    S(kSpeechNoEndingProsody),
    S(kSpeechNoSpeechInterrupt),
    S(kSpeechNumberModeProperty),
    S(kSpeechPhonemeCallBack),
    S(kSpeechPhonemeInfoExample),
    S(kSpeechPhonemeInfoHiliteEnd),
    S(kSpeechPhonemeInfoHiliteStart),
    S(kSpeechPhonemeInfoOpcode),
    S(kSpeechPhonemeInfoSymbol),
    S(kSpeechPhonemeSymbolsProperty),
    S(kSpeechPitchBaseProperty),
    S(kSpeechPitchModProperty),
    S(kSpeechPreflightThenPause),
    S(kSpeechRecentSyncProperty),
    S(kSpeechResetProperty),
    S(kSpeechSpeechDoneCallBack),
    S(kSpeechStatusNumberOfCharactersLeft),
    S(kSpeechStatusOutputPaused),
    S(kSpeechStatusPhonemeCode),
    S(kSpeechSyncCallBack),
    S(kSpeechSynthesizerInfoIdentifier),
    S(kSpeechSynthesizerInfoProperty),
    S(kSpeechSynthesizerInfoVersion),
    S(kSpeechTextDoneCallBack),
    S(kSpeechVoiceCreator),
    S(kSpeechVoiceID),
    S(kSpeechWordCFCallBack),
    S(NSApplicationDidChangeScreenParametersNotification),
    S(NSApplicationDidFinishLaunchingNotification),
    S(NSApplicationDidUpdateNotification),
    S(NSApplicationWillBecomeActiveNotification),
    S(NSApplicationWillFinishLaunchingNotification),
    S(NSApplicationWillResignActiveNotification),
    S(NSApplicationWillTerminateNotification),
    S(NSApplicationWillUpdateNotification),
    S(NSControlTextDidChangeNotification),
    S(NSControlTextDidEndEditingNotification),
    S(NSFullScreenModeSetting),
    S(NSFullScreenModeWindowLevel),
    S(NSGeneralPboard),
    S(NSMenuDidSendActionNotification),
    S(NSPasteboardTypePNG),
    S(NSPasteboardTypeTIFF),
    S(NSTextDidChangeNotification),
    S(NSViewBoundsDidChangeNotification),
    S(NSViewGlobalFrameDidChangeNotification),
    S(NSWindowDidChangeScreenNotification),
    S(NSWindowDidUpdateNotification),
    S(NSWorkspaceApplicationKey),
    S(NSWorkspaceDidActivateApplicationNotification),
    S(NSWorkspaceDidDeactivateApplicationNotification),
    S(NSWorkspaceDidLaunchApplicationNotification),
    S(NSWorkspaceDidTerminateApplicationNotification),
    S(NSWorkspaceDidWakeNotification),
    S(NSWorkspaceScreensDidSleepNotification),
    S(NSWorkspaceScreensDidWakeNotification),
    S(NSWorkspaceWillSleepNotification),
};

int main(void)
{
    for (size_t k = 0; k < sizeof(constants) / sizeof(constants[0]); ++k) {
        char text[200] = "NULL";
        CFStringRef s = *constants[k].at;
        if (s) CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
        printf("%s = %s\n", constants[k].label, text);
    }
    return 0;
}

// sdk: 10.6
#include <Carbon/Carbon.h>
#include <stdio.h>

static void string(const char *name, CFTypeRef s)
{
    char text[256] = "not a string";
    if (s && CFGetTypeID(s) == CFStringGetTypeID())
        CFStringGetCString(s, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s %s\n", name, text);
}

static void view(const char *name, HIViewID id) { printf("%s %08x %d\n", name, (unsigned)id.signature, (int)id.id); }

int main(void)
{
    string("kHITextViewClassID", kHITextViewClassID);
    string("kTISCategoryInkInputSource", kTISCategoryInkInputSource);
    string("kTISCategoryKeyboardInputSource", kTISCategoryKeyboardInputSource);
    string("kTISCategoryPaletteInputSource", kTISCategoryPaletteInputSource);
    string("kTISNotifyEnabledKeyboardInputSourcesChanged", kTISNotifyEnabledKeyboardInputSourcesChanged);
    string("kTISPropertyBundleID", kTISPropertyBundleID);
    string("kTISPropertyIconImageURL", kTISPropertyIconImageURL);
    string("kTISPropertyIconRef", kTISPropertyIconRef);
    string("kTISPropertyInputModeID", kTISPropertyInputModeID);
    string("kTISPropertyInputSourceCategory", kTISPropertyInputSourceCategory);
    string("kTISPropertyLocalizedName", kTISPropertyLocalizedName);
    string("kTISTypeCharacterPalette", kTISTypeCharacterPalette);
    string("kTISTypeInk", kTISTypeInk);
    string("kTISTypeKeyboardInputMethodModeEnabled", kTISTypeKeyboardInputMethodModeEnabled);
    string("kTISTypeKeyboardInputMethodWithoutModes", kTISTypeKeyboardInputMethodWithoutModes);
    string("kTISTypeKeyboardInputMode", kTISTypeKeyboardInputMode);
    string("kTISTypeKeyboardViewer", kTISTypeKeyboardViewer);
    string("kTXNActionAlignCenter", kTXNActionAlignCenter);
    string("kTXNActionAlignLeft", kTXNActionAlignLeft);
    string("kTXNActionAlignRight", kTXNActionAlignRight);
    string("kTXNActionChangeColor", kTXNActionChangeColor);
    string("kTXNActionChangeFont", kTXNActionChangeFont);
    string("kTXNActionChangeFontFeature", kTXNActionChangeFontFeature);
    string("kTXNActionChangeFontVariation", kTXNActionChangeFontVariation);
    string("kTXNActionChangeGlyphVariation", kTXNActionChangeGlyphVariation);
    string("kTXNActionChangeSize", kTXNActionChangeSize);
    string("kTXNActionChangeStyle", kTXNActionChangeStyle);
    string("kTXNActionChangeTextPosition", kTXNActionChangeTextPosition);
    string("kTXNActionClear", kTXNActionClear);
    string("kTXNActionCountOfAllChanges", kTXNActionCountOfAllChanges);
    string("kTXNActionCut", kTXNActionCut);
    string("kTXNActionDrop", kTXNActionDrop);
    string("kTXNActionMove", kTXNActionMove);
    string("kTXNActionPaste", kTXNActionPaste);
    string("kTXNActionUndoLast", kTXNActionUndoLast);
    string("kTXNDocumentAttributeAuthorKey", kTXNDocumentAttributeAuthorKey);
    string("kTXNDocumentAttributeCommentKey", kTXNDocumentAttributeCommentKey);
    string("kTXNDocumentAttributeCompanyNameKey", kTXNDocumentAttributeCompanyNameKey);
    string("kTXNDocumentAttributeCopyrightKey", kTXNDocumentAttributeCopyrightKey);
    string("kTXNDocumentAttributeCreationTimeKey", kTXNDocumentAttributeCreationTimeKey);
    string("kTXNDocumentAttributeEditorKey", kTXNDocumentAttributeEditorKey);
    string("kTXNDocumentAttributeKeywordsKey", kTXNDocumentAttributeKeywordsKey);
    string("kTXNDocumentAttributeModificationTimeKey", kTXNDocumentAttributeModificationTimeKey);
    string("kTXNDocumentAttributeSubjectKey", kTXNDocumentAttributeSubjectKey);
    string("kTXNDocumentAttributeTitleKey", kTXNDocumentAttributeTitleKey);
    string("kTXNMLTEDocumentType", kTXNMLTEDocumentType);
    string("kTXNQuickTimeDocumentType", kTXNQuickTimeDocumentType);
    string("kCFStreamPropertyFTPPassword", kCFStreamPropertyFTPPassword);
    view("kHIViewWindowTitleID", kHIViewWindowTitleID);
    view("kHIViewWindowToolbarButtonID", kHIViewWindowToolbarButtonID);
    view("kHIViewWindowToolbarID", kHIViewWindowToolbarID);
    return 0;
}

// sdk: 10.6
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <sys/stat.h>

static const char *nib_xml =
    "<?xml version=\"1.0\" standalone=\"yes\"?>\n"
    "<object class=\"NSIBObjectData\">\n"
    " <object name=\"rootObject\" class=\"NSCustomObject\" id=\"1\"/>\n"
    " <array count=\"3\" name=\"allObjects\">\n"
    "  <object class=\"IBCarbonRootControl\" id=\"20\">\n"
    "   <string name=\"bounds\">0 0 380 600</string>\n"
    "   <array count=\"2\" name=\"subviews\">\n"
    "    <object class=\"IBCarbonUserPane\" id=\"21\"><string name=\"bounds\">44 20 320 580</string>"
    "<ostype name=\"controlSignature\">EULA</ostype><int name=\"controlID\">1</int></object>\n"
    "    <object class=\"IBCarbonButton\" id=\"22\"><string name=\"bounds\">340 496 360 580</string>"
    "<string name=\"title\">Agree</string><ostype name=\"command\">ok  </ostype><int name=\"buttonType\">1</int></object>\n"
    "   </array>\n"
    "  </object>\n"
    "  <reference idRef=\"21\"/>\n"
    "  <object class=\"IBCarbonWindow\" id=\"30\">\n"
    "   <string name=\"windowRect\">233 152 613 752</string>\n"
    "   <string name=\"title\">License Agreement</string>\n"
    "   <reference name=\"rootControl\" idRef=\"20\"/>\n"
    "   <boolean name=\"compositing\">TRUE</boolean>\n"
    "   <int name=\"carbonWindowClass\">4</int>\n"
    "  </object>\n"
    " </array>\n"
    " <dictionary count=\"1\" name=\"nameTable\"><string>License</string><reference idRef=\"30\"/></dictionary>\n"
    "</object>\n";

static CFBundleRef make_nib_bundle(void)
{
    const char *tmp = getenv("TMPDIR");
    char dir[512], path[600];
    snprintf(dir, sizeof(dir), "%s/s32-root-reference.bundle", tmp && *tmp ? tmp : "/tmp");
    const char *parts[] = {"", "/Contents", "/Contents/Resources", "/Contents/Resources/Test.nib"};
    for (int k = 0; k < 4; ++k) {
        snprintf(path, sizeof(path), "%s%s", dir, parts[k]);
        mkdir(path, 0755);
    }
    snprintf(path, sizeof(path), "%s/Contents/Resources/Test.nib/objects.xib", dir);
    FILE *f = fopen(path, "w");
    if (!f) return NULL;
    fputs(nib_xml, f);
    fclose(f);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)dir, (CFIndex)strlen(dir), true);
    CFBundleRef bundle = url ? CFBundleCreate(NULL, url) : NULL;
    if (url) CFRelease(url);
    return bundle;
}

int main(void)
{
    CFBundleRef bundle = make_nib_bundle();
    IBNibRef nib = NULL;
    WindowRef window = NULL;
    OSStatus err = bundle ? CreateNibReferenceWithCFBundle(bundle, CFSTR("Test"), &nib) : -1;
    OSStatus werr = nib ? CreateWindowFromNib(nib, CFSTR("License"), &window) : -1;
    printf("nib %d, window %d\n", (int)err, (int)werr);
    ControlID id = {'EULA', 1};
    ControlRef pane = NULL;
    OSStatus found = window ? GetControlByID(window, &id, &pane) : -1;
    Rect r = {0, 0, 0, 0};
    if (pane) GetControlBounds(pane, &r);
    printf("user pane %d at %d %d %d %d\n", (int)found, r.top, r.left, r.bottom, r.right);
    HIViewRef root = window ? HIViewGetRoot(window) : NULL;
    HIViewRef content = NULL;
    if (root) HIViewFindByID(root, kHIViewWindowContentID, &content);
    UInt16 count = 0;
    if (content) CountSubControls(content, &count);
    printf("content subviews %d\n", (int)count);
    return 0;
}

#include "qt_rest.h"

#include <stdlib.h>

enum {
    qtParamErr = -2202,
    notAQTVRMovieErr = -30540,
    kQTVRQTVRType = QT_FOURCC('q', 't', 'v', 'r'),
    kQTVRUnknownType = QT_FOURCC('?', '?', '?', '?'),
};

BRIDGE(b_QTVRGetQTVRTrack)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    int32_t index = (int32_t)A(c, 1);
    uint32_t found = 0;
    for (int k = 0; m && index > 0 && k < m->ntracks; ++k) {
        struct qt_track *t = m->tracks[k];
        if (t->media && t->media->type == kQTVRQTVRType && --index == 0) found = t->handle;
    }
    R32(c, found);
}

BRIDGE(b_QTVRGetQTVRInstance)
{
    qt_clear32(A(c, 0));
    R32(c, (uint32_t)notAQTVRMovieErr);
}

struct failure {
    const char *name;
    char result;
};

static const struct failure failures[] = {
    {"_QTVRAnglesToCoord", 'e'},
    {"_QTVRBeginUpdateStream", 'e'},
    {"_QTVRCallInterceptedProc", 'e'},
    {"_QTVRColumnToPan", 'f'},
    {"_QTVRCoordToAngles", 'e'},
    {"_QTVREnableFrameAnimation", 'e'},
    {"_QTVREnableHotSpot", 'e'},
    {"_QTVREnableTransition", 'e'},
    {"_QTVREnableViewAnimation", 'e'},
    {"_QTVREndUpdateStream", 'e'},
    {"_QTVRGetAngularUnits", 'u'},
    {"_QTVRGetAnimationSetting", 'e'},
    {"_QTVRGetAvailableResolutions", 'e'},
    {"_QTVRGetBackBufferMemInfo", 'e'},
    {"_QTVRGetBackBufferSettings", 'e'},
    {"_QTVRGetConstraintStatus", 'z'},
    {"_QTVRGetConstraints", 'e'},
    {"_QTVRGetControlSetting", 'e'},
    {"_QTVRGetCurrentMouseMode", 'z'},
    {"_QTVRGetCurrentNodeID", 'z'},
    {"_QTVRGetCurrentViewDuration", 'z'},
    {"_QTVRGetFieldOfView", 'f'},
    {"_QTVRGetFrameAnimation", 'z'},
    {"_QTVRGetFrameRate", 'f'},
    {"_QTVRGetHotSpotRegion", 'e'},
    {"_QTVRGetHotSpotType", 'e'},
    {"_QTVRGetImagingProperty", 'e'},
    {"_QTVRGetInteractionProperty", 'e'},
    {"_QTVRGetMouseDownTracking", 'z'},
    {"_QTVRGetMouseOverTracking", 'z'},
    {"_QTVRGetNodeInfo", 'e'},
    {"_QTVRGetNodeType", 't'},
    {"_QTVRGetPanAngle", 'f'},
    {"_QTVRGetTiltAngle", 'f'},
    {"_QTVRGetVRWorld", 'e'},
    {"_QTVRGetViewAnimation", 'z'},
    {"_QTVRGetViewCenter", 'e'},
    {"_QTVRGetViewCurrentTime", 'z'},
    {"_QTVRGetViewParameter", 'e'},
    {"_QTVRGetViewRate", 'f'},
    {"_QTVRGetViewState", 'e'},
    {"_QTVRGetViewStateCount", 'z'},
    {"_QTVRGetViewingLimits", 'e'},
    {"_QTVRGetVisible", 'z'},
    {"_QTVRGetVisibleHotSpots", 'z'},
    {"_QTVRGoToNodeID", 'e'},
    {"_QTVRInstallInterceptProc", 'e'},
    {"_QTVRInteractionNudge", 'e'},
    {"_QTVRMouseDown", 'e'},
    {"_QTVRMouseEnter", 'e'},
    {"_QTVRMouseLeave", 'e'},
    {"_QTVRMouseStillDown", 'e'},
    {"_QTVRMouseStillDownExtended", 'e'},
    {"_QTVRMouseUp", 'e'},
    {"_QTVRMouseUpExtended", 'e'},
    {"_QTVRMouseWithin", 'e'},
    {"_QTVRNudge", 'e'},
    {"_QTVRPanToColumn", 'z'},
    {"_QTVRPtToAngles", 'e'},
    {"_QTVRPtToHotSpotID", 'e'},
    {"_QTVRRefreshBackBuffer", 'e'},
    {"_QTVRReplaceCursor", 'e'},
    {"_QTVRRowToTilt", 'f'},
    {"_QTVRSetAngularUnits", 'e'},
    {"_QTVRSetAnimationSetting", 'e'},
    {"_QTVRSetBackBufferImagingProc", 'e'},
    {"_QTVRSetBackBufferPrefs", 'e'},
    {"_QTVRSetConstraints", 'e'},
    {"_QTVRSetControlSetting", 'e'},
    {"_QTVRSetEnteringNodeProc", 'e'},
    {"_QTVRSetFieldOfView", 'e'},
    {"_QTVRSetFrameRate", 'e'},
    {"_QTVRSetImagingProperty", 'e'},
    {"_QTVRSetInteractionProperty", 'e'},
    {"_QTVRSetLeavingNodeProc", 'e'},
    {"_QTVRSetMouseDownTracking", 'e'},
    {"_QTVRSetMouseOverHotSpotProc", 'e'},
    {"_QTVRSetMouseOverTracking", 'e'},
    {"_QTVRSetPanAngle", 'e'},
    {"_QTVRSetPrescreenImagingCompleteProc", 'e'},
    {"_QTVRSetTiltAngle", 'e'},
    {"_QTVRSetTransitionProperty", 'e'},
    {"_QTVRSetViewCenter", 'e'},
    {"_QTVRSetViewCurrentTime", 'e'},
    {"_QTVRSetViewParameter", 'e'},
    {"_QTVRSetViewRate", 'e'},
    {"_QTVRSetViewState", 'e'},
    {"_QTVRSetVisible", 'e'},
    {"_QTVRShowDefaultView", 'e'},
    {"_QTVRTiltToRow", 'z'},
    {"_QTVRTriggerHotSpot", 'e'},
    {"_QTVRUpdate", 'e'},
    {"_QTVRWrapAndConstrain", 'e'},
};

enum { FAILURE_COUNT = sizeof(failures) / sizeof(failures[0]) };

BRIDGE(b_QTVRNoInstance)
{
    const char *name = bridge_current_name(c);
    const struct failure *f = NULL;
    for (int k = 0; name && !f && k < FAILURE_COUNT; ++k)
        if (!strcmp(failures[k].name, name)) f = &failures[k];
    if (!f) {
        R32(c, (uint32_t)qtParamErr);
        return;
    }
    switch (f->result) {
    case 'f':
        RD(c, 0.0);
        break;
    case 'z':
        R32(c, 0);
        break;
    case 'u':
        R32(c, ~0u);
        break;
    case 't':
        R32(c, kQTVRUnknownType);
        break;
    default:
        R32(c, (uint32_t)qtParamErr);
    }
}

void qt_vr_register(void)
{
    static struct bridge_def defs[FAILURE_COUNT + 2];
    for (int k = 0; k < FAILURE_COUNT; ++k) defs[k] = (struct bridge_def)BFN(failures[k].name, b_QTVRNoInstance);
    defs[FAILURE_COUNT] = (struct bridge_def)BFN("_QTVRGetQTVRTrack", b_QTVRGetQTVRTrack);
    defs[FAILURE_COUNT + 1] = (struct bridge_def)BFN("_QTVRGetQTVRInstance", b_QTVRGetQTVRInstance);
    bridge_register(defs, FAILURE_COUNT + 2);
}

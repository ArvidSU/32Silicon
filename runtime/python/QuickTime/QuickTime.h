/* The current SDK has no QuickTime. Python's Mac glue only passes these through. */
#ifndef S32_PYTHON_QUICKTIME_H
#define S32_PYTHON_QUICKTIME_H
#include <Carbon/Carbon.h>
typedef struct MovieType **Movie;
typedef struct TrackType **Track;
typedef struct MediaType **Media;
typedef struct UserDataRecord **UserData;
typedef struct TimeBaseRecord *TimeBase;
typedef ComponentInstance MovieController;
#endif

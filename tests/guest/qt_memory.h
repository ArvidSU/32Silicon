#ifndef QT_MEMORY_H
#define QT_MEMORY_H

static inline void qt_keep_media_in_memory(Movie movie)
{
    Handle data = NewHandle(0), ref = NULL;
    PtrToHand(&data, &ref, sizeof data);
    SetMovieDefaultDataRef(movie, ref, 'hndl');
    DisposeHandle(ref);
}

#endif

#include <stdio.h>
#include "qt_decls.h"

int main(void)
{
    EnterMovies();
    SeqGrabComponent grabber = OpenDefaultComponent(SeqGrabComponentType, 0);
    printf("grabber %d initialize %d\n", grabber != NULL, grabber ? (int)SGInitialize(grabber) : -1);
    SGChannel channel = (SGChannel)1;
    printf("video channel %d\n", grabber ? (int)SGNewChannel(grabber, VideoMediaType, &channel) : -1);
    printf("sound channel %d\n", grabber ? (int)SGNewChannel(grabber, SoundMediaType, &channel) : -1);
    printf("close %d\n", grabber ? (int)CloseComponent(grabber) : -1);
    ExitMovies();
    return 0;
}

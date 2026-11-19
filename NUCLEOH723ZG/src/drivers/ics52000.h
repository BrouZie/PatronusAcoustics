#ifndef ICS_52000_H
#define ICS_52000_H

#include "types.h"

bool32 ics52000_init(void);
bool32 ics52000_read(AudioFrameView* view);
bool32 is_interesting(const AudioFrameView* view);
void ics52000_set_mode(MicMode m, AudioFrameView* view);

#endif

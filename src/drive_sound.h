// Floppy drive noise (motor hum and head step clicks), synthesized, as WinAPE's "Disc Drive Sounds".
// Played on one extra audio device, independent of the CPC sound; the printer noise is mixed in there too
// (some audio drivers do not allow more than one extra device).
#ifndef DRIVE_SOUND_H
#define DRIVE_SOUND_H

void drive_sound_update();    // call once per frame (also starts/stops the shared effects device)
void effects_set_printer(bool on);   // printer needle noise on/off (mixed into the same audio device)
void drive_sound_shutdown();  // close the audio device

#endif

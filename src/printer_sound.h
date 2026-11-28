// Printer needle noise (same recording as in Hatari/WinApe): a looped sample that starts with the first
// character printed and stops 1.5 s after the last one. Played on its own audio device, independent of the CPC sound.
#ifndef PRINTER_SOUND_H
#define PRINTER_SOUND_H

void printer_sound_note_char();   // a character reached the printer
void printer_sound_update();      // call once per frame: stops the noise after the printer went quiet
void printer_sound_stop();        // stop immediately
void printer_sound_shutdown();    // close the audio device

#endif

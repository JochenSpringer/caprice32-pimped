#include "printer_sound.h"

#include <SDL.h>
#include "cap32.h"
#include "drive_sound.h"

extern t_CPC CPC;

namespace {
constexpr Uint32 TAIL_MS = 1500;           // noise continues this long after the last character
bool playing = false;
Uint32 lastChar = 0;
}

void printer_sound_note_char()
{
  if (!CPC.printer_sound) return;
  const Uint32 now = SDL_GetTicks();
  // a few stray bytes (e.g. a hardware probe by a ROM) are not printing: the noise starts with the 3rd character within a second
  static Uint32 firstChar = 0;
  static int count = 0;
  if (count == 0 || now - firstChar > 1000) { firstChar = now; count = 0; }
  ++count;
  lastChar = now;
  if (count < 3) return;
  if (!playing) {
    playing = true;
    effects_set_printer(true);
  }
}

void printer_sound_update()
{
  if (playing && (!CPC.printer_sound || SDL_GetTicks() - lastChar > TAIL_MS)) {
    printer_sound_stop();
  }
}

void printer_sound_stop()
{
  playing = false;
  effects_set_printer(false);
}

void printer_sound_shutdown()
{
  printer_sound_stop();
}

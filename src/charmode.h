// Character mode for the PC keyboard: the character the PC key produces is typed on the CPC,
// whatever key combination the CPC needs for it (like pasting text, but live).
// The key combination is looked up in the CPC firmware's *current* key translation tables
// (normal / shift / ctrl), so KEY DEF changes and national key tables of the running software
// (e.g. a German word processor) are respected.
#ifndef CHARMODE_H
#define CHARMODE_H

#include <SDL.h>
#include "types.h"

// Make sure SDL text input is active exactly when the mode is enabled (call once per frame)
void charmode_sync_text_input();
// SDL_TEXTINPUT event (UTF-8 text typed on the PC keyboard). Returns true if consumed.
bool charmode_text_input(const char* utf8);
// SDL_KEYDOWN/SDL_KEYUP: returns true if the key is a text key that is handled as a character
// (the normal key-to-key translation must then be skipped).
bool charmode_is_text_key(const SDL_Keysym& keysym);
// Press/release the queued keys; call once per frame
void charmode_update(dword frame);
// Drop everything queued (e.g. after a reset)
void charmode_reset();

// For tests: scancode (with MOD_CPC_SHIFT / MOD_CPC_CTRL) that makes the CPC produce 'code', or 0xff
dword charmode_scancode_for_code(byte code);
// For tests: CPC character code for a Unicode code point (umlauts -> ASCII positions), or -1
int charmode_cpc_code(unsigned int codepoint);

#endif

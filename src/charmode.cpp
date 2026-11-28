#include "charmode.h"

#include <deque>
#include "cap32.h"
#include "keyboard.h"
#include "log.h"

extern t_CPC CPC;
extern byte* pbRAM;
extern byte* pbROMlo;
extern byte keyboard_matrix[16];

namespace {

constexpr int TABLE_SIZE = 80;          // one table: 10 matrix rows x 8 bits
constexpr int TABLES = 3;               // normal, shift, control
constexpr size_t TABLE_BLOCK = TABLE_SIZE * TABLES;
constexpr unsigned int SCAN_FROM = 0x8000;   // the firmware keeps its tables in the upper RAM
constexpr unsigned int SCAN_TO = 0xC000;
constexpr int HOLD_FRAMES = 2;
constexpr int GAP_FRAMES = 1;
constexpr size_t MAX_QUEUE = 64;

std::deque<dword> queue;
dword current = 0xff;
int state = 0;          // 0 idle, 1 key held, 2 gap
dword until = 0;
int cachedOffset = -1;  // where the tables were found last time (RAM address)

const byte* RomTable()
{
  if (!pbROMlo) return nullptr;
  switch (CPC.model) {
    case 0: return pbROMlo + 0x1d69;                         // 464
    case 1: case 2: case 3: return pbROMlo + 0x1eef;         // 664, 6128, 6128+
    default: return nullptr;
  }
}

// The firmware copies the tables from the ROM to RAM when it starts and KEY DEF changes them there.
// So: find the RAM block that is most similar to the ROM table.
const byte* FindTables()
{
  const byte* rom = RomTable();
  if (!rom || !pbRAM) return nullptr;
  auto score = [&](unsigned int addr) {
    int same = 0;
    for (size_t i = 0; i < TABLE_BLOCK; ++i) {
      if (pbRAM[addr + i] == rom[i]) ++same;
    }
    return same;
  };
  const int enough = static_cast<int>(TABLE_BLOCK) * 3 / 4;
  if (cachedOffset >= 0 && score(static_cast<unsigned int>(cachedOffset)) >= enough) {
    return pbRAM + cachedOffset;
  }
  int best = -1;
  int bestScore = 0;
  for (unsigned int addr = SCAN_FROM; addr + TABLE_BLOCK <= SCAN_TO; ++addr) {
    if (pbRAM[addr] != rom[0] && pbRAM[addr + 1] != rom[1]) continue; // quick reject
    const int s = score(addr);
    if (s > bestScore) {
      bestScore = s;
      best = static_cast<int>(addr);
    }
  }
  if (best >= 0 && bestScore >= enough) {
    cachedOffset = best;
    return pbRAM + best;
  }
  cachedOffset = -1;
  return nullptr;
}

} // namespace

int charmode_cpc_code(unsigned int cp)
{
  if (cp == '\n' || cp == '\r') return 0x0D;
  if (cp >= 0x20 && cp < 0x7F) return static_cast<int>(cp);
  if (CPC.char_umlauts) {
    // The CPC has no umlauts in its ASCII set; the German character set puts them on these positions
    switch (cp) {
      case 0xE4: return '{';   // ä
      case 0xF6: return '|';   // ö
      case 0xFC: return '}';   // ü
      case 0xDF: return '~';   // ß
      case 0xC4: return '[';   // Ä
      case 0xD6: return '\\';  // Ö
      case 0xDC: return ']';   // Ü
      default: break;
    }
  }
  return -1;
}

dword charmode_scancode_for_code(byte code)
{
  const byte* tables = FindTables();
  if (!tables) return 0xff;
  for (int t = 0; t < TABLES; ++t) {
    for (int key = 0; key < TABLE_SIZE; ++key) {
      if (key == 21 || key == 23) continue; // key numbers of Shift and Control: never "type" those themselves
      if (tables[t * TABLE_SIZE + key] != code) continue;
      // table index = row * 8 + bit; hardware scancode = row << 4 | bit
      const dword scancode = static_cast<dword>(((key >> 3) << 4) | (key & 7));
      return scancode | (t == 1 ? MOD_CPC_SHIFT : 0) | (t == 2 ? MOD_CPC_CTRL : 0);
    }
  }
  return 0xff;
}

void charmode_sync_text_input()
{
  const bool want = CPC.char_mode != 0;
  if (want != (SDL_IsTextInputActive() == SDL_TRUE)) {
    if (want) SDL_StartTextInput(); else SDL_StopTextInput();
  }
}

bool charmode_is_text_key(const SDL_Keysym& k)
{
  if (!CPC.char_mode) return false;
  if (k.mod & (KMOD_CTRL | KMOD_LALT | KMOD_GUI)) return false; // shortcuts and CPC COPY/CTRL combinations keep working as keys
  const SDL_Keycode s = k.sym;
  if (s == SDLK_SPACE) return false;                              // space is held like a normal key
  return (s > 0x20 && s < 0x7F) || (s >= 0xA0 && s <= 0xFF);
}

bool charmode_text_input(const char* utf8)
{
  if (!CPC.char_mode || !utf8) return false;
  const unsigned char* p = reinterpret_cast<const unsigned char*>(utf8);
  while (*p) {
    unsigned int cp = 0;
    int extra = 0;
    if (*p < 0x80) { cp = *p; extra = 0; }
    else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; extra = 1; }
    else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; extra = 2; }
    else { cp = *p & 0x07; extra = 3; }
    ++p;
    for (int i = 0; i < extra && *p; ++i, ++p) cp = (cp << 6) | (*p & 0x3F);
    const int code = charmode_cpc_code(cp);
    if (code < 0) continue;                                       // no CPC counterpart: stays unassigned
    const dword sc = charmode_scancode_for_code(static_cast<byte>(code));
    if (sc == 0xff) {
      LOG_DEBUG("Character mode: no CPC key produces character code " << code);
      continue;
    }
    if (queue.size() < MAX_QUEUE) queue.push_back(sc);
  }
  return true;
}

void charmode_update(dword frame)
{
  if (state == 1 && frame >= until) {
    applyKeypress(current, keyboard_matrix, false);
    state = 2;
    until = frame + GAP_FRAMES;
  } else if (state == 2 && frame >= until) {
    state = 0;
  }
  if (state == 0 && !queue.empty()) {
    current = queue.front();
    queue.pop_front();
    applyKeypress(current, keyboard_matrix, true);
    state = 1;
    until = frame + HOLD_FRAMES;
  }
}

void charmode_reset()
{
  queue.clear();
  if (state == 1) applyKeypress(current, keyboard_matrix, false);
  state = 0;
  cachedOffset = -1;
}

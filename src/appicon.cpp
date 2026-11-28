#include "SDL.h"
#include "appicon.h"
#include "appicon_data.h"

void appicon_apply(SDL_Window* window)
{
   if (!window) return;
   SDL_Surface* icon = SDL_CreateRGBSurfaceWithFormatFrom(const_cast<unsigned char*>(appicon_rgba), 64, 64, 32, 64 * 4, SDL_PIXELFORMAT_RGBA32);
   if (icon) {
      SDL_SetWindowIcon(window, icon);
      SDL_FreeSurface(icon);
   }
}

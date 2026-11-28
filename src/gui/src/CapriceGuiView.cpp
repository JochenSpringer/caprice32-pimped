#include "CapriceGuiView.h"
#include "CapriceMenu.h"

using namespace wGui;

CapriceGuiView::CapriceGuiView(CApplication& application, SDL_Surface* surface, SDL_Surface* backSurface, const CRect& WindowRect, MenuItem item) : CView(application, surface, backSurface, WindowRect)
{
  Application().MessageServer()->RegisterMessageClient(this, CMessage::CTRL_MESSAGEBOXRETURN);
  if (item == MenuItem::NONE) {
    m_bSingleDialog = (item != MenuItem::NONE);
  m_menuFrame = new CapriceMenu(CRect(CPoint(m_pScreenSurface->w / 2 - 70, m_pScreenSurface->h / 2 - 160), 140, 320), this, m_pScreenSurface, nullptr);
  } else {
    // Only the requested dialog is shown; the frame holding it is invisible (1x1 pixel)
    m_menuFrame = new CapriceMenu(CRect(CPoint(0, 0), 1, 1), this, m_pScreenSurface, nullptr, item);
  }
}

// judb Show the Caprice32 emulation display, and our CCaGuiView (CView) on top of it.
// The only CView object in Caprice32 is the first window you see when you activate the gui.
void CapriceGuiView::PaintToSurface(SDL_Surface& ScreenSurface, SDL_Surface& FloatingSurface, const CPoint& Offset) const
{
  if (m_bVisible)
  {
    // Leave once the single dialog was closed
    if (m_bSingleDialog && m_menuFrame && m_menuFrame->GetChildWindows().empty()) {
      Application().MessageServer()->QueueMessage(new CMessage(CMessage::APP_EXIT, nullptr, const_cast<CapriceGuiView*>(this)));
    }
    // Reset backgound
    SDL_BlitSurface(m_pBackSurface, nullptr, &ScreenSurface, nullptr);

    // Draw all child windows recursively
    for (const auto child : m_ChildWindows)
    {
      if (child)
      {
        child->PaintToSurface(ScreenSurface, FloatingSurface, Offset);
      }
    }
  }
}

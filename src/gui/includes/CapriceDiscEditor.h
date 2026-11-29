// Disc editor window: the files of a disc image in drive A/B, exchanged with the file system of the PC.
#ifndef _WG_CAPRICEDISCEDITOR_H_
#define _WG_CAPRICEDISCEDITOR_H_

#include <string>
#include <vector>
#include "wg_button.h"
#include "wg_checkbox.h"
#include "wg_dropdown.h"
#include "wg_editbox.h"
#include "wg_groupbox.h"
#include "wg_navigationbar.h"
#include "wg_frame.h"
#include "wg_label.h"
#include "wg_listbox.h"
#include "wg_view.h"
#include "cap32.h"
#include "dsk_fs.h"

constexpr int DISCED_WIDTH = 520;    // logical size, multiplied by g_settingsScale
constexpr int DISCED_HEIGHT = 372;
extern double g_settingsScale;

namespace wGui
{
    class CapriceDiscEditor : public CFrame {
      public:
        CapriceDiscEditor(const CRect& WindowRect, CWindow* pParent, t_drive* drive, t_slot* slot, const std::string& driveName);
        ~CapriceDiscEditor() override;
        bool HandleMessage(CMessage* pMessage) override;
        void CloseFrame() override;

      private:
        void Refresh();
        void SetStatus(const std::string& text);
        std::vector<DskEntry> Selected() const;
        void DoExport(bool all);
        void DoImport();
        void DoDelete();
        void DoRename();
        void DoSave();
        void ShowError(const std::string& text);
        bool ImportPath(const std::string& path);
        void SelectPage(unsigned int index);
        // sector editor
        t_sector* CurrentSector();
        void FillTracks();
        void FillSectors();
        void ShowSector();
        void SelectSectorRelative(int delta);
        void ApplyRow();
        static std::string HexRow(const uint8_t* data, unsigned offset, unsigned total);
        static std::string Row(const DskEntry& e);

        t_drive* m_drive;
        t_slot* m_slot;
        std::string m_driveName;
        std::vector<DskEntry> m_entries;
        CListBox* m_pList = nullptr;
        CLabel* m_pStatus = nullptr;
        CLabel* m_pMessage = nullptr;
        CCheckBox* m_pSystem = nullptr;
        CCheckBox* m_pHeaders = nullptr;
        CEditBox* m_pName = nullptr;
        CButton *m_pExport = nullptr, *m_pExportAll = nullptr, *m_pImport = nullptr, *m_pDelete = nullptr,
                *m_pRename = nullptr, *m_pSave = nullptr, *m_pClose = nullptr;
        CNavigationBar* m_pNav = nullptr;
        CGroupBox *m_pPageFs = nullptr, *m_pPageSec = nullptr;
        CDropDown *m_pTrack = nullptr, *m_pSide = nullptr, *m_pSector = nullptr;
        CListBox* m_pHex = nullptr;
        CLabel* m_pSecInfo = nullptr;
        CEditBox* m_pRowEdit = nullptr;
        CButton *m_pApply = nullptr, *m_pPrev = nullptr, *m_pNext = nullptr;
        int m_secTrack = -1, m_secSide = -1, m_secIndex = -1, m_prevRow = -1;
        bool m_secBusy = false;
        bool m_prevSystem = false;
        int m_prevSel = -2;
        CapriceDiscEditor(const CapriceDiscEditor&) = delete;
        CapriceDiscEditor& operator=(const CapriceDiscEditor&) = delete;
    };

    class CapriceDiscEditorView : public CView
    {
      public:
        CapriceDiscEditorView(CApplication& application, SDL_Surface* surface, SDL_Renderer* renderer, SDL_Texture* texture,
                              const CRect& WindowRect, t_drive* drive, t_slot* slot, const std::string& driveName);
        ~CapriceDiscEditorView() override = default;
        void PaintToSurface(SDL_Surface& ScreenSurface, SDL_Surface& FloatingSurface, const CPoint& Offset) const override;
        void Flip() const override;
        void Close() override;
      private:
        CapriceDiscEditor* m_pFrame;
        SDL_Renderer* m_pRenderer;
        SDL_Texture* m_pTexture;
    };
}

#endif

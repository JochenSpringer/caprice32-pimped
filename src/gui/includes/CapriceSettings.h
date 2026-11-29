// 'Settings' window for Caprice32: the pages and settings of the WinAPE setup dialog
// (General, Display, Sound, Memory, Input, Other).
//
// WinAPE settings that Caprice32 does not have are shown grayed out, so that nothing is missing from the
// overview. Settings that only exist in Caprice32 are placed on the page they belong to.
// The window is a separate OS window (like the developer tools), it is not drawn into the emulator screen.
#ifndef _WG_CAPRICE32SETTINGS_H_
#define _WG_CAPRICE32SETTINGS_H_

#include <string>
#include <vector>
#include "wg_button.h"
#include "wg_checkbox.h"
#include "wg_dropdown.h"
#include "wg_editbox.h"
#include "wg_frame.h"
#include "wg_groupbox.h"
#include "wg_label.h"
#include "wg_navigationbar.h"
#include "wg_radiobutton.h"
#include "wg_scrollbar.h"
#include "wg_view.h"
#include "cap32.h"
#include "filedialog.h"

constexpr int SETTINGS_WIDTH = 640;   // logical size, multiplied by g_settingsScale
constexpr int SETTINGS_HEIGHT = 424;
extern double g_settingsScale;       // the whole window (geometry and font) is built at this scale (e.g. 1.5, 2)

namespace wGui
{
    class CapriceSettings : public CFrame {
      public:
        //! \param pParent A pointer to the parent view
        CapriceSettings(const CRect& WindowRect, CWindow* pParent, CFontEngine* pFontEngine);
        ~CapriceSettings() override;

        bool HandleMessage(CMessage* pMessage) override;

        //! Ends the settings application (the window is closed by the caller)
        void CloseFrame() override;

        //! Show page 0 (General) ... 5 (Other)
        void SelectPage(unsigned int index);

        //! true if OK or Save was clicked: the new values are then already stored in CPC
        bool Accepted() const { return m_bAccepted; }
        //! true if Save was clicked: the configuration should be written to cap32.cfg
        bool SaveRequested() const { return m_bSave; }

        //! Description ("Page / Group: Control") of every WinAPE setting that is shown grayed out
        const std::vector<std::string>& Unavailable() const { return m_unavailable; }

      private:
        // ---- building the pages ----
        void BuildGeneral(CGroupBox* page);
        void BuildDisplay(CGroupBox* page);
        void BuildSound(CGroupBox* page);
        void BuildMemory(CGroupBox* page);
        void BuildInput(CGroupBox* page);
        void BuildOther(CGroupBox* page);
        void BuildCommands(CGroupBox* page);
        void AddCommand(CWindow* parent, int x, int y, const std::string& text, const std::string& key, bool emuKey, int value, int width = 118);
        bool RunCommand(const CMessageClient* source);
        struct CommandItem { CButton* button; bool emuKey; int value; };
        std::vector<CommandItem> m_commands;

        // A control with its label. Controls that Caprice32 has no equivalent for are created
        // with available=false: grayed out, not clickable, not focusable.
        struct CheckItem { CCheckBox* box; CLabel* label; bool available; };
        struct RadioItem { CRadioButton* radio; CLabel* label; bool available; };
        CheckItem AddCheck(CWindow* parent, int x, int y, const std::string& text, bool value, bool available = true);
        RadioItem AddRadio(CWindow* parent, int x, int y, const std::string& text, bool value, bool available = true);
        CLabel* AddLabel(CWindow* parent, int x, int y, const std::string& text, bool available = true);
        CDropDown* AddDropDown(CWindow* parent, int x, int y, int w, const std::vector<std::string>& items, int selected, bool available = true);
        CScrollBar* AddSlider(CWindow* parent, int x, int y, int w, int min, int max, int step, int value, bool available = true);
        CEditBox* AddEdit(CWindow* parent, int x, int y, int w, const std::string& text, bool available = true, bool readOnly = false);
        CButton* AddButton(CWindow* parent, int x, int y, int w, int h, const std::string& text, bool available = true);
        CGroupBox* AddGroup(CWindow* parent, int x, int y, int w, int h, const std::string& caption);
        void Gray(CWindow* window, const std::string& what);   // disable + remember in m_unavailable

        // ---- helpers ----
        void ShowPrinterPanel();
        void UpdateRamTotal();
        void UpdateValueLabels();
        // "..." buttons next to an edit box: show the PC's file dialog
        struct BrowseItem { CButton* button; CEditBox* edit; std::string kind, title, filterName, patterns; FileDialogMode mode; std::string defaultDir; };
        CButton* AddBrowse(CWindow* parent, int x, int y, CEditBox* edit, const std::string& kind, const std::string& title,
                           const std::string& filterName, const std::string& patterns, FileDialogMode mode = FileDialogMode::OPEN, const std::string& defaultDir = "");
        bool HandleBrowse(const CMessageClient* source);
        std::vector<BrowseItem> m_browse;
        std::vector<CButton*> m_pRomClear;
        static bool Checked(const CheckItem& item) { return item.box->GetCheckBoxState() == CCheckBox::CHECKED; }
        static bool Checked(const RadioItem& item) { return item.radio->GetState() == CRadioButton::CHECKED; }
        void ApplyToCPC();       // copies the controls to the global CPC (called by OK and Save)
        void ShowHelp();

        // ---- window structure ----
        CNavigationBar* m_pNavigationBar = nullptr;
        std::vector<CGroupBox*> m_pages;
        unsigned int m_iPage = 0;
        std::string m_sPageName;     // for the list of unavailable settings
        std::string m_sGroupName;
        std::vector<std::string> m_unavailable;
        CButton* m_pButtonOk = nullptr;
        CButton* m_pButtonCancel = nullptr;
        CButton* m_pButtonSave = nullptr;
        CButton* m_pButtonHelp = nullptr;
        bool m_bAccepted = false;
        bool m_bSave = false;
        bool m_bInitialPlus = false;

        // ---- General ----
        CScrollBar* m_pSpeed = nullptr;
        CLabel* m_pSpeedValue = nullptr;
        CheckItem m_turbo{};
        CDropDown* m_pModel = nullptr;
        CheckItem m_plus{};
        CheckItem m_autoPause{};

        // ---- Display ----
        RadioItem m_colour{}, m_green{}, m_grey{};
        CScrollBar* m_pBrightness = nullptr;
        CLabel* m_pBrightnessValue = nullptr;
        CDropDown* m_pPlugin = nullptr;
        std::vector<unsigned int> m_pluginIndex;
        CDropDown* m_pScale = nullptr;
        CheckItem m_aspect{}, m_fps{}, m_fullscreen{}, m_led{};

        // ---- Sound ----
        RadioItem m_soundNone{}, m_soundSpeaker{}, m_soundSdl{};
        CDropDown* m_pRate = nullptr;
        RadioItem m_bits8{}, m_bits16{}, m_mono{}, m_stereo{};
        CScrollBar* m_pVolume = nullptr;
        CLabel* m_pVolumeValue = nullptr;

        // ---- Memory ----
        RadioItem m_ram64{}, m_ram128{}, m_ram320{}, m_ram576{}, m_ram4m{};
        CheckItem m_silicon{};
        CLabel* m_pRamTotal = nullptr;
        std::vector<CEditBox*> m_pRomButtons;   // one edit box per expansion ROM slot (type the path or use "...")
        CEditBox* m_pSysLower = nullptr;        // firmware (lower ROM) file
        CEditBox* m_pSysBasic = nullptr;        // BASIC (upper ROM 0) file
        int m_baseModel = 2;                    // CPC model behind the entry "Customized"
        bool m_bSync = false;
        bool m_prevM4 = false;
        std::string m_prevRom6, m_prevM4Rom;
        void SyncM4Slot();
        void SyncModelRoms(const CMessageClient* source);
        void SetSystemRomDefaults(int model);
        static std::string SystemRomDefault(int model, int part);
        static std::string NormalizeRomName(const std::string& file);
        CRadioButton* m_pHzDummy = nullptr;
        RadioItem m_hz50{}, m_hz60{};
        CButton* m_pButtonSaveAs = nullptr;
        CButton* m_pButtonLoad = nullptr;
        void SaveSettingsAs();
        void LoadSettingsFile();

        // ---- Input ----
        CheckItem m_joystick{};
        CheckItem m_charMode{}, m_umlauts{};
        CDropDown* m_pCpcLanguage = nullptr;
        CDropDown* m_pPcLayout = nullptr;
        std::vector<std::string> m_mapFiles;
        CDropDown* m_pJoystickEmulation = nullptr;

        // ---- Other ----
        RadioItem m_prnOff{}, m_prnDigiblaster{}, m_prnPdf{}, m_prnPrinter{}, m_prnFile{}, m_prnAsm{};
        CWindow* m_pPanelPdf = nullptr;
        CWindow* m_pPanelFile = nullptr;
        CWindow* m_pPanelPrinter = nullptr;
        CWindow* m_pPanelAsm = nullptr;
        CDropDown* m_pPdfModel = nullptr;
        CDropDown* m_pPdfPaper = nullptr;
        CEditBox* m_pPrinterFile = nullptr;
        CheckItem m_net4cpc{};
        CheckItem m_multiface{};
        CheckItem m_m4{}, m_prn8bit{}, m_sndPrinter{}, m_sndDrive{}, m_sndTape{};
        CEditBox* m_pM4Rom = nullptr;
        CEditBox* m_pM4Root = nullptr;
        CEditBox* m_pMf2Rom = nullptr;
        CEditBox* m_pCartFile = nullptr;
        CheckItem m_cart{};
        CButton* m_pRomDisableAll = nullptr;
        CButton* m_pRomDisableMost = nullptr;
        CDropDown* m_pDisplayEvery = nullptr;

        CapriceSettings(const CapriceSettings&) = delete;
        CapriceSettings& operator=(const CapriceSettings&) = delete;
    };

    //! View that shows the settings frame in its own SDL window (same mechanism as the developer tools)
    class CapriceSettingsView : public CView
    {
      public:
        CapriceSettingsView(CApplication& application, SDL_Surface* surface, SDL_Renderer* renderer, SDL_Texture* texture, const CRect& WindowRect);
        ~CapriceSettingsView() override = default;

        CapriceSettings* Frame() const { return m_pFrame; }

        void PaintToSurface(SDL_Surface& ScreenSurface, SDL_Surface& FloatingSurface, const CPoint& Offset) const override;
        void Flip() const override;
        void Close() override;

      private:
        CapriceSettings* m_pFrame;
        SDL_Renderer* m_pRenderer;
        SDL_Texture* m_pTexture;
    };
}

#endif  // _WG_CAPRICE32SETTINGS_H_

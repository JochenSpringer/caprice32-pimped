// 'Settings' window for Caprice32: the pages and settings of the WinAPE setup dialog.
// See CapriceSettings.h.

#include <cmath>
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>
#include "CapriceSettings.h"
#include "CapriceSettingsKeys.h"
#include "CapriceRomSlots.h"
#include "log.h"
#include "std_ex.h"
#include "cap32.h"
#include "net4cpc.h"
#include "keyboard.h"
#include "fileutils.h"
#include "printer_pdf.h"
#include "video.h"
#include "wg_messagebox.h"

// CPC emulation properties, defined in cap32.h:
extern t_CPC CPC;

double g_settingsScale = 1.0;

namespace wGui {

namespace {

// WinAPE (Delphi) child coordinates inside a group box are relative to the top of the box, wGui's are
// relative to the area below the caption. This is the height of the caption.
constexpr int GY = 13;

constexpr int PAGE_X = 5;
constexpr int PAGE_Y = 32;
constexpr int PAGE_W = SETTINGS_WIDTH - 10;
constexpr int PAGE_H = 318;
inline int S(int v) { return static_cast<int>(std::lround(v * g_settingsScale)); }

const char* const kPageNames[] = { "General", "Display", "Sound", "Memory", "Input", "Other", "Commands" };

} // namespace

// ============================================================================================
// Helpers to create controls
// ============================================================================================

void CapriceSettings::Gray(CWindow* window, const std::string& what)
{
  window->SetEnabled(false);
  std::string entry = m_sPageName;
  if (!m_sGroupName.empty()) {
    entry += " / " + m_sGroupName;
  }
  m_unavailable.push_back(entry + ": " + what);
}

CapriceSettings::CheckItem CapriceSettings::AddCheck(CWindow* parent, int x, int y, const std::string& text, bool value, bool available)
{
  CheckItem item;
  item.box = new CCheckBox(CRect(CPoint(S(x), S(y)), S(10), S(10)), parent);
  item.label = new CLabel(CPoint(S(x + 16), S(y + 1)), parent, text);
  item.available = available;
  if (value) {
    item.box->SetCheckBoxState(CCheckBox::CHECKED);
  }
  if (available) {
    item.box->SetIsFocusable(true);
  } else {
    item.box->SetEnabled(false);
    item.label->SetEnabled(false);
    m_unavailable.push_back(m_sPageName + (m_sGroupName.empty() ? "" : " / " + m_sGroupName) + ": " + text);
  }
  return item;
}

CapriceSettings::RadioItem CapriceSettings::AddRadio(CWindow* parent, int x, int y, const std::string& text, bool value, bool available)
{
  RadioItem item;
  item.radio = new CRadioButton(CPoint(S(x), S(y)), S(10), parent);
  item.label = new CLabel(CPoint(S(x + 16), S(y + 1)), parent, text);
  item.available = available;
  if (value) {
    item.radio->SetState(CRadioButton::CHECKED);
  }
  if (available) {
    item.radio->SetIsFocusable(true);
  } else {
    item.radio->SetEnabled(false);
    item.label->SetEnabled(false);
    m_unavailable.push_back(m_sPageName + (m_sGroupName.empty() ? "" : " / " + m_sGroupName) + ": " + text);
  }
  return item;
}

CLabel* CapriceSettings::AddLabel(CWindow* parent, int x, int y, const std::string& text, bool available)
{
  CLabel* label = new CLabel(CPoint(S(x), S(y)), parent, text);
  if (!available) {
    label->SetEnabled(false);
  }
  return label;
}

CDropDown* CapriceSettings::AddDropDown(CWindow* parent, int x, int y, int w, const std::vector<std::string>& items, int selected, bool available)
{
  CDropDown* dd = new CDropDown(CRect(CPoint(S(x), S(y)), S(w), S(16)), parent, false, static_cast<unsigned int>(S(15)));
  for (const auto& item : items) {
    dd->AddItem(SListItem(item));
  }
  dd->SetListboxHeight(std::min<int>(static_cast<int>(items.size()), 8));
  if (selected >= 0 && selected < static_cast<int>(items.size())) {
    dd->SelectItem(static_cast<unsigned int>(selected));
  }
  if (available) {
    dd->SetIsFocusable(true);
  } else {
    dd->SetEnabled(false);
  }
  return dd;
}

CScrollBar* CapriceSettings::AddSlider(CWindow* parent, int x, int y, int w, int min, int max, int step, int value, bool available)
{
  CScrollBar* bar = new CScrollBar(CRect(CPoint(S(x), S(y)), S(w), S(12)), parent, CScrollBar::HORIZONTAL);
  bar->SetMinLimit(min);
  bar->SetMaxLimit(max);
  bar->SetStepSize(step);
  bar->SetValue(value, true, false);
  if (available) {
    bar->SetIsFocusable(true);
  } else {
    bar->SetEnabled(false);
  }
  return bar;
}

CEditBox* CapriceSettings::AddEdit(CWindow* parent, int x, int y, int w, const std::string& text, bool available, bool readOnly)
{
  CEditBox* edit = new CEditBox(CRect(CPoint(S(x), S(y)), S(w), S(16)), parent);
  edit->SetWindowText(text);
  edit->SetReadOnly(readOnly);
  if (available) {
    edit->SetIsFocusable(true);
  } else {
    edit->SetEnabled(false);
  }
  return edit;
}

CButton* CapriceSettings::AddButton(CWindow* parent, int x, int y, int w, int h, const std::string& text, bool available)
{
  CButton* button = new CButton(CRect(CPoint(S(x), S(y)), S(w), S(h)), parent, text);
  if (available) {
    button->SetIsFocusable(true);
  } else {
    button->SetEnabled(false);
  }
  return button;
}

CButton* CapriceSettings::AddBrowse(CWindow* parent, int x, int y, CEditBox* edit, const std::string& kind, const std::string& title,
                                    const std::string& filterName, const std::string& patterns, FileDialogMode mode, const std::string& defaultDir)
{
  CButton* button = AddButton(parent, x, y, 17, 16, "...");
  m_browse.push_back({ button, edit, kind, title, filterName, patterns, mode, defaultDir });
  return button;
}

bool CapriceSettings::HandleBrowse(const CMessageClient* source)
{
  for (auto& b : m_browse) {
    if (source != b.button) continue;
    bool available = true;
    std::string start = b.defaultDir;
    std::string current = b.edit->GetWindowText();
    if (b.mode == FileDialogMode::FOLDER && !current.empty()) start = current;
    std::string result = filedialog_pick(b.kind, b.title, b.filterName, b.patterns, available, start, b.mode);
    if (!available) {
      CMessageBox* box = new CMessageBox(CRect(CPoint(S(SETTINGS_WIDTH / 2 - 160), S(150)), S(320), S(70)), this, nullptr, "File dialog",
                                         "No file dialog found (install zenity). Type the path instead.", CMessageBox::BUTTON_OK);
      box->SetModal(true);
    } else if (!result.empty()) {
      b.edit->SetWindowText(result);
      SyncModelRoms(b.edit);
    }
    return true;
  }
  return false;
}

CGroupBox* CapriceSettings::AddGroup(CWindow* parent, int x, int y, int w, int h, const std::string& caption)
{
  m_sGroupName = caption;
  return new CGroupBox(CRect(CPoint(S(x), S(y)), S(w), S(h)), parent, caption);
}

// ============================================================================================
// The window
// ============================================================================================

CapriceSettings::CapriceSettings(const CRect& WindowRect, CWindow* pParent, CFontEngine* pFontEngine) :
  CFrame(WindowRect, pParent, pFontEngine, "Caprice32 - Settings", false)
{
  SetModal(true);
  SetTitleBarHeight(0); // the operating system draws the title
  Application().MessageServer()->RegisterMessageClient(this, CMessage::CTRL_VALUECHANGE);
  Application().MessageServer()->RegisterMessageClient(this, CMessage::CTRL_VALUECHANGING);
  Application().MessageServer()->RegisterMessageClient(this, CMessage::KEYBOARD_KEYDOWN);

  // Pages
  m_pNavigationBar = new CNavigationBar(this, CPoint(S(PAGE_X), S(6)), 7, S(89), S(22));
  for (const char* name : kPageNames) {
    m_pNavigationBar->AddItem(SNavBarItem(name));
  }
  m_pNavigationBar->SetIsFocusable(true);
  for (size_t i = 0; i < 7; ++i) {
    m_pages.push_back(new CGroupBox(CRect(CPoint(S(PAGE_X), S(PAGE_Y)), S(PAGE_W), S(PAGE_H)), this, ""));
  }
  m_sGroupName = "";
  m_sPageName = kPageNames[0]; BuildGeneral(m_pages[0]);
  m_sGroupName = ""; m_sPageName = kPageNames[1]; BuildDisplay(m_pages[1]);
  m_sGroupName = ""; m_sPageName = kPageNames[2]; BuildSound(m_pages[2]);
  m_sGroupName = ""; m_sPageName = kPageNames[3]; BuildMemory(m_pages[3]);
  m_sGroupName = ""; m_sPageName = kPageNames[4]; BuildInput(m_pages[4]);
  m_sGroupName = ""; m_sPageName = kPageNames[5]; BuildOther(m_pages[5]);
  m_sGroupName = ""; m_sPageName = kPageNames[6]; BuildCommands(m_pages[6]);
  // The M4 board owns ROM slot 6 while it is enabled
  if (Checked(m_m4)) m_pRomButtons[6]->SetWindowText(m_pM4Rom->GetWindowText());
  m_prevM4 = Checked(m_m4);
  m_prevRom6 = m_pRomButtons[6]->GetWindowText();
  m_prevM4Rom = m_pM4Rom->GetWindowText();
  SelectPage(0);

  const int by = PAGE_Y + PAGE_H + 8;
  m_pButtonHelp   = AddButton(this, PAGE_X, by, 60, 16, "Help");
  m_pButtonSaveAs = AddButton(this, PAGE_X + 70, by, 100, 16, "Save as...");
  m_pButtonLoad   = AddButton(this, PAGE_X + 180, by, 100, 16, "Load...");
  m_pButtonSave   = AddButton(this, SETTINGS_WIDTH - 5 - 3 * 70 - 10, by, 60, 16, "Save");
  m_pButtonCancel = AddButton(this, SETTINGS_WIDTH - 5 - 2 * 70 - 5, by, 60, 16, "Cancel");
  m_pButtonOk     = AddButton(this, SETTINGS_WIDTH - 5 - 70, by, 60, 16, "OK");
}

CapriceSettings::~CapriceSettings() = default;

void CapriceSettings::CloseFrame()
{
  Application().MessageServer()->QueueMessage(new CMessage(CMessage::APP_EXIT, nullptr, this));
}

void CapriceSettings::SelectPage(unsigned int index)
{
  for (size_t i = 0; i < m_pages.size(); ++i) {
    m_pages[i]->SetVisible(i == index);
  }
  m_iPage = index;
  if (m_pNavigationBar && m_pNavigationBar->getSelectedIndex() != index) {
    m_pNavigationBar->SelectItem(index);
  }
  if (m_pPanelPdf) {
    ShowPrinterPanel(); // showing a page makes all of its children visible again
  }
}

// ============================================================================================
// Page 7: Commands (load/save, reset, quit and everything that was only reachable by function keys)
// ============================================================================================

static std::string SettingsFolder()
{
  std::filesystem::path dir = std::filesystem::path(getConfigurationFilename(true)).parent_path() / "Settings";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  return dir.string();
}

void CapriceSettings::SaveSettingsAs()
{
  bool available = true;
  std::string file = filedialog_pick("settings", "Save settings as", "Caprice32 settings", "*.cfg", available, SettingsFolder(), FileDialogMode::SAVE);
  if (!available) {
    CMessageBox* box = new CMessageBox(CRect(CPoint(S(SETTINGS_WIDTH / 2 - 160), S(150)), S(320), S(70)), this, nullptr, "File dialog",
                                       "No file dialog found (install zenity).", CMessageBox::BUTTON_OK);
    box->SetModal(true);
    return;
  }
  if (file.empty()) return;
  if (std::filesystem::path(file).extension().empty()) file += ".cfg";
  t_CPC current = CPC;
  ApplyToCPC();
  const bool ok = saveConfiguration(CPC, file);
  CPC = current;   // saving does not change what is in use; OK/Save of this window does
  CMessageBox* box = new CMessageBox(CRect(CPoint(S(SETTINGS_WIDTH / 2 - 160), S(150)), S(320), S(70)), this, nullptr, "Settings",
                                     ok ? "Saved: " + std::filesystem::path(file).filename().string() : "Could not save the file.", CMessageBox::BUTTON_OK);
  box->SetModal(true);
}

void CapriceSettings::LoadSettingsFile()
{
  bool available = true;
  std::string file = filedialog_pick("settings", "Load settings", "Caprice32 settings", "*.cfg", available, SettingsFolder(), FileDialogMode::OPEN);
  if (!available || file.empty()) return;
  g_settingsToLoad = file;
  m_bAccepted = true;
  CloseFrame();
}

// Name of the image in a drive, shortened to fit the label
static std::string DriveInfo(const t_slot& slot, size_t maxLen = 28)
{
  if (slot.file.empty()) return "(empty)";
  std::string name = std::filesystem::path(slot.file).filename().string();
  if (name.size() > maxLen) name = name.substr(0, maxLen / 2) + "..." + name.substr(name.size() - (maxLen / 2 - 3));
  return name;
}

void CapriceSettings::AddCommand(CWindow* parent, int x, int y, const std::string& text, const std::string& key, bool emuKey, int value, int width)
{
  CButton* button = AddButton(parent, x, y, width, 16, text);
  m_commands.push_back({ button, emuKey, value });
  if (!key.empty()) {
    AddLabel(parent, x + 124, y + 3, key);
  }
}

void CapriceSettings::BuildCommands(CGroupBox* page)
{
  const int W = 200, H = 286;
  const int dy = 20;
  // ---- Files ----
  CGroupBox* files = AddGroup(page, 4, 2, W, H, "Disks and snapshots");
  int y = 2;
  AddLabel(files, 8, y, "A: " + DriveInfo(CPC.driveA)); y += 15;
  AddLabel(files, 8, y, "B: " + DriveInfo(CPC.driveB)); y += 17;
  AddCommand(files, 8, y, "Next disk in zip", "S+F5", true, CAP32_NEXTDISKA); y += dy - 2;
  AddCommand(files, 8, y, "Edit disc A...", "", false, GCMD_EDIT_A, 92);
  AddCommand(files, 104, y, "Edit disc B...", "", false, GCMD_EDIT_B, 92); y += dy - 2;
  AddCommand(files, 8, y, "Eject A", "", false, GCMD_EJECT_A, 92);
  AddCommand(files, 104, y, "Eject B", "", false, GCMD_EJECT_B, 92); y += dy - 2;
  AddCommand(files, 8, y, "New disc A", "", false, GCMD_NEW_A, 92);
  AddCommand(files, 104, y, "New disc B", "", false, GCMD_NEW_B, 92); y += dy - 2;
  AddCommand(files, 8, y, "Format A", "", false, GCMD_FORMAT_A, 92);
  AddCommand(files, 104, y, "Format B", "", false, GCMD_FORMAT_B, 92); y += dy - 2;
  AddCommand(files, 8, y, "Flip A", "", false, GCMD_FLIP_A, 92);
  AddCommand(files, 104, y, "Flip B", "", false, GCMD_FLIP_B, 92); y += dy - 2;
  AddCommand(files, 8, y, "Swap A: and B:", "", false, GCMD_SWAP_AB, 188); y += dy;
  y += 2;
  AddCommand(files, 8, y, "Load snapshot...", "", false, GCMD_LOAD_SNAP); y += dy;
  AddCommand(files, 8, y, "Save snapshot...", "", false, GCMD_SAVE_SNAP); y += dy;
  AddCommand(files, 8, y, "Quick snapshot", "S+F3", true, CAP32_SNAPSHOT); y += dy;
  AddCommand(files, 8, y, "Restore snapshot", "S+F4", true, CAP32_LD_SNAP);

  // ---- Emulator ----
  CGroupBox* emu = AddGroup(page, 4 + W + 6, 2, W, H, "Emulator");
  y = 2;
  AddCommand(emu, 8, y, "Reset", "F5", true, CAP32_RESET); y += dy;
  AddCommand(emu, 8, y, "Insert cartridge...", "", false, GCMD_LOAD_CART); y += dy;
  AddCommand(emu, 8, y, "Multiface 2 stop", "F6", true, CAP32_MF2STOP); y += dy;
  y += 6;
  AddCommand(emu, 8, y, "Full screen", "F2", true, CAP32_FULLSCRN); y += dy;
  AddCommand(emu, 8, y, "Screenshot", "F3", true, CAP32_SCRNSHOT); y += dy;
  AddCommand(emu, 8, y, "Paste clipboard", "F11", true, CAP32_PASTE); y += dy;
  AddCommand(emu, 8, y, "Virtual keyboard", "S+F1", true, CAP32_VKBD); y += dy;
  y += 6;
  AddCommand(emu, 8, y, "Memory tool", "", false, GCMD_MEMTOOL); y += dy;
  AddCommand(emu, 8, y, "Developer tools", "S+F2", true, CAP32_DEVTOOLS); y += dy;
  AddCommand(emu, 8, y, "About", "", false, GCMD_ABOUT);

  // ---- Switches ----
  CGroupBox* sw = AddGroup(page, 4 + 2 * (W + 6), 2, W - 2, H, "Switches and exit");
  y = 2;
  AddCommand(sw, 8, y, "Joystick mode", "F7", true, CAP32_JOY); y += dy;
  AddCommand(sw, 8, y, "Phazer mode", "S+F7", true, CAP32_PHAZER); y += dy;
  AddCommand(sw, 8, y, "Show speed (FPS)", "F8", true, CAP32_FPS); y += dy;
  AddCommand(sw, 8, y, "Limit speed", "F9", true, CAP32_SPEED); y += dy;
  AddCommand(sw, 8, y, "Debug messages", "F12", true, CAP32_DEBUG); y += dy;
  y += 6;
  AddLabel(sw, 8, y, "Each command closes this"); y += 12;
  AddLabel(sw, 8, y, "window (settings are kept)"); y += 12;
  AddLabel(sw, 8, y, "and then runs."); y += 12;
  AddLabel(sw, 8, y, "S+ = Shift +"); y += dy + 6;
  AddCommand(sw, 8, y, "Quit", "F10", false, GCMD_QUIT);
}

// ============================================================================================
// Page 1: General
// ============================================================================================

void CapriceSettings::BuildGeneral(CGroupBox* page)
{
  // ---- Version information (left) ----
  CGroupBox* version = AddGroup(page, 8, 2, 349, 290, "Version Information");
  AddLabel(version, 8, 4, std::string("Caprice32 ") + VERSION_STRING + " with WinAPE extensions");
  AddLabel(version, 8, 28, "F1 opens this window.");
  AddLabel(version, 8, 42, "Page Commands: load/save, reset, quit");
  AddLabel(version, 8, 56, "and all function-key actions.");
  AddLabel(version, 8, 88, "OK        use the new settings for this session");
  AddLabel(version, 8, 102, "Save      use them and write them to cap32.cfg");
  AddLabel(version, 8, 116, "Cancel    discard the changes");
  AddLabel(version, 8, 152, "Files (ROM, cartridge, disk, M4 ...) are chosen in the");
  AddLabel(version, 8, 166, "file dialog of your PC; the last folders are remembered.");
  AddLabel(version, 8, 202, "PDF printer emulation: engine \"pe\" (as in WinApe and Hatari).");

  // ---- Options (right, top) ----
  m_sGroupName = "Options";
  CGroupBox* options = AddGroup(page, 364, 2, 237, 70, "Options");
  AddLabel(options, 8, 4, "CPC model:");
  m_pModel = AddDropDown(options, 70, 2, 159, { "CPC 464", "CPC 664", "CPC 6128", "CPC 6128+", "Customized" }, static_cast<int>(CPC.model));
  m_baseModel = static_cast<int>(CPC.model);
  m_bInitialPlus = (CPC.model == 3);
  m_plus = AddCheck(options, 12, 28, "Enable Plus Features", m_bInitialPlus);

  // ---- Timing (right, bottom) ----
  m_sGroupName = "Timing";
  CGroupBox* timing = AddGroup(page, 364, 80, 237, 106, "Timing");
  m_pSpeed = AddSlider(timing, 8, 2, 180, MIN_SPEED_SETTING, MAX_SPEED_SETTING, 1, static_cast<int>(CPC.speed));
  m_pSpeedValue = AddLabel(timing, 196, 2, stdex::itoa(CPC.speed * 25) + "%");
  AddLabel(timing, 12, 24, "Display every");
  m_pDisplayEvery = AddDropDown(timing, 100, 21, 44, { "1", "2", "3", "4", "5", "6", "7", "8", "9" }, std::max(1, std::min(9, static_cast<int>(CPC.display_every))) - 1);
  AddLabel(timing, 150, 24, "frame(s)");
  m_turbo = AddCheck(timing, 12, 46, "Turbo Mode (no speed limit)", CPC.limit_speed == 0);
  m_autoPause = AddCheck(timing, 12, 64, "Pause when window unfocused", CPC.auto_pause == 1);
  m_sGroupName = "";
}

// ============================================================================================
// Page 2: Display
// ============================================================================================

void CapriceSettings::BuildDisplay(CGroupBox* page)
{
  // Monitor type (bare radio buttons on the page, as in WinAPE)
  m_colour = AddRadio(page, 14, 6, "Colour", CPC.scr_tube == 0);
  m_green = AddRadio(page, 14, 6, "Green", CPC.scr_tube == 1);
  m_grey = AddRadio(page, 14, 6, "Greyscale", CPC.scr_tube == 2);
  m_colour.radio->MoveWindow(CPoint(S(0), S(0)));
  m_colour.label->MoveWindow(CPoint(S(16), S(1)));
  m_green.radio->MoveWindow(CPoint(S(90), S(0)));
  m_green.label->MoveWindow(CPoint(S(106), S(1)));
  m_grey.radio->MoveWindow(CPoint(S(180), S(0)));
  m_grey.label->MoveWindow(CPoint(S(196), S(1)));

  // ---- Caprice32 video ----
  m_sGroupName = "Video";
  CGroupBox* video = AddGroup(page, 8, 30, 296, 176, "Video");
  AddLabel(video, 8, 6, "Video plugin");
  m_pPlugin = new CDropDown(CRect(CPoint(S(90), S(4)), S(196), S(16)), video, false, static_cast<unsigned int>(S(15)));
  unsigned int index = 0;
  int selected = 0;
  for (const auto& plugin : video_plugin_list) {
    if (!plugin.hidden) {
      m_pPlugin->AddItem(SListItem(plugin.name));
      m_pluginIndex.push_back(index);
      if (index == CPC.scr_style) {
        selected = static_cast<int>(m_pluginIndex.size()) - 1;
      }
    }
    ++index;
  }
  m_pPlugin->SetListboxHeight(std::min<int>(static_cast<int>(m_pluginIndex.size()), 8));
  m_pPlugin->SelectItem(static_cast<unsigned int>(selected));
  m_pPlugin->SetIsFocusable(true);
  AddLabel(video, 8, 30, "Scale");
  std::vector<std::string> scales;
  for (int s = 1; s <= 8; ++s) {
    scales.push_back(std::to_string(s) + "x");
  }
  m_pScale = AddDropDown(video, 90, 28, 60, scales, static_cast<int>(CPC.scr_scale) - 1);
  m_aspect = AddCheck(video, 8, 56, "Preserve aspect ratio", CPC.scr_preserve_aspect_ratio == 1);

  // ---- Screen ----
  m_sGroupName = "Screen";
  CGroupBox* screen = AddGroup(page, 316, 30, 288, 104, "Screen");
  m_fullscreen = AddCheck(screen, 10, 6, "Full screen", CPC.scr_window == 0);
  m_led = AddCheck(screen, 10, 26, "On-screen drive LED", CPC.scr_led == 1);
  m_fps = AddCheck(screen, 10, 46, "Show emulation speed", CPC.scr_fps == 1);
  AddLabel(screen, 10, 68, "Refresh rate (LK4):");
  m_hz50 = AddRadio(screen, 130, 66, "50 Hz", (CPC.jumpers & 0x10) != 0);
  m_hz60 = AddRadio(screen, 200, 66, "60 Hz", (CPC.jumpers & 0x10) == 0);

  // ---- Brightness ----
  m_sGroupName = "Brightness";
  CGroupBox* bright = AddGroup(page, 316, 142, 288, 46, "Brightness");
  m_pBrightness = AddSlider(bright, 10, 2, 220, 5, 15, 1, static_cast<int>(CPC.scr_intensity));
  char text[8];
  snprintf(text, sizeof(text), "%2.1f", CPC.scr_intensity / 10.0);
  m_pBrightnessValue = AddLabel(bright, 244, 2, text);
  m_sGroupName = "";
}

// ============================================================================================
// Page 3: Sound
// ============================================================================================

void CapriceSettings::BuildSound(CGroupBox* page)
{
  m_sGroupName = "Sound Output";
  CGroupBox* output = AddGroup(page, 56, 4, 397, 37, "Sound Output");
  m_soundNone = AddRadio(output, 12, 1, "None", CPC.snd_enabled == 0);
  m_soundSdl = AddRadio(output, 114, 1, "SDL audio", CPC.snd_enabled == 1);

  m_sGroupName = "Sample Rate";
  CGroupBox* rate = AddGroup(page, 56, 44, 123, 57, "Sample Rate");
  m_pRate = AddDropDown(rate, 12, 8, 98, { "11025 Hz", "22050 Hz", "44100 Hz", "48000 Hz", "96000 Hz" }, static_cast<int>(CPC.snd_playback_rate));

  m_sGroupName = "Bits Per Sample";
  CGroupBox* bits = AddGroup(page, 193, 44, 123, 57, "Bits Per Sample");
  m_bits8 = AddRadio(bits, 12, 17 - GY, "8 bit", CPC.snd_bits == 0);
  m_bits16 = AddRadio(bits, 12, 35 - GY, "16 bit", CPC.snd_bits == 1);

  m_sGroupName = "Sample Channels";
  CGroupBox* channels = AddGroup(page, 330, 44, 123, 57, "Sample Channels");
  m_mono = AddRadio(channels, 12, 17 - GY, "Mono", CPC.snd_stereo == 0);
  m_stereo = AddRadio(channels, 12, 35 - GY, "Stereo", CPC.snd_stereo == 1);

  m_sGroupName = "Volume";
  CGroupBox* volume = AddGroup(page, 464, 4, 150, 57, "Volume");
  m_pVolume = AddSlider(volume, 8, 4, 100, 0, 100, 5, static_cast<int>(CPC.snd_volume));
  m_pVolumeValue = AddLabel(volume, 114, 4, stdex::itoa(CPC.snd_volume) + "%");

  m_sGroupName = "Other Sounds";
  CGroupBox* other = AddGroup(page, 56, 104, 397, 41, "Other Sounds");
  m_sndDrive = AddCheck(other, 8, 14 - GY + 1, "Disc drive sounds", CPC.drive_sound == 1);
  m_sndTape = AddCheck(other, 140, 14 - GY + 1, "Tape loading sounds", CPC.tape_sound == 1);
  m_sndPrinter = AddCheck(other, 290, 14 - GY + 1, "Printer sound", CPC.printer_sound == 1);
  m_sGroupName = "";
}

// ============================================================================================
// Page 4: Memory
// ============================================================================================

void CapriceSettings::BuildMemory(CGroupBox* page)
{
  m_sGroupName = "RAM";
  CGroupBox* ram = AddGroup(page, 2, 8, 181, 152, "RAM");
  m_ram64 = AddRadio(ram, 10, 12 - GY + 2, "64K", CPC.ram_size == 64);
  m_ram128 = AddRadio(ram, 10, 29 - GY + 2, "128K", CPC.ram_size == 128);
  m_ram320 = AddRadio(ram, 10, 46 - GY + 2, "64K + 256K RAM Expansion", CPC.ram_size == 320);
  m_ram576 = AddRadio(ram, 10, 63 - GY + 2, "576K (Caprice32 maximum)", CPC.ram_size == 576);
  AddLabel(ram, 11, 90 - GY + 2, "Total:");
  m_pRamTotal = AddLabel(ram, 46, 90 - GY + 2, stdex::itoa(CPC.ram_size) + "K");

  m_sGroupName = "ROMs";
  CGroupBox* roms = AddGroup(page, 188, 8, 415, 184, "ROM slots (0 = firmware, 1 = BASIC, 2-15 expansion)");
  for (unsigned int i = 0; i < 16; ++i) {
    const int col = (i < 8) ? 0 : 1;
    const int x = 8 + col * 202;
    const int y = 2 + 19 * static_cast<int>(i % 8);
    AddLabel(roms, x, y + 2, stdex::itoa(static_cast<int>(i)));
    CEditBox* edit = AddEdit(roms, x + 18, y, 135, CPC.rom_file[i]);
    m_pRomButtons.push_back(edit);
    AddBrowse(roms, x + 154, y, edit, "rom", "Select ROM for slot " + stdex::itoa(static_cast<int>(i)), "ROM files", "*.rom;*.ROM;*.bin;*.BIN", FileDialogMode::OPEN, CPC.rom_path);
    m_pRomClear.push_back(AddButton(roms, x + 172, y, 14, 16, "x"));
  }
  m_pRomDisableAll = AddButton(roms, 8, 156, 150, 16, "Disable expansion ROMs");
  m_pRomDisableMost = AddButton(roms, 166, 156, 220, 16, "Disable all but slot 7");

  m_sGroupName = "Cartridge";
  CGroupBox* cart = AddGroup(page, 2, 164, 181, 66, "Cartridge");
  m_cart = AddCheck(cart, 11, 16 - GY + 1, "Insert cartridge", false);
  AddLabel(cart, 12, 36 - GY + 2, "File:");
  m_pCartFile = AddEdit(cart, 36, 36 - GY - 1, 123, "");
  AddBrowse(cart, 161 - 2, 36 - GY - 1, m_pCartFile, "cart", "Select cartridge", "Cartridge", "*.cpr;*.CPR", FileDialogMode::OPEN, CPC.cart_path);

  // Slots 0 and 1 hold firmware and BASIC; they follow the CPC model until a file of your own is chosen
  m_pSysLower = m_pRomButtons[0];
  m_pSysBasic = m_pRomButtons[1];
  m_pSysLower->SetWindowText(CPC.rom_lower.empty() ? SystemRomDefault(static_cast<int>(CPC.model), 0) : CPC.rom_lower);
  m_pSysBasic->SetWindowText(CPC.rom_basic.empty() ? SystemRomDefault(static_cast<int>(CPC.model), 1) : CPC.rom_basic);
  if (CPC.model == 3) { m_pSysLower->SetReadOnly(true); m_pSysBasic->SetReadOnly(true); }

  // ---- Disks and tape: what is inserted, and the commands to change it ----
  m_sGroupName = "Disks and tape";
  CGroupBox* media = AddGroup(page, 2, 232, 601, 72, "Disks and tape");
  AddLabel(media, 8, 4, "Drive A:");
  AddEdit(media, 62, 2, 330, DriveInfo(CPC.driveA, 48), true, true);
  AddCommand(media, 400, 2, "Load...", "", false, GCMD_LOAD_A, 94);
  AddCommand(media, 500, 2, "Save...", "", false, GCMD_SAVE_A, 94);
  AddLabel(media, 8, 23, "Drive B:");
  AddEdit(media, 62, 21, 330, DriveInfo(CPC.driveB, 48), true, true);
  AddCommand(media, 400, 21, "Load...", "", false, GCMD_LOAD_B, 94);
  AddCommand(media, 500, 21, "Save...", "", false, GCMD_SAVE_B, 94);
  AddLabel(media, 8, 42, "Tape:");
  AddEdit(media, 62, 40, 330, DriveInfo(CPC.tape, 48), true, true);
  AddCommand(media, 400, 40, "Insert...", "", false, GCMD_LOAD_TAPE, 94);
  AddCommand(media, 500, 40, "Play (F4)", "", true, CAP32_TAPEPLAY, 94);
  if (!CPC.rom_lower.empty() || !CPC.rom_basic.empty()) m_pModel->SelectItem(4);
  m_sGroupName = "";
}

void CapriceSettings::UpdateRamTotal()
{
  int kb = static_cast<int>(CPC.ram_size);
  if (Checked(m_ram64)) {
    kb = 64;
  } else if (Checked(m_ram128)) {
    kb = 128;
  } else if (Checked(m_ram320)) {
    kb = 320;
  } else if (Checked(m_ram576)) {
    kb = 576;
  }
  m_pRamTotal->SetWindowText(stdex::itoa(kb) + "K");
}

std::string CapriceSettings::SystemRomDefault(int model, int part)
{
  return system_rom_default(model, part);
}

// Files in the ROM folder are stored by name, all others with their full path
std::string CapriceSettings::NormalizeRomName(const std::string& file)
{
  if (file.empty()) return file;
  std::error_code ec;
  std::filesystem::path p(file);
  if (p.has_parent_path() && std::filesystem::equivalent(p.parent_path(), std::filesystem::path(CPC.rom_path), ec) && !ec) {
    return p.filename().string();
  }
  return file;
}

void CapriceSettings::SetSystemRomDefaults(int model)
{
  m_pSysLower->SetWindowText(SystemRomDefault(model, 0));
  m_pSysBasic->SetWindowText(SystemRomDefault(model, 1));
  m_pSysLower->SetReadOnly(model == 3);
  m_pSysBasic->SetReadOnly(model == 3);
}

// The model sets the system ROMs; own ROM files set the model entry to "Customized"
void CapriceSettings::SyncModelRoms(const CMessageClient* source)
{
  if (m_bSync || !m_pModel || !m_pSysLower) return;
  m_bSync = true;
  if (source == m_pModel) {
    const int idx = m_pModel->GetSelectedIndex();
    if (idx >= 0 && idx < 4) {
      m_baseModel = idx;
      SetSystemRomDefaults(idx);
    }
  } else if (source == m_pSysLower || source == m_pSysBasic) {
    const bool custom = m_baseModel != 3 && (m_pSysLower->GetWindowText() != SystemRomDefault(m_baseModel, 0) || m_pSysBasic->GetWindowText() != SystemRomDefault(m_baseModel, 1));
    m_pModel->SelectItem(custom ? 4 : static_cast<unsigned int>(m_baseModel));
  }
  m_bSync = false;
}

// ============================================================================================
// Page 5: Input
// ============================================================================================

void CapriceSettings::BuildInput(CGroupBox* page)
{
  // ---- Keyboard ----
  m_sGroupName = "Keyboard";
  CGroupBox* kbd = AddGroup(page, 8, 8, 596, 70, "Keyboard");
  AddLabel(kbd, 10, 6, "CPC language");
  m_pCpcLanguage = AddDropDown(kbd, 100, 4, 140, { "English CPC", "French CPC", "Spanish CPC" }, static_cast<int>(CPC.keyboard));
  AddLabel(kbd, 270, 6, "PC keyboard layout");
  m_mapFiles = listDirectoryExt(CPC.resources_path, "map");
  int current = 0;
  for (size_t i = 0; i < m_mapFiles.size(); ++i) {
    if (m_mapFiles[i] == CPC.kbd_layout) {
      current = static_cast<int>(i);
    }
  }
  m_pPcLayout = AddDropDown(kbd, 390, 4, 190, m_mapFiles.empty() ? std::vector<std::string>{ "" } : m_mapFiles, current);

  // ---- Character mode ----
  m_sGroupName = "Character mode";
  CGroupBox* chars = AddGroup(page, 8, 88, 596, 90, "Character mode");
  m_charMode = AddCheck(chars, 10, 6, "Character mode (PC keyboard types the characters)", CPC.char_mode == 1);
  m_umlauts = AddCheck(chars, 10, 26, "Umlauts and sharp s on the keys [ \\ ] { | } ~", CPC.char_umlauts == 1);
  AddLabel(chars, 10, 48, "The CPC key tables are read from the running machine, so KEY DEF and");
  AddLabel(chars, 10, 62, "the keyboard language of the ROM are respected.");

  // ---- Joystick ----
  m_sGroupName = "Joystick";
  CGroupBox* joy = AddGroup(page, 8, 188, 596, 60, "Joystick");
  m_joystick = AddCheck(joy, 10, 6, "Enable Joystick", CPC.joysticks == 1);
  AddLabel(joy, 270, 6, "Joystick emulation");
  m_pJoystickEmulation = AddDropDown(joy, 390, 4, 190, { "None", "Keyboard", "Mouse" }, static_cast<int>(CPC.joystick_emulation));
  m_sGroupName = "";
}

// ============================================================================================
// Page 6: Other
// ============================================================================================

void CapriceSettings::BuildOther(CGroupBox* page)
{
  // ---- Printer ----
  m_sGroupName = "Printer";
  CGroupBox* printer = AddGroup(page, 8, 8, 300, 96, "Printer");
  const bool pdf = CPC.printer == 1 && CPC.printer_pdf == 1;
  const bool file = CPC.printer == 1 && CPC.printer_pdf == 0;
  const bool digi = CPC.printer == 0 && CPC.snd_pp_device == 1;
  m_prnOff = AddRadio(printer, 11, 13 - GY + 1, "Disabled", !pdf && !file && !digi);
  m_prnDigiblaster = AddRadio(printer, 103, 13 - GY + 1, "Digiblaster", digi);
  m_prnPdf = AddRadio(printer, 195, 13 - GY + 1, "PDF", pdf);
  m_prnFile = AddRadio(printer, 11, 31 - GY + 1, "File", file);
  m_prn8bit = AddCheck(printer, 200, 32 - GY + 1, "8-bit (HW mod)", CPC.printer_8bit == 1);

  // panels (one is visible, depending on the selected radio button)
  m_pPanelPdf = new CWindow(CRect(CPoint(S(2), S(36)), S(292), S(22)), printer);
  m_pPdfModel = AddDropDown(m_pPanelPdf, 4, 2, 172, {}, -1);
  for (int i = 0; i < pdfprinter_model_count(); ++i) {
    m_pPdfModel->AddItem(SListItem(pdfprinter_model_name(i)));
    if (CPC.printer_pdf_model == pdfprinter_model_id(i)) {
      m_pPdfModel->SelectItem(static_cast<unsigned int>(i));
    }
  }
  m_pPdfModel->SetListboxHeight(std::min(8, pdfprinter_model_count()));
  if (m_pPdfModel->GetSelectedIndex() < 0) {
    m_pPdfModel->SelectItem(0);
  }
  m_pPdfPaper = AddDropDown(m_pPanelPdf, 180, 2, 108, {}, -1);
  for (int i = 0; i < pdfprinter_paper_count(); ++i) {
    m_pPdfPaper->AddItem(SListItem(pdfprinter_paper_name(i)));
    if (CPC.printer_pdf_paper == pdfprinter_paper_id(i)) {
      m_pPdfPaper->SelectItem(static_cast<unsigned int>(i));
    }
  }
  m_pPdfPaper->SetListboxHeight(pdfprinter_paper_count());
  if (m_pPdfPaper->GetSelectedIndex() < 0) {
    m_pPdfPaper->SelectItem(0);
  }

  m_pPanelFile = new CWindow(CRect(CPoint(S(2), S(36)), S(292), S(22)), printer);
  m_pPrinterFile = AddEdit(m_pPanelFile, 4, 2, 264, CPC.printer_file);
  AddBrowse(m_pPanelFile, 272, 2, m_pPrinterFile, "printout", "Printer output file", "Printer output", "*.*", FileDialogMode::SAVE);

  ShowPrinterPanel();

  // ---- Other Devices ----
  m_sGroupName = "Other Devices";
  CGroupBox* devices = AddGroup(page, 316, 70, 288, 36, "Other Devices");
  m_net4cpc = AddCheck(devices, 9, 4, "Net4CPC ethernet emulation", CPC.net4cpc == 1);

  // ---- M4 Board ----
  m_sGroupName = "M4 Board";
  CGroupBox* m4 = AddGroup(page, 8, 112, 300, 72, "M4 Board");
  m_m4 = AddCheck(m4, 11, 2, "Enable M4 Board (ROM in slot 6)", CPC.m4 == 1);
  AddLabel(m4, 6, 22, "ROM:");
  m_pM4Rom = AddEdit(m4, 40, 19, 230, CPC.m4_rom);
  AddBrowse(m4, 273, 19, m_pM4Rom, "rom", "Select M4 ROM", "ROM files", "*.rom;*.ROM;*.bin;*.BIN", FileDialogMode::OPEN, CPC.rom_path);
  AddLabel(m4, 6, 42, "SD:");
  m_pM4Root = AddEdit(m4, 40, 39, 230, CPC.m4_root);
  AddBrowse(m4, 273, 39, m_pM4Root, "m4sd", "Select the M4 SD card folder", "Folder", "*", FileDialogMode::FOLDER);

  // ---- Multiface Two ----
  m_sGroupName = "Multiface Two";
  CGroupBox* mf2 = AddGroup(page, 316, 8, 288, 55, "Multiface Two");
  m_multiface = AddCheck(mf2, 11, 14 - GY + 1, "Enable Multiface Two", CPC.mf2 == 1);
  AddLabel(mf2, 6, 36 - GY + 2, "ROM:");
  m_pMf2Rom = AddEdit(mf2, 36, 33 - GY + 1, 225, CPC.rom_mf2);
  AddBrowse(mf2, 263, 33 - GY + 1, m_pMf2Rom, "rom", "Select Multiface 2 ROM", "ROM files", "*.rom;*.ROM;*.bin;*.BIN", FileDialogMode::OPEN, CPC.rom_path);
  m_sGroupName = "";
}

void CapriceSettings::ShowPrinterPanel()
{
  m_pPanelPdf->SetVisible(Checked(m_prnPdf));
  m_pPanelFile->SetVisible(Checked(m_prnFile));
}

// ============================================================================================
// Value labels, OK / Save
// ============================================================================================

void CapriceSettings::UpdateValueLabels()
{
  m_pSpeedValue->SetWindowText(stdex::itoa(m_pSpeed->GetValue() * 25) + "%");
  m_pVolumeValue->SetWindowText(stdex::itoa(m_pVolume->GetValue()) + "%");
  char text[8];
  snprintf(text, sizeof(text), "%2.1f", m_pBrightness->GetValue() / 10.0);
  m_pBrightnessValue->SetWindowText(text);
}

void CapriceSettings::ApplyToCPC()
{
  // ---- General ----
  CPC.speed = static_cast<unsigned int>(m_pSpeed->GetValue());
  CPC.limit_speed = Checked(m_turbo) ? 0 : 1;
  CPC.display_every = static_cast<unsigned int>(m_pDisplayEvery->GetSelectedIndex() + 1);
  CPC.auto_pause = Checked(m_autoPause) ? 1 : 0;
  int model = m_pModel->GetSelectedIndex();
  if (model == 4) model = m_baseModel;   // "Customized": the hardware stays that of the base model
  if (Checked(m_plus) != m_bInitialPlus) {
    // the Plus checkbox was changed: it decides between CPC 6128+ and 6128
    model = Checked(m_plus) ? 3 : (model == 3 ? 2 : model);
  }
  CPC.model = static_cast<unsigned int>(model);

  // ---- Memory ----
  if (Checked(m_ram64)) {
    CPC.ram_size = 64;
  } else if (Checked(m_ram128)) {
    CPC.ram_size = 128;
  } else if (Checked(m_ram320)) {
    CPC.ram_size = 320;
  } else if (Checked(m_ram576)) {
    CPC.ram_size = 576;
  }
  if (CPC.model >= 2 && CPC.ram_size < 128) {
    CPC.ram_size = 128; // the 6128 has at least 128K
  }
  CPC.rom_file[0].clear();
  CPC.rom_file[1].clear();
  for (size_t i = 2; i < m_pRomButtons.size(); ++i) {
    CPC.rom_file[i] = NormalizeRomName(m_pRomButtons[i]->GetWindowText());
    if (i == 6 && Checked(m_m4)) CPC.rom_file[i].clear(); // the M4 board supplies slot 6
  }
  {
    const std::string lower = m_pSysLower->GetWindowText(), basic = m_pSysBasic->GetWindowText();
    CPC.rom_lower = (CPC.model == 3 || lower == SystemRomDefault(static_cast<int>(CPC.model), 0)) ? "" : NormalizeRomName(lower);
    CPC.rom_basic = (CPC.model == 3 || basic == SystemRomDefault(static_cast<int>(CPC.model), 1)) ? "" : NormalizeRomName(basic);
  }

  // ---- Display ----
  CPC.scr_tube = Checked(m_grey) ? 2 : (Checked(m_green) ? 1 : 0);
  CPC.scr_intensity = static_cast<unsigned int>(m_pBrightness->GetValue());
  const int plugin = m_pPlugin->GetSelectedIndex();
  if (plugin >= 0 && plugin < static_cast<int>(m_pluginIndex.size())) {
    CPC.scr_style = m_pluginIndex[static_cast<size_t>(plugin)];
  }
  CPC.scr_scale = static_cast<unsigned int>(m_pScale->GetSelectedIndex() + 1);
  CPC.scr_preserve_aspect_ratio = Checked(m_aspect) ? 1 : 0;
  CPC.scr_fps = Checked(m_fps) ? 1 : 0;
  CPC.scr_window = Checked(m_fullscreen) ? 0 : 1;
  CPC.scr_led = Checked(m_led) ? 1 : 0;
  CPC.jumpers = (CPC.jumpers & ~0x10u) | (Checked(m_hz60) ? 0u : 0x10u);   // 50/60 Hz link as read by the firmware (needs a reset)

  // ---- Sound ----
  CPC.snd_enabled = Checked(m_soundSdl) ? 1 : 0;
  CPC.snd_playback_rate = static_cast<unsigned int>(m_pRate->GetSelectedIndex());
  CPC.snd_bits = Checked(m_bits16) ? 1 : 0;
  CPC.snd_stereo = Checked(m_stereo) ? 1 : 0;
  CPC.snd_volume = static_cast<unsigned int>(m_pVolume->GetValue());

  // ---- Input ----
  CPC.joysticks = Checked(m_joystick) ? 1 : 0;
  CPC.char_mode = Checked(m_charMode) ? 1 : 0;
  CPC.char_umlauts = Checked(m_umlauts) ? 1 : 0;
  CPC.keyboard = static_cast<unsigned int>(m_pCpcLanguage->GetSelectedIndex());
  const int layout = m_pPcLayout->GetSelectedIndex();
  if (layout >= 0 && layout < static_cast<int>(m_mapFiles.size())) {
    CPC.kbd_layout = m_mapFiles[static_cast<size_t>(layout)];
  }
  CPC.joystick_emulation = static_cast<JoystickEmulation>(m_pJoystickEmulation->GetSelectedIndex());

  // ---- Other ----
  const int pdfModel = m_pPdfModel->GetSelectedIndex();
  if (pdfModel >= 0 && pdfModel < pdfprinter_model_count()) {
    CPC.printer_pdf_model = pdfprinter_model_id(pdfModel);
  }
  const int pdfPaper = m_pPdfPaper->GetSelectedIndex();
  if (pdfPaper >= 0 && pdfPaper < pdfprinter_paper_count()) {
    CPC.printer_pdf_paper = pdfprinter_paper_id(pdfPaper);
  }
  CPC.printer_file = m_pPrinterFile->GetWindowText();
  CPC.printer = 0;
  CPC.printer_pdf = 0;
  CPC.snd_pp_device = 0;
  if (Checked(m_prnPdf)) {
    CPC.printer = 1;
    CPC.printer_pdf = 1;
  } else if (Checked(m_prnFile)) {
    CPC.printer = 1;
  } else if (Checked(m_prnDigiblaster)) {
    CPC.snd_pp_device = 1;
  }
  CPC.net4cpc = Checked(m_net4cpc) ? 1 : 0;
  CPC.m4 = Checked(m_m4) ? 1 : 0;
  CPC.m4_rom = m_pM4Rom->GetWindowText();
  CPC.m4_root = m_pM4Root->GetWindowText();
  CPC.printer_8bit = Checked(m_prn8bit) ? 1 : 0;
  CPC.printer_sound = Checked(m_sndPrinter) ? 1 : 0;
  CPC.drive_sound = Checked(m_sndDrive) ? 1 : 0;
  CPC.tape_sound = Checked(m_sndTape) ? 1 : 0;
  CPC.mf2 = Checked(m_multiface) ? 1 : 0;
  CPC.rom_mf2 = m_pMf2Rom->GetWindowText();
  g_cartToLoad = (Checked(m_cart) && !m_pCartFile->GetWindowText().empty()) ? m_pCartFile->GetWindowText() : "";
}

void CapriceSettings::ShowHelp()
{
  const std::string text =
    "OK: use the settings. Save: use them and write cap32.cfg.\n"
    "Cancel: discard. Files are chosen in your PC's file dialog.";
  CMessageBox* box = new CMessageBox(CRect(CPoint(S(SETTINGS_WIDTH / 2 - 190), S(150)), S(380), S(70)), this, nullptr, "Help", text, CMessageBox::BUTTON_OK);
  box->SetModal(true);
}

bool CapriceSettings::RunCommand(const CMessageClient* source)
{
  for (const auto& c : m_commands) {
    if (source == c.button) {
      ApplyToCPC();
      m_bAccepted = true;
      if (c.emuKey) g_pendingEmuKey = c.value; else g_pendingCommand = c.value;
      CloseFrame();
      return true;
    }
  }
  return false;
}

// M4 board and ROM slot 6: enabled M4 puts its ROM into slot 6; another ROM in slot 6 disables the M4
void CapriceSettings::SyncM4Slot()
{
  if (!m_m4.box || !m_pM4Rom || m_pRomButtons.size() < 7) return;
  CEditBox* slot6 = m_pRomButtons[6];
  const bool m4 = Checked(m_m4);
  const std::string rom6 = slot6->GetWindowText(), m4rom = m_pM4Rom->GetWindowText();
  if (m4 != m_prevM4) {
    if (m4) slot6->SetWindowText(m4rom);
    else if (rom6 == m_prevM4Rom) slot6->SetWindowText("");
  } else if (rom6 != m_prevRom6) {
    if (m4 && rom6 != m4rom) m_m4.box->SetCheckBoxState(CCheckBox::UNCHECKED);
  } else if (m4rom != m_prevM4Rom && m4) {
    slot6->SetWindowText(m4rom);
  }
  m_prevM4 = Checked(m_m4);
  m_prevRom6 = slot6->GetWindowText();
  m_prevM4Rom = m4rom;
}

bool CapriceSettings::HandleMessage(CMessage* pMessage)
{
  bool bHandled = false;
  SyncM4Slot();
  if (pMessage) {
    switch (pMessage->MessageType()) {
      case CMessage::CTRL_SINGLELCLICK:
        {
          CWindow* source = dynamic_cast<CWindow*>(const_cast<CMessageClient*>(pMessage->Source()));
          if (pMessage->Source() == m_pButtonCancel) {
            CloseFrame();
            bHandled = true;
          } else if (pMessage->Source() == m_pButtonOk || pMessage->Source() == m_pButtonSave) {
            ApplyToCPC();
            m_bAccepted = true;
            m_bSave = (pMessage->Source() == m_pButtonSave);
            CloseFrame();
            bHandled = true;
          } else if (pMessage->Source() == m_pButtonHelp) {
            ShowHelp();
            bHandled = true;
          } else if (RunCommand(pMessage->Source())) {
            bHandled = true;
          } else {
            if (HandleBrowse(pMessage->Source())) {
              bHandled = true;
            } else if (source == m_pRomDisableAll || source == m_pRomDisableMost) {
              for (size_t i = 0; i < m_pRomButtons.size(); ++i) {
                if (i >= 2 && !(i == 6 && Checked(m_m4)) && (source == m_pRomDisableAll || i != 7)) {
                  m_pRomButtons[i]->SetWindowText("");
                }
              }
              bHandled = true;
            }
            if (source == m_pButtonSaveAs) {
              SaveSettingsAs();
              bHandled = true;
            } else if (source == m_pButtonLoad) {
              LoadSettingsFile();
              bHandled = true;
            }
            for (size_t i = 0; i < m_pRomButtons.size() && !bHandled; ++i) {
              if (source == m_pRomClear[i]) {
                if (i < 2) { SetSystemRomDefaults(m_baseModel); SyncModelRoms(m_pSysLower); }
                else m_pRomButtons[i]->SetWindowText("");
                bHandled = true;
              }
            }
          }
        }
        break;

      case CMessage::CTRL_VALUECHANGE:
      case CMessage::CTRL_VALUECHANGING:
        if (pMessage->Source() == m_pNavigationBar) {
          SelectPage(m_pNavigationBar->getSelectedIndex());
        } else {
          SyncModelRoms(pMessage->Source());
          UpdateValueLabels();
          UpdateRamTotal();
          if (m_pPanelPdf) {
            ShowPrinterPanel();
          }
        }
        break;

      case CMessage::KEYBOARD_KEYDOWN:
        {
          CKeyboardMessage* key = dynamic_cast<CKeyboardMessage*>(pMessage);
          if (key && m_bVisible && key->Key == SDLK_ESCAPE) {
            CloseFrame();
            bHandled = true;
          }
        }
        break;

      default:
        break;
    }
  }
  if (!bHandled) {
    bHandled = CFrame::HandleMessage(pMessage);
  }
  return bHandled;
}

// ============================================================================================
// The view (own SDL window)
// ============================================================================================

CapriceSettingsView::CapriceSettingsView(CApplication& application, SDL_Surface* surface, SDL_Renderer* renderer, SDL_Texture* texture, const CRect& WindowRect) :
  CView(application, surface, nullptr, WindowRect), m_pRenderer(renderer), m_pTexture(texture)
{
  Application().MessageServer()->RegisterMessageClient(this, CMessage::CTRL_MESSAGEBOXRETURN);
  m_pFrame = new CapriceSettings(CRect(CPoint(0, 0), S(SETTINGS_WIDTH), S(SETTINGS_HEIGHT)), this, nullptr);
}

void CapriceSettingsView::PaintToSurface(SDL_Surface& ScreenSurface, SDL_Surface& FloatingSurface, const CPoint& Offset) const
{
  if (m_bVisible) {
    SDL_FillRect(&ScreenSurface, nullptr, SDL_MapRGB(ScreenSurface.format, 255, 255, 255));
    for (const auto child : m_ChildWindows) {
      if (child) {
        child->PaintToSurface(ScreenSurface, FloatingSurface, Offset);
      }
    }
  }
}

void CapriceSettingsView::Flip() const
{
  SDL_UpdateTexture(m_pTexture, nullptr, m_pScreenSurface->pixels, m_pScreenSurface->pitch);
  SDL_RenderClear(m_pRenderer);
  SDL_RenderCopy(m_pRenderer, m_pTexture, nullptr, nullptr);
  SDL_RenderPresent(m_pRenderer);
}

void CapriceSettingsView::Close()
{
  m_pFrame->CloseFrame();
}

} // namespace wGui

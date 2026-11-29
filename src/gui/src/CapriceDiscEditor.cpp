// Disc editor window, see CapriceDiscEditor.h.

#include <cmath>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include "CapriceDiscEditor.h"
#include "filedialog.h"
#include "slotshandler.h"
#include "wg_messagebox.h"

extern t_CPC CPC;

namespace wGui {

namespace {
inline int S(int v) { return static_cast<int>(std::lround(v * g_settingsScale)); }

std::string lowerName(std::string s)
{
   for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
   return s;
}

bool readFile(const std::string& path, std::vector<uint8_t>& data)
{
   FILE* f = fopen(path.c_str(), "rb");
   if (!f) return false;
   data.clear();
   uint8_t buf[8192];
   size_t n;
   while ((n = fread(buf, 1, sizeof(buf), f)) > 0) data.insert(data.end(), buf, buf + n);
   fclose(f);
   return true;
}

bool writeFile(const std::string& path, const std::vector<uint8_t>& data)
{
   FILE* f = fopen(path.c_str(), "wb");
   if (!f) return false;
   const bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
   fclose(f);
   return ok;
}
} // namespace

std::string CapriceDiscEditor::Row(const DskEntry& e)
{
   char buf[160];
   std::string attr;
   attr += e.readOnly ? 'R' : '-';
   attr += e.system ? 'S' : '-';
   attr += e.archived ? 'A' : '-';
   snprintf(buf, sizeof(buf), "%-13.13s %4uK  %-22.22s %s%s", e.name.c_str(), e.sizeK, e.type.c_str(), attr.c_str(),
            e.user ? ("   user " + std::to_string(e.user)).c_str() : "");
   return buf;
}

CapriceDiscEditor::CapriceDiscEditor(const CRect& WindowRect, CWindow* pParent, t_drive* drive, t_slot* slot, const std::string& driveName) :
   CFrame(WindowRect, pParent, nullptr, "Caprice32 - Disc Editor", false), m_drive(drive), m_slot(slot), m_driveName(driveName)
{
   SetModal(true);
   SetTitleBarHeight(0);
   Application().MessageServer()->RegisterMessageClient(this, CMessage::CTRL_VALUECHANGE);
   Application().MessageServer()->RegisterMessageClient(this, CMessage::KEYBOARD_KEYDOWN);

   std::string file = slot->file.empty() ? "(new disc)" : std::filesystem::path(slot->file).filename().string();
   new CLabel(CPoint(S(6), S(6)), this, "Drive " + driveName + ":  " + file);

   CFontEngine* mono = Application().GetFontEngine(CPC.resources_path + "/vera_mono.ttf", static_cast<unsigned char>(std::lround(10 * g_settingsScale)));
   new CLabel(CPoint(S(8), S(24)), this, "Name           Size  Type                   Attr", DEFAULT_TEXT_COLOR, mono);
   m_pList = new CListBox(CRect(CPoint(S(6), S(38)), S(DISCED_WIDTH - 12), S(180)), this, false, static_cast<unsigned int>(S(13)), mono);

   m_pSystem = new CCheckBox(CRect(CPoint(S(8), S(224)), S(10), S(10)), this);
   new CLabel(CPoint(S(24), S(225)), this, "Show System files");
   m_pHeaders = new CCheckBox(CRect(CPoint(S(150), S(224)), S(10), S(10)), this);
   m_pHeaders->SetCheckBoxState(CCheckBox::CHECKED);
   new CLabel(CPoint(S(166), S(225)), this, "Add/Remove AMSDOS headers");

   int y = 244;
   m_pExport = new CButton(CRect(CPoint(S(6), S(y)), S(120), S(18)), this, "Export selected...");
   m_pExportAll = new CButton(CRect(CPoint(S(130), S(y)), S(100), S(18)), this, "Export all...");
   m_pImport = new CButton(CRect(CPoint(S(234), S(y)), S(120), S(18)), this, "Import file...");
   m_pDelete = new CButton(CRect(CPoint(S(358), S(y)), S(80), S(18)), this, "Delete");
   y += 24;
   m_pName = new CEditBox(CRect(CPoint(S(6), S(y)), S(150), S(18)), this);
   m_pRename = new CButton(CRect(CPoint(S(160), S(y)), S(100), S(18)), this, "Rename");
   m_pSave = new CButton(CRect(CPoint(S(DISCED_WIDTH - 6 - 160), S(y)), S(80), S(18)), this, "Save disc");
   m_pClose = new CButton(CRect(CPoint(S(DISCED_WIDTH - 6 - 76), S(y)), S(76), S(18)), this, "Close");
   for (CButton* b : {m_pExport, m_pExportAll, m_pImport, m_pDelete, m_pRename, m_pSave, m_pClose}) b->SetIsFocusable(true);
   m_pStatus = new CLabel(CPoint(S(8), S(DISCED_HEIGHT - 20)), this, "");
   m_pMessage = new CLabel(CPoint(S(8), S(DISCED_HEIGHT - 36)), this, "");
   Refresh();
}

CapriceDiscEditor::~CapriceDiscEditor() = default;

void CapriceDiscEditor::CloseFrame()
{
   Application().MessageServer()->QueueMessage(new CMessage(CMessage::APP_EXIT, nullptr, this));
}

void CapriceDiscEditor::SetStatus(const std::string& text)
{
   m_pMessage->SetWindowText(text);
}

void CapriceDiscEditor::ShowError(const std::string& text)
{
   CMessageBox* box = new CMessageBox(CRect(CPoint(S(DISCED_WIDTH / 2 - 150), S(110)), S(300), S(70)), this, nullptr, "Disc editor", text, CMessageBox::BUTTON_OK);
   box->SetModal(true);
}

void CapriceDiscEditor::Refresh()
{
   DskFs fs(m_drive);
   m_pList->ClearItems();
   m_entries = fs.list(m_pSystem->GetCheckBoxState() == CCheckBox::CHECKED);
   for (const auto& e : m_entries) m_pList->AddItem(SListItem(Row(e)));
   m_prevSystem = m_pSystem->GetCheckBoxState() == CCheckBox::CHECKED;
   const bool valid = fs.valid();
   std::string status = valid ? std::to_string(m_entries.size()) + " objects (" + std::to_string(fs.freeK()) + "K free)    " + fs.formatName()
                              : "No CP/M file system found on this disc";
   if (m_drive->altered) status += "    [modified, use Save disc]";
   m_pStatus->SetWindowText(status);
   for (CButton* b : {m_pExport, m_pExportAll, m_pImport, m_pDelete, m_pRename}) b->SetEnabled(valid);
}

std::vector<DskEntry> CapriceDiscEditor::Selected() const
{
   std::vector<DskEntry> sel;
   for (size_t i = 0; i < m_entries.size(); ++i) {
      if (m_pList->IsSelected(static_cast<unsigned int>(i))) sel.push_back(m_entries[i]);
   }
   return sel;
}

void CapriceDiscEditor::DoExport(bool all)
{
   std::vector<DskEntry> sel = all ? m_entries : Selected();
   if (sel.empty()) { SetStatus("Select files first"); return; }
   bool available = true;
   std::string dir = filedialog_pick("discfiles", "Export to folder", "", "", available, "", FileDialogMode::FOLDER);
   if (dir.empty()) {
      if (!available) ShowError("No file dialog found (install zenity).");
      return;
   }
   filedialog_set_dir("discfiles", dir);
   DskFs fs(m_drive);
   const bool strip = m_pHeaders->GetCheckBoxState() == CCheckBox::CHECKED;
   int ok = 0;
   for (const auto& e : sel) {
      std::vector<uint8_t> data;
      if (!fs.read(e.user, e.name, data)) continue;
      if (strip && DskFs::hasHeader(data)) {
         const unsigned len = data[64] | (data[65] << 8) | (data[66] << 16);
         data.erase(data.begin(), data.begin() + 128);
         if (len < data.size()) data.resize(len);
      }
      const std::string name = e.user ? "user" + std::to_string(e.user) + "_" + e.name : e.name;
      if (writeFile((std::filesystem::path(dir) / lowerName(name)).string(), data)) ++ok;
   }
   SetStatus(std::to_string(ok) + " of " + std::to_string(sel.size()) + " files exported");
}

void CapriceDiscEditor::DoImport()
{
   bool available = true;
   std::string file = filedialog_pick("discfiles", "Import file into the disc", "All files", "*", available);
   if (file.empty()) {
      if (!available) ShowError("No file dialog found (install zenity).");
      return;
   }
   filedialog_set_dir("discfiles", file);
   std::vector<uint8_t> data;
   if (!readFile(file, data)) { ShowError("Could not read the file."); return; }
   const std::string name = DskFs::cpmName(file);
   if (m_pHeaders->GetCheckBoxState() == CCheckBox::CHECKED && !DskFs::hasHeader(data)) {
      std::string ext = name.find('.') == std::string::npos ? "" : name.substr(name.find('.') + 1);
      const int type = ext == "BAS" ? 0 : 2;
      std::vector<uint8_t> out = DskFs::makeHeader(name, type, type == 0 ? 0x170 : 0x4000, 0, static_cast<unsigned>(data.size()));
      out.insert(out.end(), data.begin(), data.end());
      data.swap(out);
   }
   DskFs fs(m_drive);
   std::string error;
   if (!fs.write(0, name, data, error)) { ShowError(error); return; }
   Refresh();
   SetStatus(name + " imported");
}

void CapriceDiscEditor::DoDelete()
{
   const auto sel = Selected();
   if (sel.empty()) { SetStatus("Select files first"); return; }
   DskFs fs(m_drive);
   for (const auto& e : sel) fs.remove(e.user, e.name);
   Refresh();
   SetStatus(std::to_string(sel.size()) + " files deleted");
}

void CapriceDiscEditor::DoRename()
{
   const auto sel = Selected();
   if (sel.size() != 1) { SetStatus("Select one file to rename"); return; }
   DskFs fs(m_drive);
   std::string error;
   if (!fs.rename(sel[0].user, sel[0].name, m_pName->GetWindowText(), error)) { ShowError(error); return; }
   Refresh();
   SetStatus("Renamed");
}

void CapriceDiscEditor::DoSave()
{
   std::string file = m_slot->file;
   const std::string ext = lowerName(std::filesystem::path(file).extension().string());
   if (file.empty() || ext != ".dsk") {
      bool available = true;
      file = filedialog_pick("dsk", "Save disc image", "Disk images", "*.dsk", available, "", FileDialogMode::SAVE);
      if (file.empty()) return;
      filedialog_set_dir("dsk", file);
   }
   if (dsk_save(file, m_drive) == 0) {
      m_slot->file = file;
      m_slot->zip_index = 0;
      Refresh();
      SetStatus("Disc saved");
   } else {
      ShowError("Could not save the disc image.");
   }
}

bool CapriceDiscEditor::HandleMessage(CMessage* pMessage)
{
   bool handled = false;
   if (pMessage) {
      // keep the name box in step with the selection
      const auto sel = Selected();
      const int first = sel.size() == 1 ? static_cast<int>(sel[0].name.size()) + sel[0].user * 1000 : -1;
      if (first != m_prevSel) {
         m_prevSel = first;
         m_pName->SetWindowText(sel.size() == 1 ? sel[0].name : "");
      }
      if ((m_pSystem->GetCheckBoxState() == CCheckBox::CHECKED) != m_prevSystem) Refresh();
      switch (pMessage->MessageType()) {
         case CMessage::CTRL_SINGLELCLICK: {
            const CMessageClient* s = pMessage->Source();
            handled = true;
            if (s == m_pClose) CloseFrame();
            else if (s == m_pExport) DoExport(false);
            else if (s == m_pExportAll) DoExport(true);
            else if (s == m_pImport) DoImport();
            else if (s == m_pDelete) DoDelete();
            else if (s == m_pRename) DoRename();
            else if (s == m_pSave) DoSave();
            else handled = false;
            break;
         }
         case CMessage::KEYBOARD_KEYDOWN: {
            CKeyboardMessage* key = dynamic_cast<CKeyboardMessage*>(pMessage);
            if (key && m_bVisible && key->Key == SDLK_ESCAPE) { CloseFrame(); handled = true; }
            break;
         }
         default: break;
      }
   }
   if (!handled) handled = CFrame::HandleMessage(pMessage);
   return handled;
}

CapriceDiscEditorView::CapriceDiscEditorView(CApplication& application, SDL_Surface* surface, SDL_Renderer* renderer, SDL_Texture* texture,
                                             const CRect& WindowRect, t_drive* drive, t_slot* slot, const std::string& driveName) :
   CView(application, surface, nullptr, WindowRect), m_pRenderer(renderer), m_pTexture(texture)
{
   Application().MessageServer()->RegisterMessageClient(this, CMessage::CTRL_MESSAGEBOXRETURN);
   m_pFrame = new CapriceDiscEditor(CRect(CPoint(0, 0), S(DISCED_WIDTH), S(DISCED_HEIGHT)), this, drive, slot, driveName);
}

void CapriceDiscEditorView::PaintToSurface(SDL_Surface& ScreenSurface, SDL_Surface& FloatingSurface, const CPoint& Offset) const
{
   if (m_bVisible) {
      SDL_FillRect(&ScreenSurface, nullptr, SDL_MapRGB(ScreenSurface.format, 255, 255, 255));
      for (const auto child : m_ChildWindows) {
         if (child) child->PaintToSurface(ScreenSurface, FloatingSurface, Offset);
      }
   }
}

void CapriceDiscEditorView::Flip() const
{
   SDL_UpdateTexture(m_pTexture, nullptr, m_pScreenSurface->pixels, m_pScreenSurface->pitch);
   SDL_RenderClear(m_pRenderer);
   SDL_RenderCopy(m_pRenderer, m_pTexture, nullptr, nullptr);
   SDL_RenderPresent(m_pRenderer);
}

void CapriceDiscEditorView::Close()
{
   m_pFrame->CloseFrame();
}

} // namespace wGui

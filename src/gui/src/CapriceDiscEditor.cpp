// Disc editor window, see CapriceDiscEditor.h.

#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cctype>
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
   Application().MessageServer()->RegisterMessageClient(this, CMessage::APP_PAINT);

   m_pNav = new CNavigationBar(this, CPoint(S(4), S(4)), 2, S(100), S(22));
   m_pNav->AddItem(SNavBarItem("File System"));
   m_pNav->AddItem(SNavBarItem("Sector Editor"));
   m_pNav->SetIsFocusable(true);
   std::string file = slot->file.empty() ? "(new disc)" : std::filesystem::path(slot->file).filename().string();
   new CLabel(CPoint(S(220), S(10)), this, "Drive " + driveName + ":  " + file);
   m_pPageFs = new CGroupBox(CRect(CPoint(S(4), S(30)), S(DISCED_WIDTH - 8), S(DISCED_HEIGHT - 80)), this, "");
   m_pPageSec = new CGroupBox(CRect(CPoint(S(4), S(30)), S(DISCED_WIDTH - 8), S(DISCED_HEIGHT - 80)), this, "");

   CFontEngine* mono = Application().GetFontEngine(CPC.resources_path + "/vera_mono.ttf", static_cast<unsigned char>(std::lround(10 * g_settingsScale)));

   // ---- File system page ----
   CWindow* pg = m_pPageFs;
   new CLabel(CPoint(S(6), S(2)), pg, "Name           Size  Type                   Attr", DEFAULT_TEXT_COLOR, mono);
   m_pList = new CListBox(CRect(CPoint(S(2), S(16)), S(DISCED_WIDTH - 14), S(200)), pg, false, static_cast<unsigned int>(S(13)), mono);
   m_pSystem = new CCheckBox(CRect(CPoint(S(6), S(224)), S(10), S(10)), pg);
   new CLabel(CPoint(S(22), S(225)), pg, "Show System files");
   m_pHeaders = new CCheckBox(CRect(CPoint(S(148), S(224)), S(10), S(10)), pg);
   m_pHeaders->SetCheckBoxState(CCheckBox::CHECKED);
   new CLabel(CPoint(S(164), S(225)), pg, "Add/Remove AMSDOS headers");
   new CLabel(CPoint(S(330), S(225)), pg, "(drop files here to import)");
   int y = 244;
   m_pExport = new CButton(CRect(CPoint(S(4), S(y)), S(120), S(18)), pg, "Export selected...");
   m_pExportAll = new CButton(CRect(CPoint(S(128), S(y)), S(100), S(18)), pg, "Export all...");
   m_pImport = new CButton(CRect(CPoint(S(232), S(y)), S(120), S(18)), pg, "Import file...");
   m_pDelete = new CButton(CRect(CPoint(S(356), S(y)), S(80), S(18)), pg, "Delete");
   y += 24;
   m_pName = new CEditBox(CRect(CPoint(S(4), S(y)), S(150), S(18)), pg);
   m_pRename = new CButton(CRect(CPoint(S(158), S(y)), S(100), S(18)), pg, "Rename");
   for (CButton* b : {m_pExport, m_pExportAll, m_pImport, m_pDelete, m_pRename}) b->SetIsFocusable(true);

   // ---- Sector page ----
   pg = m_pPageSec;
   new CLabel(CPoint(S(6), S(5)), pg, "Track");
   m_pTrack = new CDropDown(CRect(CPoint(S(40), S(3)), S(56), S(16)), pg, false, static_cast<unsigned int>(S(15)));
   new CLabel(CPoint(S(104), S(5)), pg, "Side");
   m_pSide = new CDropDown(CRect(CPoint(S(132), S(3)), S(46), S(16)), pg, false, static_cast<unsigned int>(S(15)));
   new CLabel(CPoint(S(188), S(5)), pg, "Sector");
   m_pSector = new CDropDown(CRect(CPoint(S(228), S(3)), S(70), S(16)), pg, false, static_cast<unsigned int>(S(15)));
   m_pPrev = new CButton(CRect(CPoint(S(306), S(3)), S(34), S(16)), pg, "<");
   m_pNext = new CButton(CRect(CPoint(S(344), S(3)), S(34), S(16)), pg, ">");
   for (CWindow* w : {static_cast<CWindow*>(m_pTrack), static_cast<CWindow*>(m_pSide), static_cast<CWindow*>(m_pSector), static_cast<CWindow*>(m_pPrev), static_cast<CWindow*>(m_pNext)}) w->SetIsFocusable(true);
   m_pSecInfo = new CLabel(CPoint(S(6), S(24)), pg, "");
   m_pHex = new CListBox(CRect(CPoint(S(2), S(40)), S(DISCED_WIDTH - 14), S(176)), pg, true, static_cast<unsigned int>(S(13)), mono);
   new CLabel(CPoint(S(6), S(224)), pg, "Selected row (16 bytes, hex):");
   m_pRowEdit = new CEditBox(CRect(CPoint(S(4), S(240)), S(380), S(18)), pg);
   m_pApply = new CButton(CRect(CPoint(S(390), S(240)), S(100), S(18)), pg, "Apply row");
   m_pApply->SetIsFocusable(true);

   m_pSave = new CButton(CRect(CPoint(S(DISCED_WIDTH - 6 - 160), S(DISCED_HEIGHT - 42)), S(80), S(18)), this, "Save disc");
   m_pClose = new CButton(CRect(CPoint(S(DISCED_WIDTH - 6 - 76), S(DISCED_HEIGHT - 42)), S(76), S(18)), this, "Close");
   m_pSave->SetIsFocusable(true);
   m_pClose->SetIsFocusable(true);
   m_pMessage = new CLabel(CPoint(S(8), S(DISCED_HEIGHT - 40)), this, "");
   m_pStatus = new CLabel(CPoint(S(8), S(DISCED_HEIGHT - 20)), this, "");
   FillTracks();
   Refresh();
   SelectPage(0);
}

void CapriceDiscEditor::SelectPage(unsigned int index)
{
   m_pPageFs->SetVisible(index == 0);
   m_pPageSec->SetVisible(index == 1);
   if (m_pNav->getSelectedIndex() != index) m_pNav->SelectItem(index);
   if (index == 1) ShowSector();
   else Refresh();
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

bool CapriceDiscEditor::ImportPath(const std::string& file)
{
   std::vector<uint8_t> data;
   if (!readFile(file, data)) { ShowError("Could not read " + file); return false; }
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
   if (!fs.write(0, name, data, error)) { ShowError(name + ": " + error); return false; }
   Refresh();
   SetStatus(name + " imported");
   return true;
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
   ImportPath(file);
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

std::string CapriceDiscEditor::HexRow(const uint8_t* data, unsigned offset, unsigned total)
{
   char buf[128];
   std::string line;
   snprintf(buf, sizeof(buf), "%04X  ", offset);
   line = buf;
   std::string ascii;
   for (unsigned i = 0; i < 16; ++i) {
      if (offset + i < total) {
         snprintf(buf, sizeof(buf), "%02X ", data[offset + i]);
         line += buf;
         const uint8_t c = data[offset + i];
         ascii += (c >= 32 && c < 127) ? static_cast<char>(c) : '.';
      } else line += "   ";
   }
   return line + " |" + ascii + "|";
}

void CapriceDiscEditor::FillTracks()
{
   m_secBusy = true;
   m_pTrack->ClearItems();
   for (unsigned t = 0; t < m_drive->tracks; ++t) m_pTrack->AddItem(SListItem(std::to_string(t)));
   m_pSide->ClearItems();
   for (unsigned sd = 0; sd <= m_drive->sides; ++sd) m_pSide->AddItem(SListItem(std::to_string(sd)));
   if (m_drive->tracks) m_pTrack->SelectItem(0);
   m_pSide->SelectItem(0);
   m_secTrack = 0; m_secSide = 0;
   m_secBusy = false;
   FillSectors();
}

void CapriceDiscEditor::FillSectors()
{
   m_secBusy = true;
   m_pSector->ClearItems();
   const int t = std::max(0, m_pTrack->GetSelectedIndex()), sd = std::max(0, m_pSide->GetSelectedIndex());
   if (static_cast<unsigned>(t) < m_drive->tracks) {
      const t_track& tr = m_drive->track[t][sd];
      for (unsigned i = 0; i < tr.sectors; ++i) {
         char b[16];
         snprintf(b, sizeof(b), "%02X", tr.sector[i].CHRN[2]);
         m_pSector->AddItem(SListItem(b));
      }
      if (tr.sectors) m_pSector->SelectItem(0);
   }
   m_secTrack = t; m_secSide = sd; m_secIndex = 0;
   m_secBusy = false;
}

t_sector* CapriceDiscEditor::CurrentSector()
{
   const int t = m_pTrack->GetSelectedIndex(), sd = m_pSide->GetSelectedIndex(), i = m_pSector->GetSelectedIndex();
   if (t < 0 || sd < 0 || i < 0 || static_cast<unsigned>(t) >= m_drive->tracks) return nullptr;
   t_track& tr = m_drive->track[t][sd];
   if (static_cast<unsigned>(i) >= tr.sectors) return nullptr;
   return &tr.sector[i];
}

void CapriceDiscEditor::ShowSector()
{
   t_sector* sec = CurrentSector();
   m_pHex->ClearItems();
   m_prevRow = -1;
   m_pRowEdit->SetWindowText("");
   if (!sec) { m_pSecInfo->SetWindowText("No sector"); return; }
   const unsigned size = std::min<unsigned>(128u << std::min<unsigned>(sec->CHRN[3], 6), sec->getTotalSize());
   char info[160];
   snprintf(info, sizeof(info), "C=%u H=%u R=%02X N=%u  size %u  ST1=%02X ST2=%02X", sec->CHRN[0], sec->CHRN[1], sec->CHRN[2], sec->CHRN[3], size, sec->flags[0], sec->flags[1]);
   m_pSecInfo->SetWindowText(info);
   const uint8_t* data = sec->getDataForWrite();
   for (unsigned off = 0; off < size; off += 16) m_pHex->AddItem(SListItem(HexRow(data, off, size)));
}

void CapriceDiscEditor::SelectSectorRelative(int delta)
{
   int t = m_pTrack->GetSelectedIndex(), sd = m_pSide->GetSelectedIndex(), i = m_pSector->GetSelectedIndex() + delta;
   if (t < 0) return;
   const int count = static_cast<int>(m_drive->track[t][sd].sectors);
   if (i >= count) {
      if (t + 1 >= static_cast<int>(m_drive->tracks)) return;
      m_pTrack->SelectItem(static_cast<unsigned>(t + 1));
      FillSectors();
      m_pSector->SelectItem(0);
   } else if (i < 0) {
      if (t == 0) return;
      m_pTrack->SelectItem(static_cast<unsigned>(t - 1));
      FillSectors();
      const int n = static_cast<int>(m_drive->track[t - 1][sd].sectors);
      if (n) m_pSector->SelectItem(static_cast<unsigned>(n - 1));
   } else {
      m_pSector->SelectItem(static_cast<unsigned>(i));
   }
   m_secTrack = m_pTrack->GetSelectedIndex(); m_secSide = sd; m_secIndex = m_pSector->GetSelectedIndex();
   ShowSector();
}

void CapriceDiscEditor::ApplyRow()
{
   t_sector* sec = CurrentSector();
   const int row = m_pHex->getFirstSelectedIndex();
   if (!sec || row < 0) { SetStatus("Select a row first"); return; }
   const unsigned size = std::min<unsigned>(128u << std::min<unsigned>(sec->CHRN[3], 6), sec->getTotalSize());
   const unsigned off = static_cast<unsigned>(row) * 16, count = std::min(16u, size - off);
   std::vector<uint8_t> bytes;
   const std::string text = m_pRowEdit->GetWindowText();
   for (size_t i = 0; i < text.size();) {
      if (std::isspace(static_cast<unsigned char>(text[i]))) { ++i; continue; }
      size_t j = i;
      while (j < text.size() && std::isxdigit(static_cast<unsigned char>(text[j]))) ++j;
      if (j == i || j - i > 2) { ShowError("Hex bytes expected, e.g. 41 42 0D"); return; }
      bytes.push_back(static_cast<uint8_t>(std::stoul(text.substr(i, j - i), nullptr, 16)));
      i = j;
   }
   if (bytes.size() != count) { ShowError("Exactly " + std::to_string(count) + " bytes are needed"); return; }
   memcpy(sec->getDataForWrite() + off, bytes.data(), count);
   m_drive->altered = true;
   ShowSector();
   m_pHex->SetSelection(static_cast<unsigned>(row), true, false);
   SetStatus("Row changed (use Save disc to keep it)");
}

bool CapriceDiscEditor::HandleMessage(CMessage* pMessage)
{
   bool handled = false;
   if (pMessage) {
      if (!g_droppedFiles.empty()) {
         std::vector<std::string> files;
         files.swap(g_droppedFiles);
         if (m_pNav->getSelectedIndex() != 0) SelectPage(0);
         int ok = 0;
         for (const auto& f : files) if (ImportPath(f)) ++ok;
         if (files.size() > 1) SetStatus(std::to_string(ok) + " of " + std::to_string(files.size()) + " files imported");
      }
      if (m_pNav->getSelectedIndex() == 1 && !m_secBusy) {
         const int t = m_pTrack->GetSelectedIndex(), sd = m_pSide->GetSelectedIndex(), i = m_pSector->GetSelectedIndex();
         if (t != m_secTrack || sd != m_secSide) { FillSectors(); ShowSector(); }
         else if (i != m_secIndex) { m_secIndex = i; ShowSector(); }
         const int row = m_pHex->getFirstSelectedIndex();
         if (row != m_prevRow) {
            m_prevRow = row;
            t_sector* sec = CurrentSector();
            if (sec && row >= 0) {
               const unsigned size = std::min<unsigned>(128u << std::min<unsigned>(sec->CHRN[3], 6), sec->getTotalSize());
               const unsigned off = static_cast<unsigned>(row) * 16;
               std::string txt;
               char b[8];
               for (unsigned k = 0; k < 16 && off + k < size; ++k) { snprintf(b, sizeof(b), "%02X ", sec->getDataForWrite()[off + k]); txt += b; }
               m_pRowEdit->SetWindowText(txt);
            }
         }
      }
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
            else if (s == m_pApply) ApplyRow();
            else if (s == m_pPrev) SelectSectorRelative(-1);
            else if (s == m_pNext) SelectSectorRelative(1);
            else handled = false;
            break;
         }
         case CMessage::CTRL_VALUECHANGE:
            if (pMessage->Source() == m_pNav) { SelectPage(m_pNav->getSelectedIndex()); handled = true; }
            break;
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

#include "dsk_fs.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>

namespace {

constexpr int kDirBlocks = 2;   // 64 entries of 32 bytes = 2 blocks of 1K

std::string entryName(const uint8_t* e)
{
   std::string name, ext;
   for (int i = 1; i <= 8; ++i) name += static_cast<char>(e[i] & 0x7F);
   for (int i = 9; i <= 11; ++i) ext += static_cast<char>(e[i] & 0x7F);
   while (!name.empty() && name.back() == ' ') name.pop_back();
   while (!ext.empty() && ext.back() == ' ') ext.pop_back();
   return ext.empty() ? name : name + "." + ext;
}

void setEntryName(uint8_t* e, const std::string& full)
{
   std::string name = full, ext;
   const size_t dot = full.find('.');
   if (dot != std::string::npos) { name = full.substr(0, dot); ext = full.substr(dot + 1); }
   for (int i = 0; i < 8; ++i) e[1 + i] = static_cast<uint8_t>(i < static_cast<int>(name.size()) ? name[i] : ' ');
   for (int i = 0; i < 3; ++i) e[9 + i] = static_cast<uint8_t>(i < static_cast<int>(ext.size()) ? ext[i] : ' ');
}

std::string upper(std::string s)
{
   for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
   return s;
}

} // namespace

DskFs::DskFs(t_drive* drive) : d_(drive)
{
   if (!d_ || d_->tracks == 0) return;
   const t_track& t0 = d_->track[0][0];
   if (t0.sectors == 0) return;
   int minId = 255, maxId = 0;
   for (unsigned s = 0; s < t0.sectors; ++s) {
      minId = std::min<int>(minId, t0.sector[s].CHRN[2]);
      maxId = std::max<int>(maxId, t0.sector[s].CHRN[2]);
      if (t0.sector[s].CHRN[3] != 2) return;   // only 512 byte sectors
   }
   if (maxId - minId + 1 != static_cast<int>(t0.sectors)) return;
   minId_ = minId;
   spt_ = static_cast<int>(t0.sectors);
   if ((minId & 0xC0) == 0xC0) reserved_ = 0;
   else if ((minId & 0xC0) == 0x40) reserved_ = 2;
   else if (minId == 1) reserved_ = 1;
   else return;
   if (static_cast<int>(d_->tracks) <= reserved_) return;
   blocks_ = static_cast<unsigned>((d_->tracks - reserved_) * spt_ * secSize_ / 1024);
   if (blocks_ > 256) blocks_ = 256;
   valid_ = blocks_ > kDirBlocks;
}

std::string DskFs::formatName() const
{
   if (!valid_) return "unknown format";
   std::string f = reserved_ == 0 ? "DATA" : (reserved_ == 2 ? "SYSTEM" : "IBM");
   return f + " (" + (d_->sides > 0 ? "DS " : "SS ") + std::to_string(d_->tracks) + ")";
}

uint8_t* DskFs::sectorPtr(int logical, bool write) const
{
   const int track = reserved_ + logical / spt_;
   const int id = minId_ + logical % spt_;
   if (track >= static_cast<int>(d_->tracks)) return nullptr;
   t_track& tr = d_->track[track][side_];
   for (unsigned s = 0; s < tr.sectors; ++s) {
      if (tr.sector[s].CHRN[2] == id) return write ? tr.sector[s].getDataForWrite() : tr.sector[s].getDataForRead();
   }
   return nullptr;
}

uint8_t* DskFs::blockPtr(unsigned block, int half, bool write) const
{
   return sectorPtr(static_cast<int>(block) * 2 + half, write);
}

uint8_t* DskFs::dirEntry(int i, bool write) const
{
   uint8_t* sec = blockPtr(static_cast<unsigned>(i / 32), (i % 32) / 16, write);
   return sec ? sec + (i % 16) * 32 : nullptr;
}

unsigned DskFs::freeK() const
{
   if (!valid_) return 0;
   std::vector<bool> used(blocks_, false);
   for (unsigned b = 0; b < kDirBlocks; ++b) used[b] = true;
   for (int i = 0; i < kDirEntries; ++i) {
      const uint8_t* e = dirEntry(i, false);
      if (!e || e[0] == 0xE5 || e[0] > 15) continue;
      for (int k = 16; k < 32; ++k) if (e[k] && e[k] < blocks_) used[e[k]] = true;
   }
   return static_cast<unsigned>(std::count(used.begin(), used.end(), false));
}

bool DskFs::hasHeader(const std::vector<uint8_t>& data)
{
   if (data.size() < 128) return false;
   unsigned sum = 0;
   for (int i = 0; i < 67; ++i) sum += data[i];
   return (sum & 0xFFFFu) == static_cast<unsigned>(data[67] | (data[68] << 8)) && sum != 0;
}

std::vector<uint8_t> DskFs::makeHeader(const std::string& name, int type, unsigned load, unsigned entry, unsigned length)
{
   std::vector<uint8_t> h(128, 0);
   h[0] = 0;
   setEntryName(h.data(), name);
   h[18] = static_cast<uint8_t>(type);
   h[19] = static_cast<uint8_t>(length & 0xFF); h[20] = static_cast<uint8_t>((length >> 8) & 0xFF);
   h[21] = static_cast<uint8_t>(load & 0xFF); h[22] = static_cast<uint8_t>((load >> 8) & 0xFF);
   h[23] = 1;
   h[24] = static_cast<uint8_t>(length & 0xFF); h[25] = static_cast<uint8_t>((length >> 8) & 0xFF);
   h[26] = static_cast<uint8_t>(entry & 0xFF); h[27] = static_cast<uint8_t>((entry >> 8) & 0xFF);
   h[64] = static_cast<uint8_t>(length & 0xFF); h[65] = static_cast<uint8_t>((length >> 8) & 0xFF); h[66] = static_cast<uint8_t>((length >> 16) & 0xFF);
   unsigned sum = 0;
   for (int i = 0; i < 67; ++i) sum += h[i];
   h[67] = static_cast<uint8_t>(sum & 0xFF); h[68] = static_cast<uint8_t>((sum >> 8) & 0xFF);
   return h;
}

std::string DskFs::cpmName(const std::string& pcName)
{
   std::string base = pcName;
   const size_t slash = base.find_last_of("/\\");
   if (slash != std::string::npos) base = base.substr(slash + 1);
   std::string name = base, ext;
   const size_t dot = base.find_last_of('.');
   if (dot != std::string::npos) { name = base.substr(0, dot); ext = base.substr(dot + 1); }
   auto clean = [](std::string s, size_t max) {
      std::string r;
      for (char c : s) {
         if (c <= ' ' || c >= 0x7F || std::strchr("<>.,;:=?*[]_%|()/\\\\", c)) c = (c == ' ' ? '_' : '_');
         r += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
         if (r.size() == max) break;
      }
      return r;
   };
   name = clean(name, 8);
   ext = clean(ext, 3);
   if (name.empty()) name = "NONAME";
   return ext.empty() ? name : name + "." + ext;
}

bool DskFs::read(int user, const std::string& name, std::vector<uint8_t>& out) const
{
   out.clear();
   if (!valid_) return false;
   std::map<int, const uint8_t*> extents;
   for (int i = 0; i < kDirEntries; ++i) {
      const uint8_t* e = dirEntry(i, false);
      if (!e || e[0] != user || entryName(e) != name) continue;
      extents[e[12] + 32 * e[14]] = e;
   }
   if (extents.empty()) return false;
   for (const auto& kv : extents) {
      const uint8_t* e = kv.second;
      unsigned remaining = e[15] * 128u;
      for (int k = 16; k < 32 && remaining > 0; ++k) {
         if (!e[k]) break;
         for (int half = 0; half < 2 && remaining > 0; ++half) {
            const uint8_t* sec = blockPtr(e[k], half, false);
            if (!sec) return false;
            const unsigned n = std::min<unsigned>(remaining, 512);
            out.insert(out.end(), sec, sec + n);
            remaining -= n;
         }
      }
   }
   return true;
}

std::vector<DskEntry> DskFs::list(bool showSystem) const
{
   std::vector<DskEntry> result;
   if (!valid_) return result;
   std::map<std::pair<int, std::string>, DskEntry> files;
   std::map<std::pair<int, std::string>, int> lastExtent;
   for (int i = 0; i < kDirEntries; ++i) {
      const uint8_t* e = dirEntry(i, false);
      if (!e || e[0] > 15) continue;
      const auto key = std::make_pair(static_cast<int>(e[0]), entryName(e));
      DskEntry& f = files[key];
      f.user = e[0];
      f.name = key.second;
      f.readOnly = f.readOnly || (e[9] & 0x80);
      f.system = f.system || (e[10] & 0x80);
      f.archived = f.archived || (e[11] & 0x80);
      const int idx = e[12] + 32 * e[14];
      if (!lastExtent.count(key) || idx >= lastExtent[key]) {
         lastExtent[key] = idx;
         f.records = static_cast<unsigned>(idx) * 128 + e[15];
      }
   }
   for (auto& kv : files) {
      DskEntry& f = kv.second;
      if (f.system && !showSystem) continue;
      f.sizeK = (f.records * 128 + 1023) / 1024;
      std::vector<uint8_t> head;
      read(f.user, f.name, head);
      std::string ext = upper(f.name.find('.') == std::string::npos ? "" : f.name.substr(f.name.find('.') + 1));
      if (hasHeader(head)) {
         switch (head[18] & 0x0F) {
            case 0: f.type = "BASIC"; break;
            case 1: f.type = "BASIC (protected)"; break;
            case 2: f.type = "Binary"; break;
            case 3: f.type = "Binary (protected)"; break;
            case 4: f.type = "Screen"; break;
            case 8: f.type = "ASCII"; break;
            default: f.type = "AMSDOS file"; break;
         }
      } else if (ext == "BAS") f.type = "BASIC";
      else if (ext == "BIN") f.type = "Binary";
      else f.type = "Unknown ASCII/Binary";
      result.push_back(f);
   }
   return result;
}

bool DskFs::remove(int user, const std::string& name)
{
   if (!valid_) return false;
   bool found = false;
   for (int i = 0; i < kDirEntries; ++i) {
      const uint8_t* r = dirEntry(i, false);
      if (!r || r[0] != user || entryName(r) != name) continue;
      uint8_t* e = dirEntry(i, true);
      if (e) { e[0] = 0xE5; found = true; }
   }
   if (found) d_->altered = true;
   return found;
}

bool DskFs::rename(int user, const std::string& from, const std::string& to, std::string& error)
{
   if (!valid_) { error = "Unknown disc format"; return false; }
   const std::string target = cpmName(to);
   for (const auto& f : list(true)) {
      if (f.user == user && f.name == target) { error = "A file with this name exists"; return false; }
   }
   bool found = false;
   for (int i = 0; i < kDirEntries; ++i) {
      const uint8_t* r = dirEntry(i, false);
      if (!r || r[0] != user || entryName(r) != from) continue;
      uint8_t* e = dirEntry(i, true);
      const uint8_t attr9 = e[9] & 0x80, attr10 = e[10] & 0x80, attr11 = e[11] & 0x80;
      setEntryName(e, target);
      e[9] |= attr9; e[10] |= attr10; e[11] |= attr11;
      found = true;
   }
   if (found) d_->altered = true; else error = "File not found";
   return found;
}

bool DskFs::write(int user, const std::string& nameIn, const std::vector<uint8_t>& data, std::string& error)
{
   if (!valid_) { error = "Unknown disc format"; return false; }
   const std::string name = cpmName(nameIn);
   const unsigned records = static_cast<unsigned>((data.size() + 127) / 128);
   const unsigned blocksNeeded = (records + 7) / 8;
   const unsigned extentsNeeded = std::max(1u, (blocksNeeded + 15) / 16);

   // what the file occupies now (it is replaced)
   unsigned ownBlocks = 0, ownEntries = 0;
   std::vector<bool> used(blocks_, false);
   for (unsigned b = 0; b < kDirBlocks; ++b) used[b] = true;
   unsigned freeEntries = 0;
   for (int i = 0; i < kDirEntries; ++i) {
      const uint8_t* e = dirEntry(i, false);
      if (!e) { error = "Damaged directory"; return false; }
      if (e[0] == 0xE5 || e[0] > 15) { ++freeEntries; continue; }
      const bool own = e[0] == user && entryName(e) == name;
      if (own) ++ownEntries;
      for (int k = 16; k < 32; ++k) {
         if (e[k] && e[k] < blocks_) {
            if (own) ++ownBlocks; else used[e[k]] = true;
         }
      }
   }
   unsigned freeBlocks = static_cast<unsigned>(std::count(used.begin(), used.end(), false));
   if (freeEntries + ownEntries < extentsNeeded) { error = "Directory full"; return false; }
   if (freeBlocks < blocksNeeded) { error = "Disc full"; return false; }
   (void)ownBlocks;

   remove(user, name);

   std::vector<unsigned> allocated;
   for (unsigned b = kDirBlocks; b < blocks_ && allocated.size() < blocksNeeded; ++b) if (!used[b]) allocated.push_back(b);

   // content
   for (unsigned n = 0; n < allocated.size(); ++n) {
      for (int half = 0; half < 2; ++half) {
         uint8_t* sec = blockPtr(allocated[n], half, true);
         if (!sec) { error = "Damaged disc"; return false; }
         const size_t off = (static_cast<size_t>(n) * 2 + half) * 512;
         memset(sec, 0x1A, 512);
         if (off < data.size()) memcpy(sec, data.data() + off, std::min<size_t>(512, data.size() - off));
      }
   }
   // directory entries
   unsigned nextBlock = 0;
   for (unsigned ex = 0; ex < extentsNeeded; ++ex) {
      int slot = -1;
      for (int i = 0; i < kDirEntries; ++i) {
         const uint8_t* e = dirEntry(i, false);
         if (e[0] == 0xE5 || e[0] > 15) { slot = i; break; }
      }
      uint8_t* e = dirEntry(slot, true);
      memset(e, 0, 32);
      e[0] = static_cast<uint8_t>(user);
      setEntryName(e, name);
      e[12] = static_cast<uint8_t>(ex & 31);
      e[14] = static_cast<uint8_t>(ex >> 5);
      e[15] = static_cast<uint8_t>(std::min<unsigned>(128, records > ex * 128 ? records - ex * 128 : 0));
      for (int k = 0; k < 16 && nextBlock < allocated.size(); ++k) e[16 + k] = static_cast<uint8_t>(allocated[nextBlock++]);
   }
   d_->altered = true;
   return true;
}

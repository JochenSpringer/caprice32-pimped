// CP/M (AMSDOS) file system on the disk image of an emulated drive: lists, reads, writes and deletes files directly
// in the sector data (used by the disc editor). Handles the standard single-sided formats: DATA (sector IDs &C1..),
// SYSTEM (&41.., two reserved tracks) and IBM (&01.., one reserved track) with 512 byte sectors and 1K blocks.
#ifndef DSK_FS_H
#define DSK_FS_H

#include <cstdint>
#include <string>
#include <vector>
#include "disk.h"

struct DskEntry {
   int user = 0;
   std::string name;          // "NAME.EXT" as stored (upper case, no padding)
   unsigned records = 0;      // size in 128 byte records
   unsigned sizeK = 0;        // size rounded up to K
   bool readOnly = false;
   bool system = false;       // hidden ("$SYS") file
   bool archived = false;
   std::string type;          // "BASIC", "Binary", "Unknown ASCII/Binary" ...
};

class DskFs {
 public:
   explicit DskFs(t_drive* drive);
   bool valid() const { return valid_; }
   std::string formatName() const;                 // e.g. "DATA (SS 40)"
   unsigned freeK() const;
   std::vector<DskEntry> list(bool showSystem) const;
   bool read(int user, const std::string& name, std::vector<uint8_t>& out) const;   // raw content (records of 128 bytes)
   bool write(int user, const std::string& name, const std::vector<uint8_t>& data, std::string& error);
   bool remove(int user, const std::string& name);
   bool rename(int user, const std::string& from, const std::string& to, std::string& error);

   // AMSDOS header (128 bytes in front of the data)
   static bool hasHeader(const std::vector<uint8_t>& data);
   static std::vector<uint8_t> makeHeader(const std::string& name, int type, unsigned load, unsigned entry, unsigned length);
   // File name of a PC file as 8.3 CP/M name (upper case, invalid characters replaced)
   static std::string cpmName(const std::string& pcName);

 private:
   t_drive* d_;
   bool valid_ = false;
   int side_ = 0, reserved_ = 0, minId_ = 0, spt_ = 0, secSize_ = 512;
   unsigned blocks_ = 0;
   uint8_t* sectorPtr(int logical, bool write) const;   // logical sector counted from the first non-reserved track
   uint8_t* blockPtr(unsigned block, int half, bool write) const;
   uint8_t* dirEntry(int i, bool write) const;
   static const int kDirEntries = 64;
};

#endif

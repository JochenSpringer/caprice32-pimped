#include "filedialog.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

#ifdef WINDOWS
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#endif

namespace {

std::map<std::string, std::string>& dirs() {
  static std::map<std::string, std::string> d;
  return d;
}

bool& loaded() { static bool l = false; return l; }

std::string storage_file() {
#ifdef WINDOWS
  const char* base = getenv("APPDATA");
  std::string dir = base ? std::string(base) : std::string(".");
  return dir + "\\cap32-lastdirs.txt";
#else
  const char* xdg = getenv("XDG_CONFIG_HOME");
  const char* home = getenv("HOME");
  std::string dir = xdg ? std::string(xdg) : (home ? std::string(home) + "/.config" : std::string("."));
  return dir + "/cap32-lastdirs.txt";
#endif
}

void load() {
  if (loaded()) return;
  loaded() = true;
  std::ifstream in(storage_file());
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    dirs()[line.substr(0, eq)] = line.substr(eq + 1);
  }
}

void save() {
  std::string file = storage_file();
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
  std::ofstream out(file);
  for (const auto& d : dirs()) out << d.first << "=" << d.second << "\n";
}

#ifndef WINDOWS
std::string shell_quote(const std::string& s) {
  std::string r = "'";
  for (char c : s) {
    if (c == '\'') r += "'\\''"; else r += c;
  }
  return r + "'";
}

bool have_command(const char* name) {
  std::string cmd = std::string("command -v ") + name + " >/dev/null 2>&1";
  return system(cmd.c_str()) == 0;
}

std::string run(const std::string& cmd) {
  std::string result;
  FILE* p = popen(cmd.c_str(), "r");
  if (!p) return result;
  char buf[512];
  while (fgets(buf, sizeof(buf), p)) result += buf;
  pclose(p);
  while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) result.pop_back();
  return result;
}
#endif

} // namespace

std::string filedialog_dir(const std::string& kind, const std::string& default_dir) {
  load();
  auto it = dirs().find(kind);
  if (it != dirs().end()) {
    std::error_code ec;
    if (std::filesystem::is_directory(it->second, ec)) return it->second;
  }
  return default_dir;
}

void filedialog_set_dir(const std::string& kind, const std::string& dir_or_file) {
  load();
  std::error_code ec;
  std::filesystem::path p(dir_or_file);
  if (!std::filesystem::is_directory(p, ec)) p = p.parent_path();
  if (p.empty() || !std::filesystem::is_directory(p, ec)) return;
  std::string d = p.string();
  if (dirs()[kind] == d) return;
  dirs()[kind] = d;
  save();
}

std::string filedialog_resolve(const std::string& dir, const std::string& name) {
  if (name.empty()) return name;
  std::error_code ec;
  if (std::filesystem::path(name).is_absolute()) return name;
  return dir + "/" + name;
}

std::string filedialog_pick(const std::string& kind, const std::string& title, const std::string& filter_name,
                            const std::string& filter_patterns, bool& available, const std::string& default_dir, FileDialogMode mode) {
  available = true;
  std::string start = filedialog_dir(kind, default_dir);
  std::string result;
#ifdef WINDOWS
  char file[MAX_PATH] = "";
  // filter: "name\0patterns\0All files\0*.*\0\0"
  std::string filter = filter_name + " (" + filter_patterns + ")";
  filter.push_back('\0');
  filter += filter_patterns;
  filter.push_back('\0');
  filter += "All files (*.*)";
  filter.push_back('\0');
  filter += "*.*";
  filter.push_back('\0');
  if (mode == FileDialogMode::FOLDER) {
    char path[MAX_PATH] = "";
    BROWSEINFOA bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.lpszTitle = title.c_str();
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST pidl = SHBrowseForFolderA(&bi);
    if (pidl) {
      if (SHGetPathFromIDListA(pidl, path)) result = path;
      CoTaskMemFree(pidl);
    }
    if (!result.empty()) filedialog_set_dir(kind, result);
    return result;
  }
  OPENFILENAMEA ofn;
  ZeroMemory(&ofn, sizeof(ofn));
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = nullptr;
  ofn.lpstrFilter = filter.c_str();
  ofn.lpstrFile = file;
  ofn.nMaxFile = MAX_PATH;
  ofn.lpstrTitle = title.c_str();
  std::string dir = start;
  for (auto& c : dir) if (c == '/') c = '\\';
  ofn.lpstrInitialDir = dir.empty() ? nullptr : dir.c_str();
  if (mode == FileDialogMode::SAVE) {
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER | OFN_OVERWRITEPROMPT;
    if (GetSaveFileNameA(&ofn)) result = file;
  } else {
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (GetOpenFileNameA(&ofn)) result = file;
  }
#else
  static int tool = -1; // 0 none, 1 zenity, 2 kdialog, 3 osascript (macOS)
#ifdef __APPLE__
  if (tool < 0) tool = 3;
#endif
  if (tool < 0) tool = have_command("zenity") ? 1 : (have_command("kdialog") ? 2 : 0);
  if (tool == 0) { available = false; return ""; }
  if (tool == 3) {
    auto q = [](const std::string& in) { std::string o; for (char c : in) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o; };
    std::string loc = start.empty() ? "" : " default location POSIX file \"" + q(start) + "\"";
    std::string as;
    if (mode == FileDialogMode::SAVE) as = "POSIX path of (choose file name with prompt \"" + q(title) + "\"" + loc + ")";
    else if (mode == FileDialogMode::FOLDER) as = "POSIX path of (choose folder with prompt \"" + q(title) + "\"" + loc + ")";
    else as = "POSIX path of (choose file with prompt \"" + q(title) + "\"" + loc + ")";
    result = run("osascript -e " + shell_quote(as) + " 2>/dev/null");
    if (!result.empty()) filedialog_set_dir(kind, result);
    return result;
  }
  std::string dir = start;
  if (!dir.empty() && dir.back() != '/') dir += '/';
  if (tool == 1) {
    std::string patterns = filter_patterns;
    for (auto& c : patterns) if (c == ';') c = ' ';
    std::string cmd = "zenity --file-selection --title=" + shell_quote(title);
    if (mode == FileDialogMode::SAVE) cmd += " --save --confirm-overwrite";
    if (mode == FileDialogMode::FOLDER) cmd += " --directory";
    if (!dir.empty()) cmd += " --filename=" + shell_quote(dir);
    if (mode != FileDialogMode::FOLDER) {
      cmd += " --file-filter=" + shell_quote(filter_name + " | " + patterns);
      cmd += " --file-filter='All files | *'";
    }
    cmd += " 2>/dev/null";
    result = run(cmd);
  } else {
    std::string patterns = filter_patterns;
    for (auto& c : patterns) if (c == ';') c = ' ';
    const char* verb = mode == FileDialogMode::SAVE ? " --getsavefilename " : (mode == FileDialogMode::FOLDER ? " --getexistingdirectory " : " --getopenfilename ");
    std::string cmd = "kdialog --title " + shell_quote(title) + verb + shell_quote(dir.empty() ? "." : dir) +
                      " " + shell_quote(patterns + "|" + filter_name + "\n*|All files") + " 2>/dev/null";
    result = run(cmd);
  }
#endif
  if (!result.empty()) filedialog_set_dir(kind, result);
  return result;
}

// Without this Windows scales the whole program on high-DPI screens (125 % ...), which makes the windows blurry
void windows_set_dpi_aware() {
#ifdef WINDOWS
  HMODULE user32 = LoadLibraryA("user32.dll");
  if (!user32) return;
  typedef BOOL (WINAPI *SetCtxFn)(HANDLE);
  SetCtxFn setCtx = reinterpret_cast<SetCtxFn>(reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")));
  // -4 = DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
  if (setCtx && setCtx(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)))) return;
  typedef BOOL (WINAPI *SetAwareFn)(void);
  SetAwareFn setAware = reinterpret_cast<SetAwareFn>(reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDPIAware")));
  if (setAware) setAware();
#endif
}

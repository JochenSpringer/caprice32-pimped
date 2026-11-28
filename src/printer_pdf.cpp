#include "printer_pdf.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

extern "C" {
#include "pe/driver.h"
#include "pe/pe.h"
}

namespace {

std::mutex g_mutex;
std::thread g_worker;
std::atomic<bool> g_run{false};
std::atomic<bool> g_active{false};

pe_job* g_job = nullptr;
const pe_driver* g_drv = nullptr;
pe_paper g_paper = PE_PAPER_A4;
std::string g_dir;
std::string g_last;
int g_idle_ms = 5000;
unsigned char g_prev = 0;
std::chrono::steady_clock::time_point g_last_data;
std::vector<std::uint8_t> g_pending;

// g_mutex must be held
void flush_pending_locked() {
   if (g_job && !g_pending.empty()) {
      pe_job_write(g_job, g_pending.data(), g_pending.size());
      g_pending.clear();
   }
}

// g_mutex must be held
int close_job_locked() {
   int pages = 0;
   if (g_job) {
      flush_pending_locked();
      pages = pe_job_finish(g_job);
      g_job = nullptr;
   }
   return pages;
}

// g_mutex must be held
bool open_job_locked() {
   char path[600];
   if (!pe_timestamp_path(path, sizeof(path), g_dir.c_str(), "CPC")) {
      std::cerr << "PDF printer: output path too long: " << g_dir << std::endl;
      return false;
   }
   pe_config pc;
   pe_config_init(&pc, g_paper);
   pc.compress = 1;
   g_job = pe_job_create(g_drv, &pc, path);
   if (!g_job) {
      std::cerr << "PDF printer: cannot create " << path << std::endl;
      return false;
   }
   g_last = path;
   return true;
}

void worker() {
   while (g_run) {
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
      std::lock_guard<std::mutex> lock(g_mutex);
      if (g_job) {
         flush_pending_locked();
         auto idle = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_last_data).count();
         if (idle >= g_idle_ms) {
            close_job_locked();
         }
      }
   }
}

} // namespace

int pdfprinter_model_count() {
   int n = 0;
   for (const pe_driver* const* d = pe_drivers(); d && *d; ++d) {
      ++n;
   }
   return n;
}

const char* pdfprinter_model_id(int index) {
   return pe_drivers()[index]->id;
}

const char* pdfprinter_model_name(int index) {
   return pe_drivers()[index]->name;
}

namespace {
const struct { const char* id; const char* name; } g_papers[] = {
   { "a4", "A4 single sheet" },
   { "fanfold", "Fanfold 12\"x240 mm" },
   { "green", "Fanfold, green bars" },
};
}

int pdfprinter_paper_count() {
   return static_cast<int>(sizeof(g_papers) / sizeof(g_papers[0]));
}

const char* pdfprinter_paper_id(int index) {
   return g_papers[index].id;
}

const char* pdfprinter_paper_name(int index) {
   return g_papers[index].name;
}

bool pdfprinter_start(const t_pdfprinter_config& cfg) {
   pdfprinter_stop();
   const pe_driver* drv = pe_driver_find(cfg.model.c_str());
   if (!drv) {
      std::cerr << "PDF printer: unknown printer model '" << cfg.model << "' (p6, eplq, lq800, fx80, kxp2023, lc24, nlq401, nlq401d)" << std::endl;
      return false;
   }
   pe_paper paper;
   if (cfg.paper == "a4") {
      paper = PE_PAPER_A4;
   } else if (cfg.paper == "fanfold") {
      paper = PE_PAPER_A4_ENDLOS;
   } else if (cfg.paper == "green") {
      paper = PE_PAPER_A4_ENDLOS_GRUEN;
   } else {
      std::cerr << "PDF printer: unknown paper '" << cfg.paper << "' (a4, fanfold, green)" << std::endl;
      return false;
   }
   std::error_code ec;
   std::filesystem::create_directories(cfg.dir.empty() ? "." : cfg.dir, ec);
   {
      std::lock_guard<std::mutex> lock(g_mutex);
      g_drv = drv;
      g_paper = paper;
      g_dir = cfg.dir.empty() ? "." : cfg.dir;
      g_idle_ms = (cfg.idle_s < 2 ? 2 : (cfg.idle_s > 3600 ? 3600 : cfg.idle_s)) * 1000;
      g_prev = 0;
      g_pending.clear();
   }
   g_run = true;
   g_worker = std::thread(worker);
   g_active = true;
   return true;
}

void pdfprinter_stop() {
   if (g_worker.joinable()) {
      g_run = false;
      g_worker.join();
   }
   std::lock_guard<std::mutex> lock(g_mutex);
   close_job_locked();
   g_active = false;
}

bool pdfprinter_active() {
   return g_active;
}

bool pdfprinter_port_write(unsigned char val, bool bit8) {
   std::lock_guard<std::mutex> lock(g_mutex);
   const bool strobe = (val & 0x80) != 0 && (g_prev & 0x80) == 0;
   g_prev = val;
   if (!strobe) {
      return false;
   }
   if (!g_job && !open_job_locked()) {
      return false;
   }
   g_pending.push_back(static_cast<std::uint8_t>((val & 0x7F) | (bit8 ? 0x80 : 0)));
   g_last_data = std::chrono::steady_clock::now();
   if (g_pending.size() >= 256) {
      flush_pending_locked();
   }
   return true;
}

std::string pdfprinter_last_file() {
   std::lock_guard<std::mutex> lock(g_mutex);
   return g_last;
}

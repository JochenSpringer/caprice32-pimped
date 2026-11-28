/* PDF printer emulation for Caprice32.
 *
 * Renders the data stream sent to the CPC printer port into PDF files with the "pe" printer engine
 * (the same engine as in the Hatari and WinApe projects). One print job = one PDF file
 * "CPC_YYYYMMDD_HHMMSS.pdf"; a job ends after a configurable number of idle seconds, when the
 * emulator stops the printer, or on exit.
 */
#ifndef PRINTER_PDF_H
#define PRINTER_PDF_H

#include <string>

struct t_pdfprinter_config {
   std::string model = "p6";    // p6, eplq, lq800, fx80, kxp2023, lc24, nlq401, nlq401d
   std::string paper = "a4";    // a4 (single sheet), fanfold (tractor paper), green (green bar tractor paper)
   std::string dir = ".";       // output folder (created if missing)
   int idle_s = 5;              // seconds without data until a job (= one PDF file) ends (2..3600)
};

// Start the PDF printer. Returns false if the configuration is unusable (unknown model or paper).
bool pdfprinter_start(const t_pdfprinter_config& cfg);
// Finish an open job and stop the PDF printer.
void pdfprinter_stop();
bool pdfprinter_active();
// Value written to the CPC printer port (&EFxx). The data byte (bits 0-6) is taken on the rising edge of bit 7 (strobe).
bool pdfprinter_port_write(unsigned char val, bool bit8 = false);   // bit8: 8th data bit (8-bit printer hardware mod)
// Lists for the settings dialog: printer models (id as used in cap32.cfg, display name) and paper types.
int pdfprinter_model_count();
const char* pdfprinter_model_id(int index);
const char* pdfprinter_model_name(int index);
int pdfprinter_paper_count();
const char* pdfprinter_paper_id(int index);    // a4, fanfold, green
const char* pdfprinter_paper_name(int index);

// Path of the PDF file of the current or last job (empty if none yet).
std::string pdfprinter_last_file();

#endif

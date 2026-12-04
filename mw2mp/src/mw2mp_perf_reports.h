// Anonymous performance reports, opt in (mw2mp_perf_reports.cpp, PRIVACY.md). Plain types only: the .cpp includes
// switch.h, whose typedefs collide with rex's headers.
#pragma once

#include <string>

namespace mw2mp::perf_reports {

// Starts the reporter's thread when `on`; `log` prints one line to the rex log, from the reporter's thread.
void Start(bool on, void (*log)(const char* text));

// Whether the installer's answer (perf_reports.txt beside the program, first word "yes") turns the reports on.
bool InstallerSaidYes(const std::string& folder);

}  // namespace mw2mp::perf_reports

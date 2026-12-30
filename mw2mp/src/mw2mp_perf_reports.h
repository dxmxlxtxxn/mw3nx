// Anonymous performance reports, opt in (mw2mp_perf_reports.cpp, PRIVACY.md). Plain types only: the .cpp includes
// switch.h, whose typedefs collide with rex's headers.
#pragma once

#include <string>

namespace mw2mp::perf_reports {

// Starts the reporter's thread when `on`; `log` prints one line to the rex log, from the reporter's thread.
void Start(bool on, void (*log)(const char* text));

// Whether the installer's answer (perf_reports.txt beside the program, first word "yes") turns the reports on.
bool InstallerSaidYes(const std::string& folder);

// One event line ("ev=turnstile;..."): a freeze the game's own diagnostics caught. Queued at once with the version,
// the game, the level and the run (and sent soon, from the reporter's thread); at most a few per run. Nothing when the
// reports are off. Any thread; `fields` is key=value pairs joined by ';', without the common ones.
void Event(const char* fields);

// Whether the reports are on (the reporter's thread started).
bool On();

// A level's pipeline list (the native renderer's pipelines/<map>.bin, `records` entries) was written for a level the
// NSP ships no list for. The reporter's thread compresses it and queues it (ev=plist) when it grew enough since the
// last one sent. Any thread; cheap (a copy of the two strings).
void ListWritten(const std::string& map, const std::string& path, size_t records);

// A name for a report: letters, digits and '_' only, at most `max` characters ("Main XThread (F8000..." -> "MainXThread").
std::string CleanName(const std::string& name, size_t max = 16);

}  // namespace mw2mp::perf_reports

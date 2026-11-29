#pragma once
#include "settings.h"

// Creates or removes the Windows Task Scheduler entry that runs "TavrynexoDriverUpdater.exe --auto".
bool ApplySchedule(const Settings& s);

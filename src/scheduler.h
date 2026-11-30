#pragma once
#include "models.h"
#include "settings.h"

// Creates / updates / removes the Task Scheduler entry "Tavrynexo Driver Updater" through the Task Scheduler COM API.
// The task runs `TavrynexoDriverUpdater.exe --auto` elevated, in the signed-in user's session (so it can show a notification),
// starts missed runs as soon as possible, and only runs when a network is available.
// Returns false and fills `error` (HRESULT text) on failure. Needs COM initialised on the calling thread.
bool ApplySchedule(const Settings& s, std::wstring& error);

SchedulerStatus QuerySchedule();

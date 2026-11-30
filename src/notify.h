#pragma once
#include "common.h"

// Shows a Windows notification (tray balloon / toast) from the headless --auto run and waits a few seconds for a click.
// Clicking it opens the application. Must be called from a thread that can pump messages.
void ShowNotification(const std::wstring& title, const std::wstring& text);

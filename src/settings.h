#pragma once
#include "common.h"
#include "i18n.h"

struct Settings {
    Lang lang = Lang::English;
    bool schedEnabled = false;
    int schedFreq = 1;     // 0 = daily, 1 = weekly, 2 = monthly
    int schedHour = 3;     // 0..23
    int autoAction = 0;    // scheduled run: 0 = scan & notify only, 1 = scan & install
    std::wstring catalogUrl;   // optional HTTPS URL (or local path) of a driver catalog JSON; edited in settings.ini

    void Load();
    void Save() const;
};

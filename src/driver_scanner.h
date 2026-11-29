#pragma once
#include "models.h"

// Enumerates present devices with SetupAPI and reads their installed driver details.
// `progress` is called with a value in [0,1].
std::vector<InstalledDriver> ScanInstalledDrivers(const std::function<void(float)>& progress);

// Problem codes that relate to drivers (ignores disabled / not present / safe-removal states).
bool IsDriverProblem(unsigned problemCode);

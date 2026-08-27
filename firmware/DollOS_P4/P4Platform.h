#pragma once

#include "DollPanel.h"

extern DollPanel display; // The single CrowPanel display/touch device shared by the UI layer.

bool p4PlatformBegin(); // Powers the touch rail and starts the MIPI panel, backlight, and GT911.

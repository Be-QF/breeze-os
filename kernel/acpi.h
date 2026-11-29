#pragma once

#include "types.h"

namespace acpi {

bool init();
bool available();
bool shutdown();
void fallback_shutdown();
bool reset();

}  // namespace acpi

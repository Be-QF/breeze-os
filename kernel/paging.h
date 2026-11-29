#pragma once

#include "types.h"

namespace paging {

void init();
bool enabled();
u32 mapped_megabytes();

}  // namespace paging

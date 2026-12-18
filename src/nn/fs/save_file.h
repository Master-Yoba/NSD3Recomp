// Replace one ordinary profile save file after the complete payload has been written
// and closed. This is not an account/profile/hero transaction or a power-loss guarantee.
#pragma once

bool d3_write_profile_save(const char * path, const void * data, int size);

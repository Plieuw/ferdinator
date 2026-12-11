// Shim so the CE FT812 helper (FT812.cpp, copied in at build time) compiles
// without the whole CE display system: it only ever asks `display` for the
// driver.
#ifndef FERD_DISPLAY_SHIM_H_
#define FERD_DISPLAY_SHIM_H_

#include "DisplayDriver.h"

struct FerdDisplayShim
{
    DisplayDriver* driver = nullptr;
    DisplayDriver* getDisplayDriver() { return driver; }
};

extern FerdDisplayShim display;

#endif

#ifndef SURF_WEBKIT_LOADER_H
#define SURF_WEBKIT_LOADER_H

#include "webkit_impl.h"

#define SURF_LOADER_INTERNAL __attribute__((visibility("hidden")))

SURF_LOADER_INTERNAL const SurfBridgeVtable *surf_ensure_vtable(void);

#endif

#ifndef ENGINE_LOADER_H
#define ENGINE_LOADER_H

#include "engine_vtable.h"

#define ENGINE_LOADER_INTERNAL __attribute__((visibility("hidden")))

ENGINE_LOADER_INTERNAL const EngineVtable *engine_active_vtable(void);

#endif

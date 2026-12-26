// Registers the core as a module of the engine. A plain C++ build leaves this file empty.
#if defined(OPENPLAY_ENGINE_MODULE) && OPENPLAY_ENGINE_MODULE

#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, OpenPlayCore)

#endif

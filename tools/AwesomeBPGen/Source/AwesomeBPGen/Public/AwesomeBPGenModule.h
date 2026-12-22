#pragma once

#include "Modules/ModuleManager.h"

class FAwesomeBPGenModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FDiffusePBRGeneratorEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void RegisterMenus();
	void UnregisterMenus();

	FDelegateHandle ContentBrowserDelegateHandle;
};

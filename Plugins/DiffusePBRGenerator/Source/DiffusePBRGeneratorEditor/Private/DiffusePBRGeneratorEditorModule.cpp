#include "DiffusePBRGeneratorEditorModule.h"

#include "DiffusePBRProcessor.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "DiffusePBRGeneratorEditor"

void FDiffusePBRGeneratorEditorModule::StartupModule()
{
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FDiffusePBRGeneratorEditorModule::RegisterMenus));
}

void FDiffusePBRGeneratorEditorModule::ShutdownModule()
{
	UnregisterMenus();
}

void FDiffusePBRGeneratorEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	UToolMenu* TextureMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu.Texture");
	if (!TextureMenu)
	{
		return;
	}

	FToolMenuSection& Section = TextureMenu->FindOrAddSection("DiffusePBRGenerator");
	Section.Label = LOCTEXT("DiffusePBRSectionLabel", "Diffuse PBR Generator");

	FToolUIAction GenerateAction;
	GenerateAction.ExecuteAction = FToolMenuExecuteAction::CreateStatic(&FDiffusePBRProcessor::GenerateFromContentBrowserContext);

	Section.AddMenuEntry(
		"GeneratePBRFromDiffuse",
		LOCTEXT("GeneratePBRFromDiffuse", "Generate PBR Maps From Diffuse"),
		LOCTEXT("GeneratePBRFromDiffuseTooltip", "Create Normal, Roughness, and AO from diffuse with skin micro-detail. Select SM/SKM with the diffuse, or pick a mesh in the dialog."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.Texture2D"),
		GenerateAction
	);
}

void FDiffusePBRGeneratorEditorModule::UnregisterMenus()
{
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FDiffusePBRGeneratorEditorModule, DiffusePBRGeneratorEditor)

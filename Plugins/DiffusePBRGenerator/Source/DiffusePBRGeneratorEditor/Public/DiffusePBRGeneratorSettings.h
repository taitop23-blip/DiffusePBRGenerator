#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "DiffusePBRGeneratorSettings.generated.h"

UCLASS(Config = Editor, DefaultConfig, meta = (DisplayName = "Diffuse PBR Generator"))
class DIFFUSEPBRGENERATOREDITOR_API UDiffusePBRGeneratorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UDiffusePBRGeneratorSettings();

	UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "0.5", ClampMax = "12.0"))
	float NormalStrength = 6.0f;

	UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "0", ClampMax = "16"))
	int32 NormalSmoothRadius = 0;

	UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float NormalMaxSlope = 0.75f;

	UPROPERTY(Config, EditAnywhere, Category = "Skin Micro Detail", meta = (DisplayName = "Enhance Skin Micro Detail"))
	bool bEnhanceSkinMicroDetail = true;

	UPROPERTY(Config, EditAnywhere, Category = "Skin Micro Detail", meta = (ClampMin = "0.5", ClampMax = "10.0", DisplayName = "Micro Detail Strength"))
	float MicroDetailStrength = 3.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Skin Micro Detail", meta = (ClampMin = "2", ClampMax = "32", DisplayName = "Macro Blur Radius"))
	int32 MicroDetailMacroBlurRadius = 10;

	UPROPERTY(Config, EditAnywhere, Category = "Skin Micro Detail", meta = (ClampMin = "0", ClampMax = "8", DisplayName = "Fine Blur Radius"))
	int32 MicroDetailFineBlurRadius = 2;

	UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RoughnessBase = 0.55f;

	UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RoughnessMin = 0.55f;

	UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RoughnessMax = 0.98f;

	UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RoughnessDetailAmount = 0.38f;

	UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float AmbientOcclusionStrength = 1.35f;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake", meta = (DisplayName = "Use Mesh Geometry When Available"))
	bool bUseMeshGeometryWhenAvailable = true;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake", meta = (AllowedClasses = "/Script/Engine.StaticMesh,/Script/Engine.SkeletalMesh", DisplayName = "Default Bake Mesh"))
	FSoftObjectPath DefaultBakeMesh;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake", meta = (DisplayName = "Prompt For Mesh When Not Selected"))
	bool bPromptForMeshWhenNotSelected = true;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake", meta = (DisplayName = "Cancel If Mesh Selection Is Cancelled"))
	bool bCancelIfMeshSelectionCancelled = true;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake", meta = (ClampMin = "0.0", ClampMax = "1.0", DisplayName = "Skin Micro Detail Blend (With Mesh)"))
	float DiffuseDetailBlend = 0.35f;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake", meta = (DisplayName = "Use Micro Detail Only With Mesh"))
	bool bUseMicroDetailOnlyWithMesh = true;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake", meta = (ClampMin = "1.0", ClampMax = "3.0", DisplayName = "Mesh AO Contrast"))
	float MeshAmbientOcclusionContrast = 1.45f;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake", meta = (ClampMin = "0.0", ClampMax = "0.3", DisplayName = "Mesh AO Min Brightness"))
	float MeshAmbientOcclusionMin = 0.06f;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake")
	bool bPreferMeshAmbientOcclusion = true;

	UPROPERTY(Config, EditAnywhere, Category = "Mesh Bake", meta = (ClampMin = "0", ClampMax = "3"))
	int32 MeshUVChannel = 0;

	UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "256", ClampMax = "4096"))
	int32 MaxProcessingResolution = 2048;

	UPROPERTY(Config, EditAnywhere, Category = "Generation")
	bool bAutoSaveGeneratedAssets = true;

	UPROPERTY(Config, EditAnywhere, Category = "Generation")
	bool bOverwriteExistingMaps = true;

	UPROPERTY(Config, EditAnywhere, Category = "Generation")
	bool bAutoAssignMaterialInstances = true;

	UPROPERTY(Config, EditAnywhere, Category = "Naming")
	bool bUseChannelPrefixNaming = true;

	UPROPERTY(Config, EditAnywhere, Category = "Naming")
	FString NormalSuffix = TEXT("_Normal");

	UPROPERTY(Config, EditAnywhere, Category = "Naming")
	FString RoughnessSuffix = TEXT("_Roughness");

	UPROPERTY(Config, EditAnywhere, Category = "Naming")
	FString AmbientOcclusionSuffix = TEXT("_AmbientOcclusion");

	virtual FName GetCategoryName() const override;
};

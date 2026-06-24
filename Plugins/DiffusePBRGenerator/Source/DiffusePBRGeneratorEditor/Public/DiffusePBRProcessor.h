#pragma once

#include "CoreMinimal.h"

class UTexture2D;
class UDiffusePBRGeneratorSettings;

struct FDiffusePBRGenerationResult
{
	bool bSuccess = false;
	FString NormalAssetPath;
	FString RoughnessAssetPath;
	FString AmbientOcclusionAssetPath;
	FString ErrorMessage;
};

struct FDiffusePBROutputNames
{
	FString Normal;
	FString Roughness;
	FString AmbientOcclusion;
};

class FDiffusePBRProcessor
{
public:
	static FDiffusePBRGenerationResult GeneratePBRMaps(UTexture2D* DiffuseTexture, const UDiffusePBRGeneratorSettings* Settings = nullptr, const TArray<FSoftObjectPath>& SelectedMeshes = TArray<FSoftObjectPath>());
	static void GenerateFromContentBrowserContext(const struct FToolMenuContext& Context);

private:
	static void GeneratePBRMapsDeferred(TArray<FSoftObjectPath> DiffuseTexturePaths, TArray<FSoftObjectPath> SelectedMeshes);
	static FDiffusePBROutputNames ResolveOutputNames(const FString& DiffuseTextureName, const UDiffusePBRGeneratorSettings& Settings);
	static bool EnsureBakeMeshSelected(TArray<FSoftObjectPath>& InOutMeshPaths);
	static UObject* ResolveBakeMesh(const TArray<FSoftObjectPath>& SelectedMeshes);
	static bool ReadDiffusePixels(UTexture2D* DiffuseTexture, int32 MaxResolution, TArray<FColor>& OutPixels, int32& OutWidth, int32& OutHeight, FString& OutError);
	static void DownsamplePixels(const TArray<FColor>& SourcePixels, int32 SourceWidth, int32 SourceHeight, int32 TargetMaxResolution, TArray<FColor>& OutPixels, int32& OutWidth, int32& OutHeight);
	static void BuildHeightMap(const TArray<FColor>& Pixels, int32 Width, int32 HeightSize, TArray<float>& OutHeight);
	static void BuildMicroOnlyHeightMap(const TArray<float>& BaseHeight, int32 Width, int32 HeightSize, const UDiffusePBRGeneratorSettings& Settings, TArray<float>& OutMicroHeight);
	static void EnhanceHeightMapMicroDetail(TArray<float>& InOutHeight, int32 Width, int32 HeightSize, const UDiffusePBRGeneratorSettings& Settings);
	static void ApplyAmbientOcclusionContrast(TArray<FColor>& InOutPixels, float Contrast, float MinBrightness);
	static void GenerateNormalMap(const TArray<float>& HeightMap, int32 Width, int32 HeightSize, const UDiffusePBRGeneratorSettings& Settings, TArray<FColor>& OutPixels);
	static void GenerateRoughnessMap(const TArray<FColor>& Pixels, const TArray<float>& HeightMap, int32 Width, int32 HeightSize, const UDiffusePBRGeneratorSettings& Settings, TArray<FColor>& OutPixels);
	static void GenerateAmbientOcclusionMap(const TArray<float>& HeightMap, int32 Width, int32 HeightSize, float Strength, TArray<FColor>& OutPixels);
	static UTexture2D* CreateOrUpdateTextureAsset(const FString& PackagePath, const FString& AssetName, const TArray<FColor>& Pixels, int32 Width, int32 HeightSize, TextureCompressionSettings Compression, bool bSRGB, bool bOverwriteExisting, bool bAutoSave, FString& OutError);
	static void TryAssignMaterialInstances(const FString& PackagePath, UTexture2D* DiffuseTexture, UTexture2D* NormalTexture, UTexture2D* RoughnessTexture, UTexture2D* AmbientOcclusionTexture);
	static bool TrySetTextureParameter(class UMaterialInstanceConstant* MaterialInstance, FName ParameterName, UTexture2D* Texture);
	static void ShowGenerationNotification(int32 SuccessCount, const FString& LastError);
	static void BlurFloatMap(const TArray<float>& Source, int32 Width, int32 HeightSize, int32 Radius, TArray<float>& OutBlurred);
};

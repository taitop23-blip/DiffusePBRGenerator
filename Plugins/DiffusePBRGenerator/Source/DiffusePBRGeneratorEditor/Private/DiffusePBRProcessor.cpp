#include "DiffusePBRProcessor.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "ContentBrowserMenuContexts.h"
#include "DiffusePBRGeneratorSettings.h"
#include "Editor.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Framework/Notifications/NotificationManager.h"
#include "DiffusePBRMeshPicker.h"
#include "MeshPBRBaker.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "Misc/ScopedSlowTask.h"
#include "RenderingThread.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Widgets/Notifications/SNotificationList.h"

namespace DiffusePBRGeneratorPrivate
{
	static constexpr int32 MaxTextureDimension = 8192;
	static constexpr int64 MaxPixelCount = 4096LL * 4096LL;

	static float SampleHeight(const TArray<float>& Height, int32 Width, int32 HeightSize, int32 X, int32 Y)
	{
		X = FMath::Clamp(X, 0, Width - 1);
		Y = FMath::Clamp(Y, 0, HeightSize - 1);
		return Height[Y * Width + X];
	}

	static float SampleLuminance(const TArray<FColor>& Pixels, int32 Width, int32 HeightSize, int32 X, int32 Y)
	{
		X = FMath::Clamp(X, 0, Width - 1);
		Y = FMath::Clamp(Y, 0, HeightSize - 1);
		const FColor& Color = Pixels[Y * Width + X];
		return (0.2126f * Color.R + 0.7152f * Color.G + 0.0722f * Color.B) / 255.0f;
	}

	static FColor MakeGrayColor(uint8 Value)
	{
		return FColor(Value, Value, Value, 255);
	}
}

void FDiffusePBRProcessor::DownsamplePixels(
	const TArray<FColor>& SourcePixels,
	int32 SourceWidth,
	int32 SourceHeight,
	int32 TargetMaxResolution,
	TArray<FColor>& OutPixels,
	int32& OutWidth,
	int32& OutHeight)
{
	const int32 MaxDimension = FMath::Max(SourceWidth, SourceHeight);
	if (MaxDimension <= TargetMaxResolution)
	{
		OutPixels = SourcePixels;
		OutWidth = SourceWidth;
		OutHeight = SourceHeight;
		return;
	}

	const float Scale = static_cast<float>(TargetMaxResolution) / static_cast<float>(MaxDimension);
	OutWidth = FMath::Max(1, FMath::RoundToInt(SourceWidth * Scale));
	OutHeight = FMath::Max(1, FMath::RoundToInt(SourceHeight * Scale));
	OutPixels.SetNumUninitialized(OutWidth * OutHeight);

	for (int32 Y = 0; Y < OutHeight; ++Y)
	{
		for (int32 X = 0; X < OutWidth; ++X)
		{
			const float SourceX = (X + 0.5f) * SourceWidth / OutWidth - 0.5f;
			const float SourceY = (Y + 0.5f) * SourceHeight / OutHeight - 0.5f;
			const int32 X0 = FMath::Clamp(FMath::FloorToInt(SourceX), 0, SourceWidth - 1);
			const int32 Y0 = FMath::Clamp(FMath::FloorToInt(SourceY), 0, SourceHeight - 1);
			const int32 X1 = FMath::Min(X0 + 1, SourceWidth - 1);
			const int32 Y1 = FMath::Min(Y0 + 1, SourceHeight - 1);
			const float FracX = SourceX - X0;
			const float FracY = SourceY - Y0;

			const FColor C00 = SourcePixels[Y0 * SourceWidth + X0];
			const FColor C10 = SourcePixels[Y0 * SourceWidth + X1];
			const FColor C01 = SourcePixels[Y1 * SourceWidth + X0];
			const FColor C11 = SourcePixels[Y1 * SourceWidth + X1];

			auto LerpColor = [](const FColor& A, const FColor& B, float Alpha) -> FColor
			{
				return FLinearColor::LerpUsingHSV(FLinearColor(A), FLinearColor(B), Alpha).ToFColor(true);
			};

			const FColor Top = LerpColor(C00, C10, FracX);
			const FColor Bottom = LerpColor(C01, C11, FracX);
			OutPixels[Y * OutWidth + X] = LerpColor(Top, Bottom, FracY);
		}
	}
}

bool FDiffusePBRProcessor::ReadDiffusePixels(
	UTexture2D* DiffuseTexture,
	int32 MaxResolution,
	TArray<FColor>& OutPixels,
	int32& OutWidth,
	int32& OutHeight,
	FString& OutError)
{
	if (!DiffuseTexture)
	{
		OutError = TEXT("Diffuse texture is null.");
		return false;
	}

	DiffuseTexture->BlockOnAnyAsyncBuild();
	DiffuseTexture->WaitForStreaming();

	FTextureSource& Source = DiffuseTexture->Source;
	if (!Source.IsValid())
	{
		OutError = FString::Printf(TEXT("Texture '%s' has no valid source data."), *DiffuseTexture->GetName());
		return false;
	}

	const int32 SourceWidth = Source.GetSizeX();
	const int32 SourceHeight = Source.GetSizeY();
	if (SourceWidth <= 0 || SourceHeight <= 0
		|| SourceWidth > DiffusePBRGeneratorPrivate::MaxTextureDimension
		|| SourceHeight > DiffusePBRGeneratorPrivate::MaxTextureDimension)
	{
		OutError = TEXT("Diffuse texture has invalid dimensions.");
		return false;
	}

	const int64 PixelCount = static_cast<int64>(SourceWidth) * SourceHeight;
	if (PixelCount > DiffusePBRGeneratorPrivate::MaxPixelCount)
	{
		OutError = FString::Printf(
			TEXT("Texture '%s' is too large (%dx%d). Reduce import size or lower Max Processing Resolution."),
			*DiffuseTexture->GetName(),
			SourceWidth,
			SourceHeight);
		return false;
	}

	if (Source.GetFormat() != TSF_BGRA8)
	{
		OutError = FString::Printf(
			TEXT("Texture '%s' source format is not BGRA8. Reimport the diffuse as PNG/JPG."),
			*DiffuseTexture->GetName());
		return false;
	}

	const int64 ExpectedBytes = PixelCount * static_cast<int64>(sizeof(FColor));
	const int64 MipBytes = Source.CalcMipSize(0);
	if (MipBytes < ExpectedBytes)
	{
		OutError = FString::Printf(TEXT("Texture '%s' mip data size mismatch."), *DiffuseTexture->GetName());
		return false;
	}

	TArray<FColor> RawPixels;
	RawPixels.SetNumUninitialized(PixelCount);

	const uint8* MipData = Source.LockMipReadOnly(0);
	if (!MipData)
	{
		OutError = TEXT("Failed to read diffuse mip 0.");
		return false;
	}

	FMemory::Memcpy(RawPixels.GetData(), MipData, ExpectedBytes);
	Source.UnlockMip(0);

	DownsamplePixels(RawPixels, SourceWidth, SourceHeight, MaxResolution, OutPixels, OutWidth, OutHeight);
	return true;
}

void FDiffusePBRProcessor::BuildHeightMap(const TArray<FColor>& Pixels, int32 Width, int32 HeightSize, TArray<float>& OutHeight)
{
	OutHeight.SetNumUninitialized(Width * HeightSize);

	float MinValue = TNumericLimits<float>::Max();
	float MaxValue = TNumericLimits<float>::Lowest();

	for (int32 Index = 0; Index < Pixels.Num(); ++Index)
	{
		const FColor& Color = Pixels[Index];
		const float Luminance = (0.2126f * Color.R + 0.7152f * Color.G + 0.0722f * Color.B) / 255.0f;
		OutHeight[Index] = Luminance;
		MinValue = FMath::Min(MinValue, Luminance);
		MaxValue = FMath::Max(MaxValue, Luminance);
	}

	const float Range = FMath::Max(MaxValue - MinValue, KINDA_SMALL_NUMBER);
	for (float& Value : OutHeight)
	{
		Value = FMath::Pow((Value - MinValue) / Range, 0.82f);
	}
}

void FDiffusePBRProcessor::BuildMicroOnlyHeightMap(
	const TArray<float>& BaseHeight,
	int32 Width,
	int32 HeightSize,
	const UDiffusePBRGeneratorSettings& Settings,
	TArray<float>& OutMicroHeight)
{
	TArray<float> FineBlur;
	BlurFloatMap(BaseHeight, Width, HeightSize, Settings.MicroDetailFineBlurRadius, FineBlur);

	OutMicroHeight.SetNumUninitialized(BaseHeight.Num());
	for (int32 Index = 0; Index < BaseHeight.Num(); ++Index)
	{
		const float Micro = (BaseHeight[Index] - FineBlur[Index]) * Settings.MicroDetailStrength;
		OutMicroHeight[Index] = FMath::Clamp(0.5f + Micro, 0.0f, 1.0f);
	}
}

void FDiffusePBRProcessor::EnhanceHeightMapMicroDetail(
	TArray<float>& InOutHeight,
	int32 Width,
	int32 HeightSize,
	const UDiffusePBRGeneratorSettings& Settings)
{
	if (!Settings.bEnhanceSkinMicroDetail || InOutHeight.IsEmpty())
	{
		return;
	}

	TArray<float> MacroBlur;
	TArray<float> FineBlur;
	BlurFloatMap(InOutHeight, Width, HeightSize, Settings.MicroDetailMacroBlurRadius, MacroBlur);
	BlurFloatMap(InOutHeight, Width, HeightSize, Settings.MicroDetailFineBlurRadius, FineBlur);

	for (int32 Index = 0; Index < InOutHeight.Num(); ++Index)
	{
		const float Micro = InOutHeight[Index] - FineBlur[Index];
		const float Macro = MacroBlur[Index];
		InOutHeight[Index] = FMath::Clamp(Macro + Micro * Settings.MicroDetailStrength, 0.0f, 1.0f);
	}
}

void FDiffusePBRProcessor::BlurFloatMap(const TArray<float>& Source, int32 Width, int32 HeightSize, int32 Radius, TArray<float>& OutBlurred)
{
	OutBlurred = Source;
	if (Radius <= 0)
	{
		return;
	}

	TArray<float> Temp;
	Temp.SetNumUninitialized(Source.Num());

	const int32 KernelSize = Radius * 2 + 1;
	const float KernelScale = 1.0f / static_cast<float>(KernelSize);

	for (int32 Y = 0; Y < HeightSize; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			float Sum = 0.0f;
			for (int32 K = -Radius; K <= Radius; ++K)
			{
				Sum += DiffusePBRGeneratorPrivate::SampleHeight(Source, Width, HeightSize, X + K, Y);
			}
			Temp[Y * Width + X] = Sum * KernelScale;
		}
	}

	for (int32 Y = 0; Y < HeightSize; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			float Sum = 0.0f;
			for (int32 K = -Radius; K <= Radius; ++K)
			{
				Sum += DiffusePBRGeneratorPrivate::SampleHeight(Temp, Width, HeightSize, X, Y + K);
			}
			OutBlurred[Y * Width + X] = Sum * KernelScale;
		}
	}
}

void FDiffusePBRProcessor::GenerateNormalMap(
	const TArray<float>& HeightMap,
	int32 Width,
	int32 HeightSize,
	const UDiffusePBRGeneratorSettings& Settings,
	TArray<FColor>& OutPixels)
{
	TArray<float> SmoothedHeight;
	BlurFloatMap(HeightMap, Width, HeightSize, FMath::Max(0, Settings.NormalSmoothRadius), SmoothedHeight);

	OutPixels.SetNumUninitialized(Width * HeightSize);
	for (int32 Y = 0; Y < HeightSize; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const float TL = DiffusePBRGeneratorPrivate::SampleHeight(SmoothedHeight, Width, HeightSize, X - 1, Y - 1);
			const float T = DiffusePBRGeneratorPrivate::SampleHeight(SmoothedHeight, Width, HeightSize, X, Y - 1);
			const float TR = DiffusePBRGeneratorPrivate::SampleHeight(SmoothedHeight, Width, HeightSize, X + 1, Y - 1);
			const float L = DiffusePBRGeneratorPrivate::SampleHeight(SmoothedHeight, Width, HeightSize, X - 1, Y);
			const float R = DiffusePBRGeneratorPrivate::SampleHeight(SmoothedHeight, Width, HeightSize, X + 1, Y);
			const float BL = DiffusePBRGeneratorPrivate::SampleHeight(SmoothedHeight, Width, HeightSize, X - 1, Y + 1);
			const float B = DiffusePBRGeneratorPrivate::SampleHeight(SmoothedHeight, Width, HeightSize, X, Y + 1);
			const float BR = DiffusePBRGeneratorPrivate::SampleHeight(SmoothedHeight, Width, HeightSize, X + 1, Y + 1);

			float Dx = ((TR + 2.0f * R + BR) - (TL + 2.0f * L + BL)) * Settings.NormalStrength * 0.125f;
			float Dy = ((BL + 2.0f * B + BR) - (TL + 2.0f * T + TR)) * Settings.NormalStrength * 0.125f;

			const float SlopeLength = FMath::Sqrt(Dx * Dx + Dy * Dy);
			if (SlopeLength > Settings.NormalMaxSlope)
			{
				const float Scale = Settings.NormalMaxSlope / SlopeLength;
				Dx *= Scale;
				Dy *= Scale;
			}

			FVector Normal(-Dx, -Dy, 1.0f);
			Normal.Normalize();

			const uint8 RChannel = static_cast<uint8>(FMath::Clamp((Normal.X * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
			const uint8 GChannel = static_cast<uint8>(FMath::Clamp((Normal.Y * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
			const uint8 BChannel = static_cast<uint8>(FMath::Clamp((Normal.Z * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
			OutPixels[Y * Width + X] = FColor(RChannel, GChannel, BChannel, 255);
		}
	}
}

void FDiffusePBRProcessor::ApplyAmbientOcclusionContrast(TArray<FColor>& InOutPixels, float Contrast, float MinBrightness)
{
	const float SafeContrast = FMath::Max(Contrast, 1.0f);
	const float SafeMin = FMath::Clamp(MinBrightness, 0.0f, 0.5f);

	for (FColor& Pixel : InOutPixels)
	{
		const float Value = FMath::Pow(Pixel.R / 255.0f, SafeContrast);
		const uint8 Clamped = static_cast<uint8>(FMath::Clamp(FMath::Max(Value, SafeMin), 0.0f, 1.0f) * 255.0f);
		Pixel = FColor(Clamped, Clamped, Clamped, 255);
	}
}

void FDiffusePBRProcessor::GenerateRoughnessMap(
	const TArray<FColor>& Pixels,
	const TArray<float>& HeightMap,
	int32 Width,
	int32 HeightSize,
	const UDiffusePBRGeneratorSettings& Settings,
	TArray<FColor>& OutPixels)
{
	TArray<float> BlurredHeight;
	BlurFloatMap(HeightMap, Width, HeightSize, 3, BlurredHeight);

	float MaxDetail = KINDA_SMALL_NUMBER;
	TArray<float> Detail;
	Detail.SetNumUninitialized(HeightMap.Num());
	for (int32 Index = 0; Index < HeightMap.Num(); ++Index)
	{
		Detail[Index] = FMath::Abs(HeightMap[Index] - BlurredHeight[Index]);
		MaxDetail = FMath::Max(MaxDetail, Detail[Index]);
	}

	OutPixels.SetNumUninitialized(Width * HeightSize);
	for (int32 Y = 0; Y < HeightSize; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const int32 Index = Y * Width + X;
			const float Gray = DiffusePBRGeneratorPrivate::SampleLuminance(Pixels, Width, HeightSize, X, Y);
			const float DetailValue = Detail[Index] / MaxDetail;
			float Roughness = Settings.RoughnessBase + DetailValue * Settings.RoughnessDetailAmount - Gray * 0.08f;
			Roughness = FMath::Clamp(Roughness, Settings.RoughnessMin, Settings.RoughnessMax);
			OutPixels[Index] = DiffusePBRGeneratorPrivate::MakeGrayColor(static_cast<uint8>(Roughness * 255.0f));
		}
	}
}

void FDiffusePBRProcessor::GenerateAmbientOcclusionMap(const TArray<float>& HeightMap, int32 Width, int32 HeightSize, float Strength, TArray<FColor>& OutPixels)
{
	TArray<float> LowBlur;
	TArray<float> HighBlur;
	TArray<float> SmoothHeight;
	BlurFloatMap(HeightMap, Width, HeightSize, 1, SmoothHeight);
	BlurFloatMap(HeightMap, Width, HeightSize, 4, LowBlur);
	BlurFloatMap(HeightMap, Width, HeightSize, 12, HighBlur);

	TArray<float> CreviceMap;
	CreviceMap.SetNumUninitialized(Width * HeightSize);
	float MaxCrevice = KINDA_SMALL_NUMBER;
	for (int32 Y = 0; Y < HeightSize; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const int32 Index = Y * Width + X;
			const float Left = DiffusePBRGeneratorPrivate::SampleHeight(SmoothHeight, Width, HeightSize, X - 1, Y);
			const float Right = DiffusePBRGeneratorPrivate::SampleHeight(SmoothHeight, Width, HeightSize, X + 1, Y);
			const float Up = DiffusePBRGeneratorPrivate::SampleHeight(SmoothHeight, Width, HeightSize, X, Y - 1);
			const float Down = DiffusePBRGeneratorPrivate::SampleHeight(SmoothHeight, Width, HeightSize, X, Y + 1);
			const float GradX = Right - Left;
			const float GradY = Down - Up;
			const float Crevice = FMath::Sqrt(GradX * GradX + GradY * GradY);
			CreviceMap[Index] = Crevice;
			MaxCrevice = FMath::Max(MaxCrevice, Crevice);
		}
	}

	OutPixels.SetNumUninitialized(Width * HeightSize);
	for (int32 Y = 0; Y < HeightSize; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const int32 Index = Y * Width + X;
			const float Cavity = FMath::Pow(FMath::Clamp(HighBlur[Index] - LowBlur[Index], 0.0f, 1.0f), 1.1f);
			const float Crevice = CreviceMap[Index] / MaxCrevice;
			const float CavityWeight = FMath::Clamp(0.65f * Strength, 0.0f, 1.25f);
			const float CreviceWeight = FMath::Clamp(0.40f * Strength, 0.0f, 1.25f);
			float AO = 1.0f - (Cavity * CavityWeight + Crevice * CreviceWeight);
			AO = FMath::Clamp(FMath::Pow(AO, 1.05f), 0.08f, 1.0f);
			OutPixels[Index] = DiffusePBRGeneratorPrivate::MakeGrayColor(static_cast<uint8>(AO * 255.0f));
		}
	}
}

FDiffusePBROutputNames FDiffusePBRProcessor::ResolveOutputNames(const FString& DiffuseTextureName, const UDiffusePBRGeneratorSettings& Settings)
{
	FDiffusePBROutputNames Names;

	if (Settings.bUseChannelPrefixNaming)
	{
		if (DiffuseTextureName.StartsWith(TEXT("T_B_"), ESearchCase::IgnoreCase))
		{
			const FString Suffix = DiffuseTextureName.Mid(4);
			Names.Normal = FString::Printf(TEXT("T_N_%s"), *Suffix);
			Names.Roughness = FString::Printf(TEXT("T_R_%s"), *Suffix);
			Names.AmbientOcclusion = FString::Printf(TEXT("T_A_%s"), *Suffix);
			return Names;
		}
	}

	FString BaseName = DiffuseTextureName;
	static const TArray<FString> Suffixes = {
		TEXT("_Diffuse"),
		TEXT("_BaseColor"),
		TEXT("_BC"),
		TEXT("_Albedo"),
		TEXT("_Color"),
		TEXT("_B")
	};

	for (const FString& Suffix : Suffixes)
	{
		if (BaseName.EndsWith(Suffix, ESearchCase::IgnoreCase))
		{
			BaseName = BaseName.LeftChop(Suffix.Len());
			break;
		}
	}

	Names.Normal = BaseName + Settings.NormalSuffix;
	Names.Roughness = BaseName + Settings.RoughnessSuffix;
	Names.AmbientOcclusion = BaseName + Settings.AmbientOcclusionSuffix;
	return Names;
}

UObject* FDiffusePBRProcessor::ResolveBakeMesh(const TArray<FSoftObjectPath>& SelectedMeshes)
{
	for (const FSoftObjectPath& Path : SelectedMeshes)
	{
		UObject* MeshObject = Path.TryLoad();
		if (Cast<UStaticMesh>(MeshObject) || Cast<USkeletalMesh>(MeshObject))
		{
			return MeshObject;
		}
	}

	return nullptr;
}

bool FDiffusePBRProcessor::EnsureBakeMeshSelected(TArray<FSoftObjectPath>& InOutMeshPaths)
{
	const UDiffusePBRGeneratorSettings* Settings = GetDefault<UDiffusePBRGeneratorSettings>();
	if (!Settings || !Settings->bUseMeshGeometryWhenAvailable)
	{
		return true;
	}

	if (ResolveBakeMesh(InOutMeshPaths))
	{
		return true;
	}

	if (Settings->DefaultBakeMesh.IsValid())
	{
		UObject* DefaultMesh = Settings->DefaultBakeMesh.TryLoad();
		if (Cast<UStaticMesh>(DefaultMesh) || Cast<USkeletalMesh>(DefaultMesh))
		{
			InOutMeshPaths.Add(Settings->DefaultBakeMesh);
			return true;
		}
	}

	if (Settings->bPromptForMeshWhenNotSelected)
	{
		FSoftObjectPath PickedMeshPath = Settings->DefaultBakeMesh;
		if (FDiffusePBRMeshPicker::PickBakeMesh(PickedMeshPath))
		{
			InOutMeshPaths.Add(PickedMeshPath);
			return true;
		}

		return !Settings->bCancelIfMeshSelectionCancelled;
	}

	return true;
}

bool FDiffusePBRProcessor::TrySetTextureParameter(UMaterialInstanceConstant* MaterialInstance, FName ParameterName, UTexture2D* Texture)
{
	if (!MaterialInstance || !Texture)
	{
		return false;
	}

	UTexture* ExistingTexture = nullptr;
	if (!MaterialInstance->GetTextureParameterValue(ParameterName, ExistingTexture))
	{
		return false;
	}

	MaterialInstance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(ParameterName), Texture);
	return true;
}

void FDiffusePBRProcessor::TryAssignMaterialInstances(
	const FString& PackagePath,
	UTexture2D* DiffuseTexture,
	UTexture2D* NormalTexture,
	UTexture2D* RoughnessTexture,
	UTexture2D* AmbientOcclusionTexture)
{
	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

	FARFilter Filter;
	Filter.PackagePaths.Add(FName(*PackagePath));
	Filter.ClassPaths.Add(UMaterialInstanceConstant::StaticClass()->GetClassPathName());
	Filter.bRecursivePaths = false;

	TArray<FAssetData> MaterialAssets;
	AssetRegistry.GetAssets(Filter, MaterialAssets);

	static const FName DiffuseParameterNames[] = { TEXT("DiffuseColorMap"), TEXT("BaseColorTexture"), TEXT("BaseColor") };
	static const FName NormalParameterNames[] = { TEXT("NormalTexture"), TEXT("Normal"), TEXT("NormalMap") };
	static const FName RoughnessParameterNames[] = { TEXT("Roughness"), TEXT("RoughnessMap"), TEXT("RoughnessTexture") };
	static const FName AmbientOcclusionParameterNames[] = { TEXT("AmbientOcclusion"), TEXT("AO"), TEXT("OcclusionTexture") };

	for (const FAssetData& AssetData : MaterialAssets)
	{
		UMaterialInstanceConstant* MaterialInstance = Cast<UMaterialInstanceConstant>(AssetData.GetAsset());
		if (!MaterialInstance)
		{
			continue;
		}

		MaterialInstance->Modify();
		bool bChanged = false;

		for (const FName ParameterName : DiffuseParameterNames)
		{
			if (TrySetTextureParameter(MaterialInstance, ParameterName, DiffuseTexture))
			{
				bChanged = true;
				break;
			}
		}

		for (const FName ParameterName : NormalParameterNames)
		{
			if (TrySetTextureParameter(MaterialInstance, ParameterName, NormalTexture))
			{
				bChanged = true;
				break;
			}
		}

		for (const FName ParameterName : RoughnessParameterNames)
		{
			if (TrySetTextureParameter(MaterialInstance, ParameterName, RoughnessTexture))
			{
				bChanged = true;
				break;
			}
		}

		for (const FName ParameterName : AmbientOcclusionParameterNames)
		{
			if (TrySetTextureParameter(MaterialInstance, ParameterName, AmbientOcclusionTexture))
			{
				bChanged = true;
				break;
			}
		}

		if (bChanged)
		{
			MaterialInstance->PostEditChange();
			MaterialInstance->MarkPackageDirty();

			if (UPackage* Package = MaterialInstance->GetOutermost())
			{
				const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
				FSavePackageArgs SaveArgs;
				SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
				SaveArgs.SaveFlags = SAVE_NoError;
				UPackage::SavePackage(Package, MaterialInstance, *Filename, SaveArgs);
			}
		}
	}
}

UTexture2D* FDiffusePBRProcessor::CreateOrUpdateTextureAsset(
	const FString& PackagePath,
	const FString& AssetName,
	const TArray<FColor>& Pixels,
	int32 Width,
	int32 HeightSize,
	TextureCompressionSettings Compression,
	bool bSRGB,
	bool bOverwriteExisting,
	bool bAutoSave,
	FString& OutError)
{
	const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), *PackagePath, *AssetName, *AssetName);
	UTexture2D* ExistingTexture = LoadObject<UTexture2D>(nullptr, *ObjectPath, nullptr, LOAD_Quiet | LOAD_NoWarn);
	if (ExistingTexture && !bOverwriteExisting)
	{
		OutError = FString::Printf(TEXT("Asset already exists: %s"), *ObjectPath);
		return nullptr;
	}

	UPackage* Package = nullptr;
	UTexture2D* Texture = ExistingTexture;
	if (!Texture)
	{
		Package = CreatePackage(*(PackagePath / AssetName));
		if (!Package)
		{
			OutError = FString::Printf(TEXT("Failed to create package: %s/%s"), *PackagePath, *AssetName);
			return nullptr;
		}

		Texture = NewObject<UTexture2D>(Package, *AssetName, RF_Public | RF_Standalone | RF_MarkAsRootSet);
		if (!Texture)
		{
			OutError = FString::Printf(TEXT("Failed to create texture asset: %s"), *AssetName);
			return nullptr;
		}

		FAssetRegistryModule::AssetCreated(Texture);
	}
	else
	{
		Package = Texture->GetOutermost();
	}

	FlushRenderingCommands();
	Texture->Modify();
	Texture->PreEditChange(nullptr);

	Texture->Source.Init(Width, HeightSize, 1, 1, TSF_BGRA8);
	uint8* MipData = Texture->Source.LockMip(0);
	if (!MipData)
	{
		OutError = FString::Printf(TEXT("Failed to lock mip for asset: %s"), *AssetName);
		return nullptr;
	}

	FMemory::Memcpy(MipData, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
	Texture->Source.UnlockMip(0);

	Texture->CompressionSettings = Compression;
	Texture->SRGB = bSRGB;
	Texture->MipGenSettings = TMGS_FromTextureGroup;
	Texture->LODGroup = (Compression == TC_Normalmap) ? TEXTUREGROUP_WorldNormalMap : TEXTUREGROUP_World;
	Texture->NeverStream = false;
	Texture->UpdateResource();
	Texture->PostEditChange();
	Package->MarkPackageDirty();

	if (bAutoSave)
	{
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Package, Texture, *Filename, SaveArgs))
		{
			OutError = FString::Printf(TEXT("Failed to save asset: %s"), *ObjectPath);
			return nullptr;
		}
	}

	return Texture;
}

FDiffusePBRGenerationResult FDiffusePBRProcessor::GeneratePBRMaps(
	UTexture2D* DiffuseTexture,
	const UDiffusePBRGeneratorSettings* Settings,
	const TArray<FSoftObjectPath>& SelectedMeshes)
{
	FDiffusePBRGenerationResult Result;
	const UDiffusePBRGeneratorSettings* ActiveSettings = Settings ? Settings : GetDefault<UDiffusePBRGeneratorSettings>();
	if (!DiffuseTexture || !ActiveSettings)
	{
		Result.ErrorMessage = TEXT("Invalid diffuse texture or settings.");
		return Result;
	}

	FScopedTransaction Transaction(NSLOCTEXT("DiffusePBRGenerator", "GeneratePBRMaps", "Generate PBR Maps From Diffuse"));
	DiffuseTexture->Modify();

	TArray<FColor> DiffusePixels;
	int32 Width = 0;
	int32 Height = 0;
	if (!ReadDiffusePixels(DiffuseTexture, ActiveSettings->MaxProcessingResolution, DiffusePixels, Width, Height, Result.ErrorMessage))
	{
		Transaction.Cancel();
		return Result;
	}

	FScopedSlowTask SlowTask(4.0f, NSLOCTEXT("DiffusePBRGenerator", "GeneratingMaps", "Generating PBR maps from diffuse..."));
	SlowTask.MakeDialog(true, false);

	TArray<float> BaseHeightMap;
	BuildHeightMap(DiffusePixels, Width, Height, BaseHeightMap);

	TArray<float> HeightMap = BaseHeightMap;
	EnhanceHeightMapMicroDetail(HeightMap, Width, Height, *ActiveSettings);
	SlowTask.EnterProgressFrame(1.0f);

	TArray<FColor> DiffuseNormalPixels;
	const bool bWillUseMeshNormals = ActiveSettings->bUseMeshGeometryWhenAvailable;
	if (bWillUseMeshNormals && ActiveSettings->bUseMicroDetailOnlyWithMesh)
	{
		TArray<float> MicroHeightMap;
		BuildMicroOnlyHeightMap(BaseHeightMap, Width, Height, *ActiveSettings, MicroHeightMap);
		GenerateNormalMap(MicroHeightMap, Width, Height, *ActiveSettings, DiffuseNormalPixels);
	}
	else
	{
		GenerateNormalMap(HeightMap, Width, Height, *ActiveSettings, DiffuseNormalPixels);
	}
	SlowTask.EnterProgressFrame(1.0f);

	const FString PackagePath = FPackageName::GetLongPackagePath(DiffuseTexture->GetOutermost()->GetName());
	UObject* CompanionMesh = ActiveSettings->bUseMeshGeometryWhenAvailable
		? ResolveBakeMesh(SelectedMeshes)
		: nullptr;

	TOptional<FMeshPBRBakeResult> MeshBake;
	if (CompanionMesh)
	{
		if (UStaticMesh* StaticMesh = Cast<UStaticMesh>(CompanionMesh))
		{
			MeshBake = FMeshPBRBaker::BakeFromStaticMesh(StaticMesh, Width, Height, ActiveSettings->MeshUVChannel);
		}
		else if (USkeletalMesh* SkeletalMesh = Cast<USkeletalMesh>(CompanionMesh))
		{
			MeshBake = FMeshPBRBaker::BakeFromSkeletalMesh(SkeletalMesh, Width, Height, ActiveSettings->MeshUVChannel);
		}
	}

	TArray<FColor> NormalPixels;
	if (MeshBake.IsSet() && MeshBake->bSuccess)
	{
		if (ActiveSettings->bUseMicroDetailOnlyWithMesh)
		{
			FMeshPBRBaker::BlendMeshWithMicroDetailNormals(
				MeshBake->NormalPixels,
				DiffuseNormalPixels,
				ActiveSettings->DiffuseDetailBlend,
				NormalPixels);
		}
		else
		{
			FMeshPBRBaker::BlendNormalMaps(
				MeshBake->NormalPixels,
				DiffuseNormalPixels,
				ActiveSettings->DiffuseDetailBlend,
				NormalPixels);
		}
	}
	else
	{
		NormalPixels = MoveTemp(DiffuseNormalPixels);
	}

	TArray<FColor> RoughnessPixels;
	GenerateRoughnessMap(DiffusePixels, HeightMap, Width, Height, *ActiveSettings, RoughnessPixels);
	SlowTask.EnterProgressFrame(1.0f);

	TArray<FColor> AmbientOcclusionPixels;
	if (MeshBake.IsSet() && MeshBake->bSuccess && ActiveSettings->bPreferMeshAmbientOcclusion
		&& MeshBake->AmbientOcclusionPixels.Num() == Width * Height)
	{
		AmbientOcclusionPixels = MeshBake->AmbientOcclusionPixels;
		ApplyAmbientOcclusionContrast(
			AmbientOcclusionPixels,
			ActiveSettings->MeshAmbientOcclusionContrast,
			ActiveSettings->MeshAmbientOcclusionMin);
	}
	else
	{
		GenerateAmbientOcclusionMap(HeightMap, Width, Height, ActiveSettings->AmbientOcclusionStrength, AmbientOcclusionPixels);
	}
	SlowTask.EnterProgressFrame(1.0f);

	const FDiffusePBROutputNames OutputNames = ResolveOutputNames(DiffuseTexture->GetName(), *ActiveSettings);

	FString SaveError;
	UTexture2D* NormalTexture = CreateOrUpdateTextureAsset(
		PackagePath,
		OutputNames.Normal,
		NormalPixels,
		Width,
		Height,
		TC_Normalmap,
		false,
		ActiveSettings->bOverwriteExistingMaps,
		ActiveSettings->bAutoSaveGeneratedAssets,
		SaveError);
	if (!NormalTexture)
	{
		Result.ErrorMessage = SaveError;
		Transaction.Cancel();
		return Result;
	}
	Result.NormalAssetPath = NormalTexture->GetPathName();

	UTexture2D* RoughnessTexture = CreateOrUpdateTextureAsset(
		PackagePath,
		OutputNames.Roughness,
		RoughnessPixels,
		Width,
		Height,
		TC_Masks,
		false,
		ActiveSettings->bOverwriteExistingMaps,
		ActiveSettings->bAutoSaveGeneratedAssets,
		SaveError);
	if (!RoughnessTexture)
	{
		Result.ErrorMessage = SaveError;
		Transaction.Cancel();
		return Result;
	}
	Result.RoughnessAssetPath = RoughnessTexture->GetPathName();

	UTexture2D* AmbientOcclusionTexture = CreateOrUpdateTextureAsset(
		PackagePath,
		OutputNames.AmbientOcclusion,
		AmbientOcclusionPixels,
		Width,
		Height,
		TC_Masks,
		false,
		ActiveSettings->bOverwriteExistingMaps,
		ActiveSettings->bAutoSaveGeneratedAssets,
		SaveError);
	if (!AmbientOcclusionTexture)
	{
		Result.ErrorMessage = SaveError;
		Transaction.Cancel();
		return Result;
	}
	Result.AmbientOcclusionAssetPath = AmbientOcclusionTexture->GetPathName();

	if (ActiveSettings->bAutoAssignMaterialInstances)
	{
		TryAssignMaterialInstances(PackagePath, DiffuseTexture, NormalTexture, RoughnessTexture, AmbientOcclusionTexture);
	}

	Result.bSuccess = true;
	return Result;
}

void FDiffusePBRProcessor::ShowGenerationNotification(int32 SuccessCount, const FString& LastError)
{
	FNotificationInfo Info(FText::GetEmpty());
	Info.ExpireDuration = 5.0f;

	if (SuccessCount > 0)
	{
		Info.Text = FText::Format(
			NSLOCTEXT("DiffusePBRGenerator", "GenerationSuccess", "Generated and assigned PBR maps for {0} texture(s). Check MI in the same folder."),
			FText::AsNumber(SuccessCount));
		Info.Image = FAppStyle::GetBrush(TEXT("NotificationList.SuccessImage"));
	}
	else
	{
		Info.Text = FText::Format(
			NSLOCTEXT("DiffusePBRGenerator", "GenerationFailed", "Failed to generate PBR maps. {0}"),
			FText::FromString(LastError.IsEmpty() ? TEXT("No valid diffuse textures selected.") : LastError));
		Info.Image = FAppStyle::GetBrush(TEXT("NotificationList.FailImage"));
	}

	FSlateNotificationManager::Get().AddNotification(Info);
}

void FDiffusePBRProcessor::GeneratePBRMapsDeferred(TArray<FSoftObjectPath> DiffuseTexturePaths, TArray<FSoftObjectPath> SelectedMeshes)
{
	int32 SuccessCount = 0;
	FString LastError;

	for (const FSoftObjectPath& TexturePath : DiffuseTexturePaths)
	{
		UTexture2D* DiffuseTexture = Cast<UTexture2D>(TexturePath.TryLoad());
		if (!DiffuseTexture)
		{
			LastError = FString::Printf(TEXT("Failed to load texture: %s"), *TexturePath.ToString());
			continue;
		}

		const FDiffusePBRGenerationResult Result = GeneratePBRMaps(DiffuseTexture, nullptr, SelectedMeshes);
		if (Result.bSuccess)
		{
			++SuccessCount;
		}
		else
		{
			LastError = Result.ErrorMessage;
		}
	}

	ShowGenerationNotification(SuccessCount, LastError);
}

void FDiffusePBRProcessor::GenerateFromContentBrowserContext(const FToolMenuContext& Context)
{
	const UContentBrowserAssetContextMenuContext* MenuContext = Context.FindContext<UContentBrowserAssetContextMenuContext>();
	if (!MenuContext || !GEditor)
	{
		return;
	}

	TArray<FSoftObjectPath> TexturePaths;
	TArray<FSoftObjectPath> MeshPaths;
	for (const FAssetData& AssetData : MenuContext->SelectedAssets)
	{
		if (AssetData.IsInstanceOf(UTexture2D::StaticClass()))
		{
			TexturePaths.Add(AssetData.ToSoftObjectPath());
		}
		else if (AssetData.IsInstanceOf(UStaticMesh::StaticClass()) || AssetData.IsInstanceOf(USkeletalMesh::StaticClass()))
		{
			MeshPaths.Add(AssetData.ToSoftObjectPath());
		}
	}

	if (TexturePaths.IsEmpty())
	{
		ShowGenerationNotification(0, TEXT("No valid diffuse textures selected."));
		return;
	}

	if (!EnsureBakeMeshSelected(MeshPaths))
	{
		ShowGenerationNotification(0, TEXT("Mesh selection was cancelled."));
		return;
	}

	GEditor->GetTimerManager()->SetTimerForNextTick(FTimerDelegate::CreateLambda([TexturePaths = MoveTemp(TexturePaths), MeshPaths = MoveTemp(MeshPaths)]() mutable
	{
		GeneratePBRMapsDeferred(MoveTemp(TexturePaths), MoveTemp(MeshPaths));
	}));
}

#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class USkeletalMesh;

struct FMeshPBRBakeResult
{
	bool bSuccess = false;
	TArray<FColor> NormalPixels;
	TArray<FColor> AmbientOcclusionPixels;
	TArray<float> DepthBuffer;
	FString ErrorMessage;
};

class FMeshPBRBaker
{
public:
	static FMeshPBRBakeResult BakeFromStaticMesh(UStaticMesh* StaticMesh, int32 SizeX, int32 SizeY, int32 UVChannel = 0);
	static FMeshPBRBakeResult BakeFromSkeletalMesh(USkeletalMesh* SkeletalMesh, int32 SizeX, int32 SizeY, int32 UVChannel = 0);

	static void BlendMeshWithMicroDetailNormals(
		const TArray<FColor>& MeshNormals,
		const TArray<FColor>& MicroDetailNormals,
		float MicroDetailWeight,
		TArray<FColor>& OutBlendedNormals);

	static void BlendNormalMaps(
		const TArray<FColor>& MeshNormals,
		const TArray<FColor>& DiffuseNormals,
		float DiffuseDetailWeight,
		TArray<FColor>& OutBlendedNormals);

	static void GenerateAmbientOcclusionFromDepth(
		const TArray<float>& DepthBuffer,
		int32 SizeX,
		int32 SizeY,
		float Strength,
		TArray<FColor>& OutAmbientOcclusion);

private:
	struct FBakeTriangle
	{
		FVector Positions[3];
		FVector Normals[3];
		FVector Tangents[3];
		FVector2D UVs[3];
	};

	static FMeshPBRBakeResult BakeTriangles(const TArray<FBakeTriangle>& Triangles, int32 SizeX, int32 SizeY);
	static void RasterizeTriangle(
		const FBakeTriangle& Triangle,
		int32 SizeX,
		int32 SizeY,
		TArray<FColor>& OutNormals,
		TArray<float>& OutDepth,
		TArray<uint8>& OutCoverage);
	static FVector TangentSpaceNormal(const FVector& WorldNormal, const FVector& Tangent, const FVector& Bitangent, const FVector& SurfaceNormal);
	static FColor EncodeNormal(const FVector& TangentSpaceNormal);
};

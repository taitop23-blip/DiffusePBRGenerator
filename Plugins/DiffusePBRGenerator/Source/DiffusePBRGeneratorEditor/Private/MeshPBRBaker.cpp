#include "MeshPBRBaker.h"

#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "StaticMeshResources.h"

namespace MeshPBRBakerPrivate
{
	static float EdgeFunction(const FVector2D& A, const FVector2D& B, const FVector2D& P)
	{
		return (P.X - A.X) * (B.Y - A.Y) - (P.Y - A.Y) * (B.X - A.X);
	}

	static FVector DecodeNormal(const FColor& Color)
	{
		return FVector(
			Color.R / 255.0f * 2.0f - 1.0f,
			Color.G / 255.0f * 2.0f - 1.0f,
			Color.B / 255.0f * 2.0f - 1.0f).GetSafeNormal();
	}
}

FVector FMeshPBRBaker::TangentSpaceNormal(const FVector& WorldNormal, const FVector& Tangent, const FVector& Bitangent, const FVector& SurfaceNormal)
{
	const FVector N = SurfaceNormal.GetSafeNormal();
	FVector T = Tangent - N * FVector::DotProduct(N, Tangent);
	T = T.GetSafeNormal();
	const FVector B = FVector::CrossProduct(N, T).GetSafeNormal();

	const FVector WN = WorldNormal.GetSafeNormal();
	return FVector(
		FVector::DotProduct(WN, T),
		FVector::DotProduct(WN, B),
		FVector::DotProduct(WN, N)).GetSafeNormal();
}

FColor FMeshPBRBaker::EncodeNormal(const FVector& TangentSpaceNormal)
{
	const FVector N = TangentSpaceNormal.GetSafeNormal();
	return FColor(
		static_cast<uint8>(FMath::Clamp((N.X * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f)),
		static_cast<uint8>(FMath::Clamp((N.Y * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f)),
		static_cast<uint8>(FMath::Clamp((N.Z * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f)),
		255);
}

void FMeshPBRBaker::RasterizeTriangle(
	const FBakeTriangle& Triangle,
	int32 SizeX,
	int32 SizeY,
	TArray<FColor>& OutNormals,
	TArray<float>& OutDepth,
	TArray<uint8>& OutCoverage)
{
	const FVector2D UV0(Triangle.UVs[0].X * SizeX, (1.0f - Triangle.UVs[0].Y) * SizeY);
	const FVector2D UV1(Triangle.UVs[1].X * SizeX, (1.0f - Triangle.UVs[1].Y) * SizeY);
	const FVector2D UV2(Triangle.UVs[2].X * SizeX, (1.0f - Triangle.UVs[2].Y) * SizeY);

	const int32 MinX = FMath::Clamp(FMath::FloorToInt(FMath::Min3(UV0.X, UV1.X, UV2.X)), 0, SizeX - 1);
	const int32 MaxX = FMath::Clamp(FMath::CeilToInt(FMath::Max3(UV0.X, UV1.X, UV2.X)), 0, SizeX - 1);
	const int32 MinY = FMath::Clamp(FMath::FloorToInt(FMath::Min3(UV0.Y, UV1.Y, UV2.Y)), 0, SizeY - 1);
	const int32 MaxY = FMath::Clamp(FMath::CeilToInt(FMath::Max3(UV0.Y, UV1.Y, UV2.Y)), 0, SizeY - 1);

	const float Area = MeshPBRBakerPrivate::EdgeFunction(UV0, UV1, UV2);
	if (FMath::IsNearlyZero(Area))
	{
		return;
	}

	for (int32 Y = MinY; Y <= MaxY; ++Y)
	{
		for (int32 X = MinX; X <= MaxX; ++X)
		{
			const FVector2D Pixel(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f);
			const float W0 = MeshPBRBakerPrivate::EdgeFunction(UV1, UV2, Pixel);
			const float W1 = MeshPBRBakerPrivate::EdgeFunction(UV2, UV0, Pixel);
			const float W2 = MeshPBRBakerPrivate::EdgeFunction(UV0, UV1, Pixel);

			if (W0 < 0.0f || W1 < 0.0f || W2 < 0.0f)
			{
				continue;
			}

			const float InvArea = 1.0f / Area;
			const float B0 = W0 * InvArea;
			const float B1 = W1 * InvArea;
			const float B2 = W2 * InvArea;

			const FVector WorldNormal = (Triangle.Normals[0] * B0 + Triangle.Normals[1] * B1 + Triangle.Normals[2] * B2).GetSafeNormal();
			const FVector Tangent = (Triangle.Tangents[0] * B0 + Triangle.Tangents[1] * B1 + Triangle.Tangents[2] * B2).GetSafeNormal();
			const FVector Bitangent = FVector::CrossProduct(WorldNormal, Tangent).GetSafeNormal();
			const FVector TSNormal = TangentSpaceNormal(WorldNormal, Tangent, Bitangent, WorldNormal);

			const FVector Position = Triangle.Positions[0] * B0 + Triangle.Positions[1] * B1 + Triangle.Positions[2] * B2;
			const float Depth = FVector::DotProduct(Position, WorldNormal);

			const int32 Index = Y * SizeX + X;
			if (OutCoverage[Index] == 0 || Depth >= OutDepth[Index])
			{
				OutNormals[Index] = EncodeNormal(TSNormal);
				OutDepth[Index] = Depth;
				OutCoverage[Index] = 255;
			}
		}
	}
}

FMeshPBRBakeResult FMeshPBRBaker::BakeTriangles(const TArray<FBakeTriangle>& Triangles, int32 SizeX, int32 SizeY)
{
	FMeshPBRBakeResult Result;
	if (Triangles.IsEmpty() || SizeX <= 0 || SizeY <= 0)
	{
		Result.ErrorMessage = TEXT("No mesh geometry available for baking.");
		return Result;
	}

	Result.NormalPixels.SetNum(SizeX * SizeY);
	Result.DepthBuffer.SetNumZeroed(SizeX * SizeY);
	TArray<uint8> Coverage;
	Coverage.SetNumZeroed(SizeX * SizeY);

	for (FColor& Pixel : Result.NormalPixels)
	{
		Pixel = FColor(128, 128, 255, 255);
	}

	for (const FBakeTriangle& Triangle : Triangles)
	{
		RasterizeTriangle(Triangle, SizeX, SizeY, Result.NormalPixels, Result.DepthBuffer, Coverage);
	}

	int32 CoveredPixels = 0;
	for (uint8 Value : Coverage)
	{
		if (Value > 0)
		{
			++CoveredPixels;
		}
	}

	if (CoveredPixels <= 0)
	{
		Result.ErrorMessage = TEXT("Mesh UV rasterization produced no covered pixels.");
		return Result;
	}

	Result.bSuccess = true;
	return Result;
}

FMeshPBRBakeResult FMeshPBRBaker::BakeFromStaticMesh(UStaticMesh* StaticMesh, int32 SizeX, int32 SizeY, int32 UVChannel)
{
	FMeshPBRBakeResult Result;
	if (!StaticMesh || !StaticMesh->GetRenderData())
	{
		Result.ErrorMessage = TEXT("Static mesh has no render data.");
		return Result;
	}

	const FStaticMeshLODResources& LOD = StaticMesh->GetRenderData()->LODResources[0];
	const FPositionVertexBuffer& Positions = LOD.VertexBuffers.PositionVertexBuffer;
	const FStaticMeshVertexBuffer& Vertices = LOD.VertexBuffers.StaticMeshVertexBuffer;
	const FRawStaticIndexBuffer& IndexBuffer = LOD.IndexBuffer;

	TArray<FBakeTriangle> Triangles;
	Triangles.Reserve(IndexBuffer.GetNumIndices() / 3);

	for (int32 Index = 0; Index + 2 < static_cast<int32>(IndexBuffer.GetNumIndices()); Index += 3)
	{
		FBakeTriangle Triangle;
		const int32 Indices[3] = {
			static_cast<int32>(IndexBuffer.GetIndex(Index)),
			static_cast<int32>(IndexBuffer.GetIndex(Index + 1)),
			static_cast<int32>(IndexBuffer.GetIndex(Index + 2))
		};

		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const int32 VertexIndex = Indices[Corner];
			Triangle.Positions[Corner] = static_cast<FVector>(Positions.VertexPosition(VertexIndex));
			Triangle.UVs[Corner] = FVector2D(Vertices.GetVertexUV(VertexIndex, UVChannel));
			Triangle.Tangents[Corner] = static_cast<FVector>(Vertices.VertexTangentX(VertexIndex));

			Triangle.Normals[Corner] = static_cast<FVector>(Vertices.VertexTangentZ(VertexIndex)).GetSafeNormal();
		}

		Triangles.Add(Triangle);
	}

	Result = BakeTriangles(Triangles, SizeX, SizeY);
	if (Result.bSuccess)
	{
		GenerateAmbientOcclusionFromDepth(Result.DepthBuffer, SizeX, SizeY, 1.15f, Result.AmbientOcclusionPixels);
	}
	return Result;
}

FMeshPBRBakeResult FMeshPBRBaker::BakeFromSkeletalMesh(USkeletalMesh* SkeletalMesh, int32 SizeX, int32 SizeY, int32 UVChannel)
{
	FMeshPBRBakeResult Result;
	if (!SkeletalMesh || !SkeletalMesh->GetResourceForRendering())
	{
		Result.ErrorMessage = TEXT("Skeletal mesh has no render data.");
		return Result;
	}

	const FSkeletalMeshLODRenderData& LOD = SkeletalMesh->GetResourceForRendering()->LODRenderData[0];
	const FPositionVertexBuffer& Positions = LOD.StaticVertexBuffers.PositionVertexBuffer;
	const FStaticMeshVertexBuffer& Vertices = LOD.StaticVertexBuffers.StaticMeshVertexBuffer;
	const FRawStaticIndexBuffer16or32Interface* IndexBuffer = LOD.MultiSizeIndexContainer.GetIndexBuffer();
	if (!IndexBuffer)
	{
		Result.ErrorMessage = TEXT("Skeletal mesh has no index buffer.");
		return Result;
	}

	TArray<FBakeTriangle> Triangles;
	Triangles.Reserve(IndexBuffer->Num() / 3);

	for (int32 Index = 0; Index + 2 < IndexBuffer->Num(); Index += 3)
	{
		FBakeTriangle Triangle;
		const int32 Indices[3] = {
			static_cast<int32>(IndexBuffer->Get(Index)),
			static_cast<int32>(IndexBuffer->Get(Index + 1)),
			static_cast<int32>(IndexBuffer->Get(Index + 2))
		};

		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const int32 VertexIndex = Indices[Corner];
			Triangle.Positions[Corner] = static_cast<FVector>(Positions.VertexPosition(VertexIndex));
			Triangle.UVs[Corner] = FVector2D(Vertices.GetVertexUV(VertexIndex, UVChannel));
			Triangle.Tangents[Corner] = static_cast<FVector>(Vertices.VertexTangentX(VertexIndex));
			Triangle.Normals[Corner] = static_cast<FVector>(Vertices.VertexTangentZ(VertexIndex)).GetSafeNormal();
		}

		Triangles.Add(Triangle);
	}

	Result = BakeTriangles(Triangles, SizeX, SizeY);
	if (Result.bSuccess)
	{
		GenerateAmbientOcclusionFromDepth(Result.DepthBuffer, SizeX, SizeY, 1.15f, Result.AmbientOcclusionPixels);
	}
	return Result;
}

void FMeshPBRBaker::BlendMeshWithMicroDetailNormals(
	const TArray<FColor>& MeshNormals,
	const TArray<FColor>& MicroDetailNormals,
	float MicroDetailWeight,
	TArray<FColor>& OutBlendedNormals)
{
	const int32 Count = FMath::Min(MeshNormals.Num(), MicroDetailNormals.Num());
	OutBlendedNormals.SetNum(Count);
	const float DetailWeight = FMath::Clamp(MicroDetailWeight, 0.0f, 1.0f);

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector MeshNormal = MeshPBRBakerPrivate::DecodeNormal(MeshNormals[Index]);
		const FVector MicroNormal = MeshPBRBakerPrivate::DecodeNormal(MicroDetailNormals[Index]);

		const FVector Blended = FVector(
			MeshNormal.X + MicroNormal.X * DetailWeight,
			MeshNormal.Y + MicroNormal.Y * DetailWeight,
			MeshNormal.Z).GetSafeNormal();

		OutBlendedNormals[Index] = EncodeNormal(Blended);
	}
}

void FMeshPBRBaker::BlendNormalMaps(
	const TArray<FColor>& MeshNormals,
	const TArray<FColor>& DiffuseNormals,
	float DiffuseDetailWeight,
	TArray<FColor>& OutBlendedNormals)
{
	const int32 Count = FMath::Min(MeshNormals.Num(), DiffuseNormals.Num());
	OutBlendedNormals.SetNum(Count);
	const float DetailWeight = FMath::Clamp(DiffuseDetailWeight, 0.0f, 1.0f);

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector MeshNormal = MeshPBRBakerPrivate::DecodeNormal(MeshNormals[Index]);
		const FVector DiffuseNormal = MeshPBRBakerPrivate::DecodeNormal(DiffuseNormals[Index]);

		// UDN-style blend preserves diffuse micro-detail better than vector lerp.
		const FVector Blended = FVector(
			MeshNormal.X + DiffuseNormal.X * DetailWeight,
			MeshNormal.Y + DiffuseNormal.Y * DetailWeight,
			MeshNormal.Z).GetSafeNormal();

		OutBlendedNormals[Index] = EncodeNormal(Blended);
	}
}

void FMeshPBRBaker::GenerateAmbientOcclusionFromDepth(
	const TArray<float>& DepthBuffer,
	int32 SizeX,
	int32 SizeY,
	float Strength,
	TArray<FColor>& OutAmbientOcclusion)
{
	OutAmbientOcclusion.SetNum(SizeX * SizeY);
	for (int32 Y = 0; Y < SizeY; ++Y)
	{
		for (int32 X = 0; X < SizeX; ++X)
		{
			const int32 Index = Y * SizeX + X;
			const float CenterDepth = DepthBuffer[Index];
			if (FMath::IsNearlyZero(CenterDepth))
			{
				OutAmbientOcclusion[Index] = FColor(255, 255, 255, 255);
				continue;
			}

			float Occlusion = 0.0f;
			int32 Samples = 0;
			for (int32 OffsetY = -2; OffsetY <= 2; ++OffsetY)
			{
				for (int32 OffsetX = -2; OffsetX <= 2; ++OffsetX)
				{
					const int32 SampleX = FMath::Clamp(X + OffsetX, 0, SizeX - 1);
					const int32 SampleY = FMath::Clamp(Y + OffsetY, 0, SizeY - 1);
					const int32 SampleIndex = SampleY * SizeX + SampleX;
					const float SampleDepth = DepthBuffer[SampleIndex];
					if (SampleDepth > CenterDepth + 0.0005f)
					{
						Occlusion += FMath::Clamp((SampleDepth - CenterDepth) * Strength * 250.0f, 0.0f, 1.0f);
					}
					++Samples;
				}
			}

			const float AO = FMath::Clamp(1.0f - (Occlusion / FMath::Max(Samples, 1)), 0.12f, 1.0f);
			const uint8 Value = static_cast<uint8>(AO * 255.0f);
			OutAmbientOcclusion[Index] = FColor(Value, Value, Value, 255);
		}
	}
}

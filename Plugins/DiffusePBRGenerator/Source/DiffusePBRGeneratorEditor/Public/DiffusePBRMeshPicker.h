#pragma once

#include "CoreMinimal.h"

struct FSoftObjectPath;

class FDiffusePBRMeshPicker
{
public:
	/** Returns false if the user cancels the dialog. */
	static bool PickBakeMesh(FSoftObjectPath& InOutMeshPath);
};

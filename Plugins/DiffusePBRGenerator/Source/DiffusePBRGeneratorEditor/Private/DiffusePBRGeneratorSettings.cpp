#include "DiffusePBRGeneratorSettings.h"

UDiffusePBRGeneratorSettings::UDiffusePBRGeneratorSettings() = default;

FName UDiffusePBRGeneratorSettings::GetCategoryName() const
{
	return FName(TEXT("Plugins"));
}

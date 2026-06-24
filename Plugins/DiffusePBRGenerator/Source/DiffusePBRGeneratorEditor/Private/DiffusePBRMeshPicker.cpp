#include "DiffusePBRMeshPicker.h"

#include "ContentBrowserModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "IContentBrowserSingleton.h"
#include "Modules/ModuleManager.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "DiffusePBRMeshPicker"

bool FDiffusePBRMeshPicker::PickBakeMesh(FSoftObjectPath& InOutMeshPath)
{
	UObject* SelectedMesh = nullptr;
	bool bConfirmed = false;

	FAssetPickerConfig AssetPickerConfig;
	AssetPickerConfig.Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
	AssetPickerConfig.Filter.ClassPaths.Add(USkeletalMesh::StaticClass()->GetClassPathName());
	AssetPickerConfig.bAllowNullSelection = false;
	AssetPickerConfig.bFocusSearchBoxWhenOpened = true;
	AssetPickerConfig.InitialAssetViewType = EAssetViewType::List;
	AssetPickerConfig.SelectionMode = ESelectionMode::Single;

	if (InOutMeshPath.IsValid())
	{
		AssetPickerConfig.InitialAssetSelection = FAssetData(InOutMeshPath.TryLoad());
	}

	AssetPickerConfig.OnAssetSelected = FOnAssetSelected::CreateLambda([&SelectedMesh](const FAssetData& AssetData)
	{
		SelectedMesh = AssetData.GetAsset();
	});

	AssetPickerConfig.OnAssetEnterPressed = FOnAssetEnterPressed::CreateLambda([&SelectedMesh, &bConfirmed](const TArray<FAssetData>& SelectedAssets)
	{
		if (SelectedAssets.Num() > 0)
		{
			SelectedMesh = SelectedAssets[0].GetAsset();
			bConfirmed = true;
		}
	});

	FContentBrowserModule& ContentBrowserModule = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
	const TSharedRef<SWidget> AssetPicker = ContentBrowserModule.Get().CreateAssetPicker(AssetPickerConfig);

	TSharedPtr<SWindow> PickerWindow;

	PickerWindow = SNew(SWindow)
		.Title(LOCTEXT("PickBakeMeshTitle", "Select Bake Mesh"))
		.ClientSize(FVector2D(560.0f, 640.0f))
		.SupportsMaximize(false)
		.SupportsMinimize(false)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				AssetPicker
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(4.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("PickBakeMeshConfirm", "Use Selected Mesh"))
					.OnClicked_Lambda([&SelectedMesh, &bConfirmed, &PickerWindow]()
					{
						if (SelectedMesh)
						{
							bConfirmed = true;
							if (PickerWindow.IsValid())
							{
								PickerWindow->RequestDestroyWindow();
							}
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(LOCTEXT("PickBakeMeshCancel", "Cancel"))
					.OnClicked_Lambda([&PickerWindow]()
					{
						if (PickerWindow.IsValid())
						{
							PickerWindow->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
			]
		];

	FSlateApplication::Get().AddModalWindow(PickerWindow.ToSharedRef(), nullptr);

	if (bConfirmed && SelectedMesh)
	{
		InOutMeshPath = FSoftObjectPath(SelectedMesh);
		return true;
	}

	return false;
}

#undef LOCTEXT_NAMESPACE

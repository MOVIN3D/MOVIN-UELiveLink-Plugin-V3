// Copyright 2025 MOVIN. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Roles/LiveLinkBasicRole.h"
#include "MOVINPointCloudRole.generated.h"

USTRUCT(BlueprintType)
struct MOVINLIVELINK_API FMOVINPointCloudFrameData : public FLiveLinkBaseFrameData {
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MOVIN")
	TArray<FVector> points;

	UPROPERTY(BlueprintReadOnly, Category = "MOVIN")
	int32 frame = -1;
};

USTRUCT(BlueprintType)
struct MOVINLIVELINK_API FMOVINPointCloudBlueprintData : public FLiveLinkBaseBlueprintData {
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MOVIN")
	FLiveLinkBaseStaticData static_data;

	UPROPERTY(BlueprintReadOnly, Category = "MOVIN")
	FMOVINPointCloudFrameData frame_data;
};

UCLASS(BlueprintType, meta = (DisplayName = "MOVIN Point Cloud Role"))
class MOVINLIVELINK_API UMOVINPointCloudRole : public ULiveLinkBasicRole {
	GENERATED_BODY()

public:
	virtual UScriptStruct* GetFrameDataStruct() const override;
	virtual UScriptStruct* GetBlueprintDataStruct() const override;
	virtual bool InitializeBlueprintData(const FLiveLinkSubjectFrameData& source, FLiveLinkBlueprintDataStruct& output) const override;
	virtual FText GetDisplayName() const override;
};

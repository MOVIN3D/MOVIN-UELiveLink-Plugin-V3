// Copyright 2025 MOVIN. All Rights Reserved.

#include "MOVINPointCloudRole.h"

#define LOCTEXT_NAMESPACE "MOVINPointCloudRole"

UScriptStruct* UMOVINPointCloudRole::GetFrameDataStruct() const {
	return FMOVINPointCloudFrameData::StaticStruct();
}

UScriptStruct* UMOVINPointCloudRole::GetBlueprintDataStruct() const {
	return FMOVINPointCloudBlueprintData::StaticStruct();
}

bool UMOVINPointCloudRole::InitializeBlueprintData(const FLiveLinkSubjectFrameData& source, FLiveLinkBlueprintDataStruct& output) const {
	auto* data = output.Cast<FMOVINPointCloudBlueprintData>();
	const auto* static_data = source.StaticData.Cast<FLiveLinkBaseStaticData>();
	const auto* frame_data = source.FrameData.Cast<FMOVINPointCloudFrameData>();
	const auto valid = data && static_data && frame_data;
	if (valid) {
		GetStaticDataStruct()->CopyScriptStruct(&data->static_data, static_data);
		GetFrameDataStruct()->CopyScriptStruct(&data->frame_data, frame_data);
	}
	return valid;
}

FText UMOVINPointCloudRole::GetDisplayName() const {
	return LOCTEXT("Role", "MOVIN Point Cloud");
}

#undef LOCTEXT_NAMESPACE

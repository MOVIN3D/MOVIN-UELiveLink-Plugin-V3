// Copyright 2025 MOVIN. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "MOVINPointCloudRole.h"
#include "InterpolationProcessor/LiveLinkBasicFrameInterpolateProcessor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMOVINPointCloudRoleTest, "MOVIN.PointCloud.RoleData",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMOVINPointCloudRoleTest::RunTest(const FString& parameters) {
	const auto* role = GetDefault<UMOVINPointCloudRole>();
	FLiveLinkSubjectFrameData source;
	source.StaticData.InitializeWith(role->GetStaticDataStruct(), nullptr);
	source.FrameData.InitializeWith(role->GetFrameDataStruct(), nullptr);
	source.StaticData.Cast<FLiveLinkBaseStaticData>()->PropertyNames = {TEXT("Confidence")};
	auto* frame_data = source.FrameData.Cast<FMOVINPointCloudFrameData>();
	frame_data->points = {FVector(100, 200, 300), FVector(-400, 500, 600)};
	frame_data->frame = 42;
	frame_data->PropertyValues = {0.75f};

	FLiveLinkBlueprintDataStruct output(role->GetBlueprintDataStruct());
	TestTrue(TEXT("Point cloud frame initializes Blueprint data"), role->InitializeBlueprintData(source, output));
	const auto* data = output.Cast<FMOVINPointCloudBlueprintData>();
	TestTrue(TEXT("Blueprint retains every point"), data->frame_data.points == frame_data->points);
	TestEqual(TEXT("Blueprint retains frame number"), data->frame_data.frame, 42);
	TestTrue(TEXT("Blueprint retains base frame properties"), data->frame_data.PropertyValues == frame_data->PropertyValues);
	TestTrue(TEXT("Blueprint retains static properties"), data->static_data.PropertyNames == source.StaticData.GetBaseData()->PropertyNames);

	FLiveLinkFrameDataStruct latest;
	latest.InitializeWith(source.FrameData.GetStruct(), source.FrameData.GetBaseData());
	frame_data->points[0] = FVector::ZeroVector;
	TestEqual(TEXT("Latest frame copy retains independent point storage"), latest.Cast<FMOVINPointCloudFrameData>()->points[0], FVector(100, 200, 300));
	TestEqual(TEXT("Blueprint copy retains independent point storage"), data->frame_data.points[0], FVector(100, 200, 300));

	FLiveLinkFrameDataStruct next(FMOVINPointCloudFrameData::StaticStruct());
	next.Cast<FMOVINPointCloudFrameData>()->points = {FVector(700, 800, 900)};
	next.Cast<FMOVINPointCloudFrameData>()->frame = 43;
	using worker = ULiveLinkBasicFrameInterpolationProcessor::FLiveLinkBasicFrameInterpolationProcessorWorker;
	worker::FGenericInterpolateOptions options;
	FLiveLinkFrameDataStruct interpolated;
	worker::GenericInterpolate(0.75, options, latest, next, interpolated);
	TestTrue(TEXT("Basic interpolation keeps a complete nearest cloud"), interpolated.Cast<FMOVINPointCloudFrameData>()->points == next.Cast<FMOVINPointCloudFrameData>()->points);
	TestEqual(TEXT("Basic interpolation retains matching frame number"), interpolated.Cast<FMOVINPointCloudFrameData>()->frame, 43);

	FLiveLinkSubjectFrameData wrong_role;
	wrong_role.StaticData.InitializeWith(role->GetStaticDataStruct(), nullptr);
	wrong_role.FrameData.InitializeWith(FLiveLinkBaseFrameData::StaticStruct(), nullptr);
	TestFalse(TEXT("Base frame cannot be evaluated as a point cloud"), role->InitializeBlueprintData(wrong_role, output));
	return true;
}

#endif

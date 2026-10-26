// Copyright 2025 MOVIN. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "MOVINLiveLinkSource.h"
#include "MOVINPointCloudRole.h"
#include "Features/IModularFeatures.h"
#include "ILiveLinkClient.h"
#include "LiveLinkPresetTypes.h"
#include "LiveLinkSourceSettings.h"
#include "LiveLinkSubjectSettings.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMOVINPointCloudPresetTest, "MOVIN.PointCloud.PresetAndRecreation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMOVINPointCloudPresetTest::RunTest(const FString& parameters) {
	auto* subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	auto* probe = FUdpSocketBuilder(TEXT("MOVINCloudPresetPort")).AsNonBlocking()
		.BoundToEndpoint(FIPv4Endpoint(FIPv4Address::InternalLoopback, 0)).Build();
	auto endpoint = subsystem->CreateInternetAddr();
	probe->GetAddress(*endpoint);
	const auto port = endpoint->GetPort();
	probe->Close();
	subsystem->DestroySocket(probe);

	auto& client = IModularFeatures::Get().GetModularFeature<ILiveLinkClient>(ILiveLinkClient::ModularFeatureName);
	auto source = MakeShared<FMOVINLiveLinkSource>(port);
	const auto id = client.AddSource(source);
	// A mode change clears a new subject's first frame when LiveLink caches its settings.
	client.GetSourceSettings(id)->Mode = ELiveLinkSourceMode::EngineTime;
	const FLiveLinkSubjectKey key(id, FName(*FString::Printf(TEXT("MOVINPointCloud_%d"), port)));
	FLiveLinkSubjectPreset preset;
	preset.Key = key;
	preset.Role = UMOVINPointCloudRole::StaticClass();
	preset.Settings = NewObject<ULiveLinkSubjectSettings>(GetTransientPackage());
	preset.Settings->Role = preset.Role;
	preset.bEnabled = true;
	TestTrue(TEXT("Restore point cloud subject preset before streaming"), client.CreateSubject(preset));
	TestTrue(TEXT("Restored subject already has the point cloud role"), client.GetSubjectRole_AnyThread(key) == UMOVINPointCloudRole::StaticClass());
	FLiveLinkSubjectFrameData evaluated;
	TestFalse(TEXT("Restored subject has no frame until the stream starts"), client.EvaluateFrameFromSource_AnyThread(key, UMOVINPointCloudRole::StaticClass(), evaluated));

	auto* socket = FUdpSocketBuilder(TEXT("MOVINCloudPresetSender")).AsNonBlocking()
		.BoundToEndpoint(FIPv4Endpoint(FIPv4Address::InternalLoopback, 0)).Build();
	auto send_cloud = [&](int32 sequence, const FVector& point) {
		TArray<uint8> bytes;
		for (const ANSICHAR* text : {"/MOVIN/PointCloud", ",iiiiifff"}) {
			bytes.Append(reinterpret_cast<const uint8*>(text), FCStringAnsi::Strlen(text) + 1);
			while (bytes.Num() % 4 != 0) { bytes.Add(0); }
		}
		auto word = [&](uint32 value) {
			bytes.Add(value >> 24); bytes.Add(value >> 16); bytes.Add(value >> 8); bytes.Add(value);
		};
		for (const auto value : {sequence, 1, 0, 1, 1}) { word(uint32(value)); }
		for (const float value : {float(point.X), float(point.Y), float(point.Z)}) {
			uint32 bits;
			FMemory::Memcpy(&bits, &value, sizeof(bits));
			word(bits);
		}
		int32 sent = 0;
		TestTrue(TEXT("Cloud datagram sends"), socket->SendTo(bytes.GetData(), bytes.Num(), sent, *endpoint));
		TestEqual(TEXT("Whole cloud datagram sends"), sent, bytes.Num());
		const auto until = FPlatformTime::Seconds() + 2;
		auto received = false;
		do {
			FPlatformProcess::Sleep(.01f);
			client.ForceTick();
			received = client.EvaluateFrameFromSource_AnyThread(key, UMOVINPointCloudRole::StaticClass(), evaluated);
		} while (!received && FPlatformTime::Seconds() < until);
		TestTrue(TEXT("One cloud packet publishes after preset restoration or subject removal"), received);
		if (received) {
			const auto* data = evaluated.FrameData.Cast<FMOVINPointCloudFrameData>();
			TestNotNull(TEXT("Evaluated frame retains point cloud data"), data);
			if (data) {
				TestEqual(TEXT("First packet retains its sequence"), data->frame, sequence);
				TestTrue(TEXT("First packet retains its points"), data->points == TArray<FVector>{FVector(point.Z, point.X, point.Y) * 100});
			}
		}
	};

	send_cloud(100, FVector(1, 2, 3));
	client.RemoveSubject_AnyThread(key);
	client.ForceTick();
	TestTrue(TEXT("Removed cloud subject leaves the client"), client.GetSubjectRole_AnyThread(key).Get() == nullptr);
	send_cloud(101, FVector(4, 5, 6));

	client.RemoveSubject_AnyThread(key);
	client.ForceTick();
	TestTrue(TEXT("Restore a point cloud preset after prior streaming"), client.CreateSubject(preset));
	send_cloud(102, FVector(7, 8, 9));

	socket->Close();
	subsystem->DestroySocket(socket);
	client.RemoveSource(id);
	source->RequestSourceShutdown();
	client.ForceTick();
	TestFalse(TEXT("Preset test releases the source port"), FMOVINLiveLinkSource::IsPortInUse(port));
	return true;
}

#endif

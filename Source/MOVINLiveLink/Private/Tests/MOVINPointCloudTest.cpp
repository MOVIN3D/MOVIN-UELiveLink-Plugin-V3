#if WITH_DEV_AUTOMATION_TESTS
#include "MOVINPointCloud.h"
#include "Misc/AutomationTest.h"

#include <limits>

namespace {
    TArray<uint8> cloud_packet(int32 sequence, int32 total, int32 index, int32 chunks, int32 count, int32 first) {
        TArray<uint8> bytes;
        constexpr ANSICHAR address[] = "/MOVIN/PointCloud";
        bytes.Append(reinterpret_cast<const uint8*>(address), sizeof(address));
        while (bytes.Num() % 4 != 0) { bytes.Add(0); }
        constexpr ANSICHAR prefix[] = ",iiiii";
        bytes.Append(reinterpret_cast<const uint8*>(prefix), sizeof(prefix) - 1);
        for (auto i = 0; i < count * 3; ++i) { bytes.Add('f'); }
        bytes.Add(0);
        while (bytes.Num() % 4 != 0) { bytes.Add(0); }
        auto word = [&](uint32 value) {
            bytes.Add(value >> 24); bytes.Add(value >> 16); bytes.Add(value >> 8); bytes.Add(value);
        };
        for (const auto value : {sequence, total, index, chunks, count}) { word(uint32(value)); }
        for (auto i = first; i < first + count; ++i) {
            for (const auto value : {float(i) + .25f, -float(i) - .5f, float(i) + 1}) {
                uint32 bits;
                FMemory::Memcpy(&bits, &value, sizeof(bits));
                word(bits);
            }
        }
        return bytes;
    }

    FVector cloud_point(int32 index) {
        return FVector((double(index) + 1) * 100, (double(index) + .25) * 100, (-double(index) - .5) * 100);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMOVINPointCloudParserTest, "MOVIN.Stream.PointCloud.Parser",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FMOVINPointCloudParserTest::RunTest(const FString& Parameters) {
    using result = FMOVINPointCloud::result;
    FMOVINPointCloud state;
    const auto packet = cloud_packet(10, 1, 0, 1, 1, 0);
    TestTrue(TEXT("Exact Studio OSC message parses"), state.receive(packet, TEXT("A"), 0) == result::complete);
    TestEqual(TEXT("Frame number"), state.frame, 10);
    TestTrue(TEXT("Unity meters become Unreal Z,X,Y centimeters"), state.points == TArray<FVector>{cloud_point(0)});
    for (auto length = 0; length < packet.Num(); ++length) {
        const auto truncated = TArray<uint8>(packet.GetData(), length);
        TestTrue(TEXT("Every truncated packet is rejected"), state.receive(truncated, TEXT("A"), .1) == result::invalid);
    }
    auto invalid = packet;
    invalid.Add(0);
    TestTrue(TEXT("Trailing bytes are rejected"), state.receive(invalid, TEXT("A"), .1) == result::invalid);
    invalid = packet; invalid[1] = 'm';
    TestTrue(TEXT("Address is exact"), state.receive(invalid, TEXT("A"), .1) == result::invalid);
    invalid = packet; invalid[18] = 1;
    TestTrue(TEXT("Address padding is zero"), state.receive(invalid, TEXT("A"), .1) == result::invalid);
    invalid = packet; invalid[21] = 'f';
    TestTrue(TEXT("Integer type tags are validated"), state.receive(invalid, TEXT("A"), .1) == result::invalid);
    invalid = packet; invalid[26] = 'i';
    TestTrue(TEXT("Every float type tag is validated"), state.receive(invalid, TEXT("A"), .1) == result::invalid);
    invalid = packet; invalid[30] = 1;
    TestTrue(TEXT("Type tag padding is zero"), state.receive(invalid, TEXT("A"), .1) == result::invalid);
    invalid.Init('f', 64);
    FMemory::Memcpy(invalid.GetData(), packet.GetData(), 20);
    TestTrue(TEXT("Missing type terminator is rejected"), state.receive(invalid, TEXT("A"), .1) == result::invalid);

    auto header = [&](int32 field, int32 value) {
        auto bytes = packet;
        const auto start = 32 + field * 4;
        bytes[start] = uint32(value) >> 24; bytes[start + 1] = uint32(value) >> 16;
        bytes[start + 2] = uint32(value) >> 8; bytes[start + 3] = uint32(value);
        return bytes;
    };
    TestTrue(TEXT("Negative frame"), state.receive(header(0, -1), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Negative total"), state.receive(header(1, -1), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Point allocation cap"), state.receive(header(1, 1000001), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Negative chunk index"), state.receive(header(2, -1), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Index outside chunks"), state.receive(header(2, 1), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Missing chunks"), state.receive(header(3, 0), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Chunk allocation cap"), state.receive(header(3, 65537), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Negative point count"), state.receive(header(4, -1), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Count must match tags and payload"), state.receive(header(4, 0), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Single chunk must contain the whole frame"), state.receive(cloud_packet(11, 2, 0, 1, 1, 0), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Tail must imply an integral stride"), state.receive(cloud_packet(11, 10, 2, 3, 3, 0), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Tail cannot exceed stride"), state.receive(cloud_packet(11, 10, 2, 3, 6, 0), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Nonfinal stride must cover total"), state.receive(cloud_packet(11, 10, 0, 3, 3, 0), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Nonfinal stride cannot leave an empty tail"), state.receive(cloud_packet(11, 10, 0, 3, 5, 0), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Empty chunks cannot belong to a nonempty frame"), state.receive(cloud_packet(11, 2, 0, 2, 0, 0), TEXT("A"), .1) == result::invalid);
    TestTrue(TEXT("Empty frame has exactly one chunk"), state.receive(cloud_packet(11, 0, 0, 2, 0, 0), TEXT("A"), .1) == result::invalid);
    for (const auto value : {std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        invalid = packet;
        uint32 bits;
        FMemory::Memcpy(&bits, &value, sizeof(bits));
        invalid[52] = bits >> 24; invalid[53] = bits >> 16; invalid[54] = bits >> 8; invalid[55] = bits;
        TestTrue(TEXT("Nonfinite coordinates are rejected"), state.receive(invalid, TEXT("A"), .1) == result::invalid);
    }
    TestEqual(TEXT("Malformed packets preserve the published frame"), state.frame, 10);
    TestTrue(TEXT("Malformed packets preserve published points"), state.points == TArray<FVector>{cloud_point(0)});
    TestTrue(TEXT("Empty frame completes"), state.receive(cloud_packet(11, 0, 0, 1, 0, 0), TEXT("A"), .2) == result::complete);
    TestEqual(TEXT("Empty frame clears cloud"), state.points.Num(), 0);
    TestEqual(TEXT("Empty frame keeps its sequence"), state.frame, 11);
    state.reset();
    TestEqual(TEXT("Reset clears sequence"), state.frame, -1);
    TestEqual(TEXT("Reset clears points"), state.points.Num(), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMOVINPointCloudAssemblyTest, "MOVIN.Stream.PointCloud.Assembly",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FMOVINPointCloudAssemblyTest::RunTest(const FString& Parameters) {
    using result = FMOVINPointCloud::result;
    FMOVINPointCloud state;
    TestTrue(TEXT("Initial cloud"), state.receive(cloud_packet(1, 1, 0, 1, 1, 999), TEXT("A"), 0) == result::complete);
    const auto previous = state.points;
    const auto tail = cloud_packet(2, 200, 2, 3, 48, 152);
    const auto first = cloud_packet(2, 200, 0, 3, 76, 0);
    const auto middle = cloud_packet(2, 200, 1, 3, 76, 76);
    TestTrue(TEXT("Tail-first derives the Studio 76-point stride"), state.receive(tail, TEXT("A"), .1) == result::pending);
    TestTrue(TEXT("Incomplete cloud preserves previous output"), state.points == previous && state.frame == 1);
    TestTrue(TEXT("Reordered first chunk"), state.receive(first, TEXT("A"), .2) == result::pending);
    TestTrue(TEXT("Identical duplicate is ignored"), state.receive(first, TEXT("A"), .3) == result::ignored);
    TestTrue(TEXT("Conflicting duplicate is rejected"), state.receive(cloud_packet(2, 200, 0, 3, 76, 1), TEXT("A"), .4) == result::invalid);
    TestTrue(TEXT("Conflicting total is rejected"), state.receive(cloud_packet(2, 201, 1, 3, 76, 76), TEXT("A"), .5) == result::invalid);
    TestTrue(TEXT("Conflicting chunk count is rejected"), state.receive(cloud_packet(2, 200, 1, 4, 50, 50), TEXT("A"), .5) == result::invalid);
    TestTrue(TEXT("Conflicting stride is rejected"), state.receive(cloud_packet(2, 200, 1, 3, 80, 80), TEXT("A"), .5) == result::invalid);
    TestTrue(TEXT("Missing middle completes the frame"), state.receive(middle, TEXT("A"), .6) == result::complete);
    TestEqual(TEXT("Complete cloud count"), state.points.Num(), 200);
    TestEqual(TEXT("Complete cloud sequence"), state.frame, 2);
    for (auto i = 0; i < state.points.Num(); ++i) {
        TestTrue(TEXT("Every reordered point retains its index"), state.points[i] == cloud_point(i));
    }
    TestTrue(TEXT("Complete duplicate is ignored"), state.receive(tail, TEXT("A"), .7) == result::ignored);
    TestTrue(TEXT("Conflicting completed duplicate is rejected"), state.receive(cloud_packet(2, 200, 2, 3, 48, 0), TEXT("A"), .8) == result::invalid);
    TestTrue(TEXT("Next incomplete frame"), state.receive(cloud_packet(3, 200, 0, 3, 76, 0), TEXT("A"), .9) == result::pending);
    TestTrue(TEXT("Newer frame replaces an incomplete frame"), state.receive(cloud_packet(4, 2, 0, 1, 2, 10), TEXT("A"), 1) == result::complete);
    TestTrue(TEXT("Delayed missing chunks cannot publish the abandoned frame"), state.receive(cloud_packet(3, 200, 1, 3, 76, 76), TEXT("A"), 1.1) == result::ignored);
    TestTrue(TEXT("Only the newer complete cloud is published"), state.points == TArray<FVector>{cloud_point(10), cloud_point(11)} && state.frame == 4);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMOVINPointCloudIsolationTest, "MOVIN.Stream.PointCloud.Isolation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FMOVINPointCloudIsolationTest::RunTest(const FString& Parameters) {
    using result = FMOVINPointCloud::result;
    FMOVINPointCloud state;
    const auto first = cloud_packet(100, 2, 0, 2, 1, 0);
    const auto last = cloud_packet(100, 2, 1, 2, 1, 1);
    TestTrue(TEXT("First sender begins"), state.receive(first, TEXT("A"), 0) == result::pending);
    TestTrue(TEXT("Another sender cannot finish its cloud"), state.receive(last, TEXT("B"), .1) == result::ignored);
    TestTrue(TEXT("Old sequence is ignored"), state.receive(cloud_packet(99, 2, 1, 2, 1, 1), TEXT("A"), .2) == result::ignored);
    TestTrue(TEXT("Duplicate does not extend ownership"), state.receive(first, TEXT("A"), .9) == result::ignored);
    TestTrue(TEXT("Sender takeover after accepted-chunk inactivity"), state.receive(cloud_packet(0, 2, 1, 2, 1, 20), TEXT("B"), 1) == result::pending);
    TestEqual(TEXT("Takeover does not combine old sender points"), state.frame, -1);
    TestTrue(TEXT("Former sender cannot interfere"), state.receive(first, TEXT("A"), 1.1) == result::ignored);
    TestTrue(TEXT("New sender finishes its own cloud"), state.receive(cloud_packet(0, 2, 0, 2, 1, 10), TEXT("B"), 1.2) == result::complete);
    TestTrue(TEXT("Cloud is isolated by sender"), state.points == TArray<FVector>{cloud_point(10), cloud_point(20)});
    TestTrue(TEXT("Sequence progresses"), state.receive(cloud_packet(100, 1, 0, 1, 1, 30), TEXT("B"), 1.3) == result::complete);
    TestTrue(TEXT("Sequence restart waits for inactivity"), state.receive(cloud_packet(0, 1, 0, 1, 1, 40), TEXT("B"), 2.2) == result::ignored);
    TestTrue(TEXT("Old sequence does not refresh timer"), state.receive(cloud_packet(0, 1, 0, 1, 1, 40), TEXT("B"), 2.4) == result::complete);
    TestTrue(TEXT("Restart cloud is published"), state.points == TArray<FVector>{cloud_point(40)} && state.frame == 0);
    TestTrue(TEXT("A partial cloud times out"), state.receive(cloud_packet(1, 2, 0, 2, 1, 0), TEXT("B"), 2.5) == result::pending);
    TestTrue(TEXT("A late tail starts fresh after inactivity"), state.receive(cloud_packet(1, 2, 1, 2, 1, 1), TEXT("B"), 3.6) == result::pending);
    TestEqual(TEXT("Timed-out first chunk cannot complete the cloud"), state.frame, 0);
    TestTrue(TEXT("Resent first chunk completes the restarted assembly"), state.receive(cloud_packet(1, 2, 0, 2, 1, 0), TEXT("B"), 3.7) == result::complete);
    return true;
}
#endif

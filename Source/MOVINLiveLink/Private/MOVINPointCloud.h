#pragma once

#include "CoreMinimal.h"

// Owned by the source's receive thread. Published points remain valid until complete/reset.
class FMOVINPointCloud {
    int32 current_frame = -1;
    FString current_sender;
    double accepted_at = 0;
    int32 chunks = 0;
    int32 stride = 0;
    TSet<int32> received;
    TArray<FVector> assembling;

public:
    enum class result { invalid, ignored, pending, complete };

    result receive(const TArray<uint8>& bytes, const FString& sender, double now);
    void reset();

    int32 frame = -1;
    TArray<FVector> points;
};

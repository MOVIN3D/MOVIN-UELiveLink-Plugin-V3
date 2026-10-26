#include "MOVINPointCloud.h"

#include <cstring>

FMOVINPointCloud::result FMOVINPointCloud::receive(const TArray<uint8>& bytes, const FString& sender, double now) {
    constexpr ANSICHAR address[] = "/MOVIN/PointCloud";
    constexpr auto address_size = (sizeof(address) + 3) & ~size_t(3);
    if (bytes.Num() > 65507 || bytes.Num() < int32(address_size) ||
        FMemory::Memcmp(bytes.GetData(), address, sizeof(address)) != 0) {
        return result::invalid;
    }
    for (auto i = int32(sizeof(address)); i < int32(address_size); ++i) {
        if (bytes[i] != 0) {
            return result::invalid;
        }
    }

    const auto* tags = bytes.GetData() + address_size;
    const auto* terminator = static_cast<const uint8*>(std::memchr(tags, 0, bytes.Num() - address_size));
    if (terminator == nullptr) {
        return result::invalid;
    }
    const auto tag_count = int32(terminator - tags);
    const auto tag_size = (tag_count + 4) & ~3;
    auto offset = int32(address_size) + tag_size;
    if (offset + 20 > bytes.Num()) {
        return result::invalid;
    }
    for (auto i = tag_count; i < tag_size; ++i) {
        if (tags[i] != 0) {
            return result::invalid;
        }
    }

    auto word = [&]() {
        const auto value = (uint32(bytes[offset]) << 24) | (uint32(bytes[offset + 1]) << 16) |
            (uint32(bytes[offset + 2]) << 8) | uint32(bytes[offset + 3]);
        offset += 4;
        return value;
    };
    int32 header[5];
    for (auto& value : header) {
        const auto bits = word();
        FMemory::Memcpy(&value, &bits, sizeof(value));
    }
    const auto sequence = header[0];
    const auto total = header[1];
    const auto index = header[2];
    const auto chunk_count = header[3];
    const auto count = header[4];
    if (sequence < 0 || total < 0 || total > 1000000 || chunk_count <= 0 || chunk_count > 65536 ||
        index < 0 || index >= chunk_count || count < 0 || count > total ||
        tag_count != 6 + 3 * count || bytes.Num() - offset != 12 * count ||
        FMemory::Memcmp(tags, ",iiiii", 6) != 0) {
        return result::invalid;
    }
    for (auto i = 6; i < tag_count; ++i) {
        if (tags[i] != 'f') {
            return result::invalid;
        }
    }

    auto chunk_stride = count;
    if (total == 0) {
        if (index != 0 || chunk_count != 1 || count != 0) {
            return result::invalid;
        }
    } else if (count == 0 || chunk_count > total) {
        return result::invalid;
    } else if (chunk_count == 1) {
        if (count != total) {
            return result::invalid;
        }
    } else {
        if (index == chunk_count - 1) {
            if ((total - count) % (chunk_count - 1) != 0) {
                return result::invalid;
            }
            chunk_stride = (total - count) / (chunk_count - 1);
        }
        if (chunk_stride < count || int64(chunk_stride) * (chunk_count - 1) >= total ||
            int64(chunk_stride) * chunk_count < total) {
            return result::invalid;
        }
    }

    TArray<FVector> chunk;
    chunk.Reserve(count);
    for (auto i = 0; i < count; ++i) {
        float xyz[3];
        for (auto& value : xyz) {
            const auto bits = word();
            FMemory::Memcpy(&value, &bits, sizeof(value));
            if (!FMath::IsFinite(value)) {
                return result::invalid;
            }
        }
        chunk.Emplace(double(xyz[2]) * 100, double(xyz[0]) * 100, double(xyz[1]) * 100);
    }

    const auto expired = now - accepted_at >= 1;
    if (current_frame >= 0 && !expired) {
        if (sender != current_sender || sequence < current_frame) {
            return result::ignored;
        }
        if (sequence == current_frame) {
            const auto& cloud = received.Num() == chunks ? points : assembling;
            if (total != cloud.Num() || chunk_count != chunks || chunk_stride != stride) {
                return result::invalid;
            }
            if (received.Contains(index)) {
                const auto start = index * stride;
                for (auto i = 0; i < count; ++i) {
                    if (cloud[start + i] != chunk[i]) {
                        return result::invalid;
                    }
                }
                return result::ignored;
            }
        }
    }

    if (current_frame < 0 || expired || sequence != current_frame) {
        current_frame = sequence;
        current_sender = sender;
        chunks = chunk_count;
        stride = chunk_stride;
        received.Reset();
        assembling.SetNumUninitialized(total);
    }
    const auto start = index * stride;
    for (auto i = 0; i < count; ++i) {
        assembling[start + i] = chunk[i];
    }
    received.Add(index);
    accepted_at = now;
    if (received.Num() == chunks) {
        points = MoveTemp(assembling);
        frame = current_frame;
        return result::complete;
    }
    return result::pending;
}

void FMOVINPointCloud::reset() {
    frame = -1;
    points.Reset();
    current_frame = -1;
    current_sender.Reset();
    accepted_at = 0;
    chunks = 0;
    stride = 0;
    received.Reset();
    assembling.Reset();
}

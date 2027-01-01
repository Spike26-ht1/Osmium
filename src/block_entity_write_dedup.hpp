#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace osmium::block_entity_write_dedup {

inline constexpr std::size_t payload_bytes = 64;
using Payload = std::array<std::uint8_t, payload_bytes>;

inline bool checked_add(uintptr_t base, uintptr_t offset, uintptr_t& result) noexcept {
    if (!base || offset > std::numeric_limits<uintptr_t>::max() - base) return false;
    result = base + offset;
    return true;
}

inline bool descriptor_entry(uintptr_t begin, uintptr_t end,
                             int32_t mesh_index, uintptr_t& result) noexcept {
    if (!begin || end < begin || mesh_index < 0) return false;
    const uintptr_t bytes = end - begin;
    if ((bytes & 0x0fu) != 0u) return false;
    const uintptr_t count = bytes >> 4u;
    if (static_cast<uintptr_t>(mesh_index) >= count) return false;
    const uintptr_t index = static_cast<uintptr_t>(mesh_index);
    if (index > (std::numeric_limits<uintptr_t>::max() - begin) / 16u) return false;
    result = begin + index * 16u;
    return result <= std::numeric_limits<uintptr_t>::max() - sizeof(uintptr_t);
}

inline bool slot_address(uintptr_t buffer, int32_t slot, uintptr_t& result) noexcept {
    if (!buffer || slot < 0) return false;
    const uintptr_t index = static_cast<uintptr_t>(slot);
    if (index > (std::numeric_limits<uintptr_t>::max() - buffer) / payload_bytes) return false;
    result = buffer + index * payload_bytes;
    return result <= std::numeric_limits<uintptr_t>::max() - payload_bytes;
}

struct Request {
    volatile std::uint8_t* owner_flag = nullptr;
    volatile std::uint8_t* descriptor_flag = nullptr;
    std::uint32_t flags = 0;
    const void* transform_source = nullptr;
    void* transform_destination = nullptr;
    const void* auxiliary_source = nullptr;
    void* auxiliary_destination = nullptr;
    std::uint32_t value = 0;
    void* descriptor_value = nullptr;
    std::uint8_t mode = 0;
};

struct Result {
    bool transform_skipped = false;
    bool auxiliary_skipped = false;
    bool transform_written = false;
    bool auxiliary_written = false;
};

inline bool apply(const Request& request, Result& result) noexcept {
    result = {};
    if (!request.owner_flag || !request.descriptor_flag) return false;
    if (request.mode > 1u) return false;
    if (request.value && !request.descriptor_value) return false;

    const std::uint8_t owner_before = *request.owner_flag;
    const std::uint8_t descriptor_before = *request.descriptor_flag;
    const bool copy_payloads = (request.flags & 1u) != 0u;

    Payload transform{};
    Payload auxiliary{};
    bool transform_same = false;
    bool auxiliary_same = false;

    if (copy_payloads) {
        if (!request.transform_source || !request.transform_destination ||
            !request.auxiliary_destination ||
            (request.mode == 1u && !request.auxiliary_source)) return false;

        // Snapshot every source before the first destination write. The two
        // destinations may alias either source in the native buffer layout.
        std::memcpy(transform.data(), request.transform_source, payload_bytes);
        const void* auxiliary_snapshot = transform.data();
        if (request.mode == 1u) {
            std::memcpy(auxiliary.data(), request.auxiliary_source, payload_bytes);
            auxiliary_snapshot = auxiliary.data();
        }

        // Compare directly against destinations instead of copying the old
        // destination contents into two additional stack payloads.
        transform_same = std::memcmp(transform.data(), request.transform_destination,
                                     payload_bytes) == 0;
        auxiliary_same = std::memcmp(auxiliary_snapshot, request.auxiliary_destination,
                                     payload_bytes) == 0;
    }

    // Match native flag semantics. All source payloads were captured above.
    *request.owner_flag = static_cast<std::uint8_t>((owner_before | request.flags) & 1u);
    *request.descriptor_flag = static_cast<std::uint8_t>((descriptor_before | request.flags) & 1u);

    if (copy_payloads) {
        if (transform_same) {
            result.transform_skipped = true;
        } else {
            std::memcpy(request.transform_destination, transform.data(), payload_bytes);
            result.transform_written = true;
        }
        const void* auxiliary_snapshot = request.mode == 1u
            ? static_cast<const void*>(auxiliary.data())
            : static_cast<const void*>(transform.data());
        if (auxiliary_same) {
            result.auxiliary_skipped = true;
        } else {
            std::memcpy(request.auxiliary_destination, auxiliary_snapshot, payload_bytes);
            result.auxiliary_written = true;
        }
    }

    if (request.value) std::memcpy(request.descriptor_value, &request.value, sizeof(request.value));
    return true;
}

} // namespace osmium::block_entity_write_dedup

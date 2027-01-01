#include "block_entity_write_dedup.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <limits>

using namespace osmium::block_entity_write_dedup;

int main() {
    uintptr_t address = 0;
    assert(descriptor_entry(0x1000, 0x1040, 2, address) && address == 0x1020);
    assert(!descriptor_entry(0x1000, 0x1040, -1, address));
    assert(!descriptor_entry(0x1000, 0x1040, 4, address));
    assert(!descriptor_entry(0x1000, 0x1041, 0, address));
    assert(!descriptor_entry(std::numeric_limits<uintptr_t>::max() - 7u,
                             std::numeric_limits<uintptr_t>::max(), 0, address));

    assert(slot_address(0x2000, 0, address) && address == 0x2000);
    assert(slot_address(0x2000, 2, address) && address == 0x2080);
    assert(!slot_address(0x2000, -1, address));
    assert(!slot_address(std::numeric_limits<uintptr_t>::max() - 16u, 1, address));

    Payload source{};
    Payload same_transform{};
    Payload same_auxiliary{};
    for (std::size_t i = 0; i < source.size(); ++i) {
        source[i] = static_cast<std::uint8_t>(i * 3u);
        same_transform[i] = source[i];
        same_auxiliary[i] = source[i];
    }
    std::uint8_t owner_flag = 0x80u;
    std::uint8_t descriptor_flag = 0x02u;
    std::uint32_t descriptor_value = 0;
    Request req{
        &owner_flag, &descriptor_flag, 1u,
        source.data(), same_transform.data(), nullptr, same_auxiliary.data(),
        77u, &descriptor_value, 0u
    };
    Result result{};
    assert(apply(req, result));
    assert(result.transform_skipped && result.auxiliary_skipped);
    assert(!result.transform_written && !result.auxiliary_written);
    assert(owner_flag == 1u && descriptor_flag == 1u);
    assert(descriptor_value == 77u);

    Payload changed_transform{};
    Payload unchanged_auxiliary{};
    std::memset(changed_transform.data(), 0x55, changed_transform.size());
    unchanged_auxiliary = source;
    owner_flag = 0;
    descriptor_flag = 0;
    descriptor_value = 0;
    req = Request{
        &owner_flag, &descriptor_flag, 1u,
        source.data(), changed_transform.data(), source.data(), unchanged_auxiliary.data(),
        9u, &descriptor_value, 1u
    };
    assert(apply(req, result));
    assert(!result.transform_skipped && result.transform_written);
    assert(result.auxiliary_skipped && !result.auxiliary_written);
    assert(changed_transform == source);
    assert(unchanged_auxiliary == source);
    assert(owner_flag == 1u && descriptor_flag == 1u && descriptor_value == 9u);

    // Both native source payloads must be snapshotted before either destination
    // is written: the primary destination aliases the auxiliary source here.
    Payload primary_source{};
    Payload aliased_aux_source{};
    Payload auxiliary_destination{};
    std::memset(primary_source.data(), 0x11, primary_source.size());
    std::memset(aliased_aux_source.data(), 0x22, aliased_aux_source.size());
    auxiliary_destination = aliased_aux_source;
    owner_flag = 0;
    descriptor_flag = 0;
    req = Request{
        &owner_flag, &descriptor_flag, 1u,
        primary_source.data(), aliased_aux_source.data(), aliased_aux_source.data(),
        auxiliary_destination.data(), 0u, nullptr, 1u
    };
    assert(apply(req, result));
    assert(result.transform_written && !result.transform_skipped);
    assert(result.auxiliary_skipped && !result.auxiliary_written);
    assert(aliased_aux_source == primary_source);
    for (std::size_t i = 0; i < auxiliary_destination.size(); ++i)
        assert(auxiliary_destination[i] == 0x22u);

    // With flags bit 0 clear, only flags and optional value are updated.
    owner_flag = 0xFEu;
    descriptor_flag = 0xFEu;
    descriptor_value = 0;
    req = Request{&owner_flag, &descriptor_flag, 0u, nullptr, nullptr,
                  nullptr, nullptr, 0u, &descriptor_value, 1u};
    assert(apply(req, result));
    assert(owner_flag == 0u && descriptor_flag == 0u);
    assert(!result.transform_skipped && !result.auxiliary_skipped);
    assert(descriptor_value == 0u);

    // Invalid requests are rejected before any field is modified.
    owner_flag = 0;
    descriptor_flag = 0;
    req.flags = 1u;
    req.transform_source = source.data();
    req.transform_destination = nullptr;
    req.auxiliary_destination = unchanged_auxiliary.data();
    req.mode = 0u;
    assert(!apply(req, result));
    assert(owner_flag == 0u && descriptor_flag == 0u);

    req.transform_destination = changed_transform.data();
    req.mode = 2u;
    assert(!apply(req, result));
    assert(owner_flag == 0u && descriptor_flag == 0u);

    req.mode = 0u;
    req.value = 1u;
    req.descriptor_value = nullptr;
    assert(!apply(req, result));
    assert(owner_flag == 0u && descriptor_flag == 0u);
    return 0;
}

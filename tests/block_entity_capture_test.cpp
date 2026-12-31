#include "block_entity_capture.hpp"

#include <cassert>
#include <cstdint>
#include <limits>

int main() {
    using namespace osmium::block_entity_capture;

    Capture<2> capture;
    assert(capture.draw_calls() == 0);
    assert(!capture.record(0, DrawApi::Elements, 4, 0x1403, 6));
    assert(!capture.record(0x10, DrawApi::Elements, 4, 0x1403, 0));
    assert(!capture.record(0x10, static_cast<DrawApi>(99), 4, 0, 3));

    assert(capture.record(0x10, DrawApi::Elements, 4, 0x1403, 6));
    assert(capture.record(0x10, DrawApi::Elements, 4, 0x1403, 12));
    assert(capture.record(0x20, DrawApi::Arrays, 4, 0, 5));
    assert(capture.draw_calls() == 3);
    assert(capture.indexed_calls() == 2);
    assert(capture.array_calls() == 1);
    assert(capture.index_count() == 18);
    assert(capture.vertex_count() == 5);
    assert(capture.site_count() == 2);
    assert(capture.site(0) && capture.site(0)->calls == 2);
    assert(capture.site(0)->elements == 18);
    assert(capture.site(1) && capture.site(1)->return_pc == 0x20);

    assert(capture.record(0x30, DrawApi::ElementsInstanced, 4, 0x1405, 7, 3));
    assert(capture.site_overflow() == 1);
    assert(capture.index_count() == 39);
    assert(capture.instances() == 6);

    Capture<1> saturated;
    assert(!saturated.record(0x40, DrawApi::Arrays, 4, 0,
                             std::numeric_limits<int64_t>::max(),
                             std::numeric_limits<int64_t>::max()));
    assert(saturated.draw_calls() == 0);
}

#include "platform/bbe_chunk_scope.hpp"

#include <cassert>

int main() {
    using namespace osmium::bbe;
    int geometry_a = 1, builder_a = 2;
    int geometry_b = 3, builder_b = 4;

    assert(current_chunk_build() == nullptr);
    {
        ScopedChunkBuild outer(&geometry_a, &builder_a);
        const auto* outer_context = current_chunk_build();
        assert(outer_context != nullptr);
        assert(outer_context->geometry == &geometry_a);
        assert(outer_context->builder == &builder_a);
        assert(outer_context->previous == nullptr);

        {
            ScopedChunkBuild inner(&geometry_b, &builder_b);
            const auto* inner_context = current_chunk_build();
            assert(inner_context != nullptr && inner_context != outer_context);
            assert(inner_context->geometry == &geometry_b);
            assert(inner_context->builder == &builder_b);
            assert(inner_context->previous == outer_context);
        }

        assert(current_chunk_build() == outer_context);
    }
    assert(current_chunk_build() == nullptr);
}

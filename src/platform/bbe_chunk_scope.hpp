#pragma once

namespace osmium::bbe {

struct ChunkBuildContext {
    const void* geometry;
    void* builder;
    const ChunkBuildContext* previous;
};

namespace detail {
inline thread_local const ChunkBuildContext* active_chunk_build = nullptr;
}

class ScopedChunkBuild {
public:
    ScopedChunkBuild(const void* geometry, void* builder) noexcept
        : context_{geometry, builder, detail::active_chunk_build} {
        detail::active_chunk_build = &context_;
    }

    ~ScopedChunkBuild() {
        detail::active_chunk_build = context_.previous;
    }

    ScopedChunkBuild(const ScopedChunkBuild&) = delete;
    ScopedChunkBuild& operator=(const ScopedChunkBuild&) = delete;

private:
    ChunkBuildContext context_;
};

inline const ChunkBuildContext* current_chunk_build() noexcept {
    return detail::active_chunk_build;
}

} // namespace osmium::bbe

#pragma once
#include <cstdint>
namespace osmium::renderer {
struct LabReport{int result=0;uint32_t faces=0,vertices=0,indices=0,draws=0,pixels=0;uint64_t gpu_bytes=0,cpu_us=0;};
LabReport run_lab(bool borrowDisplay);
}

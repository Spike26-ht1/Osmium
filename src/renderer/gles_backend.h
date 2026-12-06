#pragma once
#include <cstdint>
#include "osmium/api.h"
#include "osmium/native_capture.h"
namespace osmium::renderer {
struct LabReport{int result=0;uint32_t faces=0,vertices=0,indices=0,draws=0,pixels=0;uint64_t gpu_bytes=0,cpu_us=0;};
OSMIUM_API LabReport run_lab(bool borrowDisplay);
struct CaptureReport{int result=0;uint64_t ticket=0,upload=0,secondUpload=0;unsigned occupied=0,vertices=0,indices=0,draws=0,pixels=0;};
OSMIUM_API CaptureReport render_capture_model(const OsmiumNativeSectionV1&,bool borrowDisplay);
}

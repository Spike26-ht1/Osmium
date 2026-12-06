#pragma once
#include <string>
#include "osmium/native_capture.h"
namespace osmium::renderer {
void request_native_capture();bool native_capture_requested();uint64_t claim_native_capture();void finish_native_capture(uint64_t,const OsmiumNativeSectionV1*);
void request_lab();void tick_lab();std::string lab_summary();std::string lab_diagnostics();}

#pragma once

#include "platform/region_readback.h"
#include "eve_viola_native.h"

// Sampling threads share one child for both backends. Only the requested
// client rectangles cross the pipe. Each call has its own transport deadline.
int runCaptureWorker(RegionReader graphics = {});
quint64 captureWorkerCpuNs();
RegionFrame readInCaptureWorker(bool graphics, std::uintptr_t hwnd,
    const QList<std::optional<QRect>>& regions, EveCaptureMetrics* metrics = nullptr);

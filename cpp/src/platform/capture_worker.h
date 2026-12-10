#pragma once

#include "platform/region_readback.h"
#include "eve_viola_native.h"

// A sampling thread reuses one child for both backends. Only the requested
// client rectangles cross the pipe. The scheduler owns all deadlines and IDs.
int runCaptureWorker(RegionReader graphics = {});
quint64 captureWorkerCpuNs();
RegionFrame readInCaptureWorker(bool graphics, std::uintptr_t hwnd,
    const QList<std::optional<QRect>>& regions, EveCaptureMetrics* metrics = nullptr);

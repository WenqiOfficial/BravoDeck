#pragma once
#include "audio/endpoint.h"
#include "recovery.h"
#include "drivers/bravo.h"

namespace deck {
struct ReportLine {
    PCWSTR label;
    wstring value;
};

// A single immutable snapshot backs both the preview and the clipboard.
struct Diagnosis {
    OutputCheck output;
    wstring time, headline, advice, format, route, sessions, signal, asio, progress;
    bool ready{}, volumeBlocked{}, stalled{};
    std::vector<ReportLine> report;
    wstring text() const;
};
Diagnosis diagnose(const Device& device, OutputCheck output, const Asio& asio,
                   const wstring& asioVersion, bool offline = false);
PCWSTR testBlocker(const OutputCheck& output, int asioState);
} // namespace deck

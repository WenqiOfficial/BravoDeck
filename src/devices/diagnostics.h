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
    int asioState{};
    std::vector<ReportLine> report;
    wstring text() const;
};
Diagnosis diagnose(const Device& device, OutputCheck output, const Asio& asio,
                   const wstring& asioVersion, bool offline = false);
PCWSTR testBlocker(const OutputCheck& output, int asioState);

// These readings live only in the open panel. Neither the target nor the
// comparison is persisted in the five-entry history or the shareable report.
struct RecoveryReading {
    wstring time, format;
    PCWSTR connection{L"—"}, clock{L"—"};
    PlaybackState progress{PlaybackState::unchecked};
};
enum class ReviewStage { none, reconnecting, checking, done };
struct RecoveryReview {
    ReviewStage stage{};
    RecoveryMode mode{};
    wstring target;
    RecoveryReading before, after;
    PCWSTR headline{}, advice{};
    void begin(const Device& device, RecoveryMode operation, const Diagnosis& diagnosis);
    bool check(const wstring& selection, DWORD result = ERROR_SUCCESS);
    void finish(const wstring& selection, const Device& device, const Diagnosis& diagnosis);
};
} // namespace deck

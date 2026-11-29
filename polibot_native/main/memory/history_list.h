#pragma once

// What the bot did to people and channels, and which commands were used: the moderation and raid
// reports, kept so that they can be looked up later. A bounded list; the oldest go first.
#include <cstdint>
#include <mutex>
#include <string>
#include "bot_clock.h"
#include "psram_alloc.h"

struct HistoryRecord {
    int64_t when; // wall clock, 0 = unknown
    uint32_t id;  // newest is highest
    char kind;    // 'm' moderation, 'r' raid or lockdown
    char network[33];
    char text[200]; // with the ceiling in bot_settings.cpp, at most about 100 KB of the settings partition
};

class HistoryList {
public:
    void add(const std::string& network, char kind, const std::string& text, const Clock& now, size_t max_entries);
    // Newest first, at most `limit`: those older than `before` (0 = from the newest) whose text or
    // network contains `query` (case is ignored). `more` says whether older ones match too.
    PsramVector<HistoryRecord> search(const std::string& query, uint32_t before, size_t limit, bool& more);
    void clear();
    void forget_older_than(const Clock& now, int days); // those of unknown age stay

    void load(const std::string& path);
    // Written at most every `interval` seconds unless forced
    bool save(const std::string& path, const Clock& now, int interval, bool force);

private:
    std::mutex mutex_;
    PsramVector<HistoryRecord> records_; // oldest first
    uint32_t id_ = 0;
    bool changed_ = false;
    int64_t saved_at_ = 0;
};

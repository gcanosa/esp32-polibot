#pragma once

// What the filters do, apart from what they say: the general settings, and a channel's own over them.
#include <memory>
#include <string>
#include <cJSON.h>
#include "bot_settings.h"

struct FilterRules {
    // config.json: guardian.anti_flood, .anti_caps, .anti_badwords
    bool flood_enabled = true;
    int flood_lines = 4, flood_seconds = 4;
    std::string flood_action = "kick";
    bool caps_enabled = false;
    int caps_min_length = 15, caps_percent = 75;
    std::string caps_action = "warn";
    bool words_enabled = true;
    std::string words_action = "kick";
    // from the "spam" and "raid" settings (BotSettings, which documents them)
    std::string links_action, links_allowed, highlight_action, nick_action, presence_action, join_action, clone_action;
    bool links_channels, links_spare_voiced;
    int highlight_nicks, nick_changes, nick_seconds, presence_count, presence_seconds, presence_minutes;
    int join_count, join_seconds, clone_users, clone_seconds, clone_min_length;

    FilterRules(); // the defaults
};

// Takes what `from` has of anti_flood, anti_caps and anti_badwords; the rest stays as it is
void read_anti_filters(const cJSON* from, FilterRules& rules);
void take_filter_settings(const BotSettings& settings, FilterRules& rules);

// A channel's own settings, {"anti_flood": {...}, "spam": {...}, "raid": {...}}, reduced to what can be
// set for a channel and brought into range: compact JSON, "" if nothing is left
std::string clean_filters(const cJSON* filters);
// The general rules with those over them; null if there are none
std::shared_ptr<const FilterRules> channel_filters(const FilterRules& general, const std::string& filters);

#include "filters.h"
#include <algorithm>
#include <cstring>

namespace {

// The settings a channel may have its own value of, by section
struct Section {
    const char* name;
    const char* keys; // space separated
};
constexpr Section SECTIONS[] = {
    {"anti_flood", "enabled max_lines time_window action"},
    {"anti_caps", "enabled min_length caps_threshold action"},
    {"anti_badwords", "enabled action"},
    {"spam", "links_action links_channels links_spare_voiced links_allowed highlight_action highlight_nicks nick_action nick_changes "
             "nick_seconds presence_action presence_count presence_seconds presence_minutes"},
    {"raid", "join_action join_count join_seconds clone_action clone_users clone_seconds clone_min_length"},
};
constexpr size_t LONGEST_TEXT = 300; // the allowed domains

void read_bool(const cJSON* section, const char* key, bool& into) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(section, key);
    if (cJSON_IsBool(v)) into = cJSON_IsTrue(v);
}

void read_int(const cJSON* section, const char* key, int low, int high, int& into) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(section, key);
    if (cJSON_IsNumber(v)) into = v->valuedouble < low ? low : v->valuedouble > high ? high : (int)v->valuedouble;
}

void read_action(const cJSON* section, std::string& into) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(section, "action");
    if (!cJSON_IsString(v)) return;
    for (const char* known : {"warn", "kick", "ban", "quiet", "escalate", "report"}) {
        if (strcmp(v->valuestring, known) == 0) into = known;
    }
}

} // namespace

FilterRules::FilterRules() { take_filter_settings(BotSettings(), *this); }

void read_anti_filters(const cJSON* from, FilterRules& r) {
    const cJSON* flood = cJSON_GetObjectItemCaseSensitive(from, "anti_flood");
    read_bool(flood, "enabled", r.flood_enabled);
    read_int(flood, "max_lines", 1, 100, r.flood_lines);
    read_int(flood, "time_window", 1, 600, r.flood_seconds);
    read_action(flood, r.flood_action);
    const cJSON* caps = cJSON_GetObjectItemCaseSensitive(from, "anti_caps");
    read_bool(caps, "enabled", r.caps_enabled);
    read_int(caps, "min_length", 1, 400, r.caps_min_length);
    read_int(caps, "caps_threshold", 1, 100, r.caps_percent);
    read_action(caps, r.caps_action);
    const cJSON* words = cJSON_GetObjectItemCaseSensitive(from, "anti_badwords");
    read_bool(words, "enabled", r.words_enabled);
    read_action(words, r.words_action);
}

void take_filter_settings(const BotSettings& s, FilterRules& r) {
    r.links_action = s.links_action;
    r.links_channels = s.links_channels;
    r.links_spare_voiced = s.links_spare_voiced;
    r.links_allowed = s.links_allowed;
    r.highlight_action = s.highlight_action;
    r.highlight_nicks = s.highlight_nicks;
    r.nick_action = s.nick_action;
    r.nick_changes = s.nick_changes;
    r.nick_seconds = s.nick_seconds;
    r.presence_action = s.presence_action;
    r.presence_count = s.presence_count;
    r.presence_seconds = s.presence_seconds;
    r.presence_minutes = s.presence_minutes;
    r.join_action = s.join_action;
    r.join_count = s.join_count;
    r.join_seconds = s.join_seconds;
    r.clone_action = s.clone_action;
    r.clone_users = s.clone_users;
    r.clone_seconds = s.clone_seconds;
    r.clone_min_length = s.clone_min_length;
}

std::string clean_filters(const cJSON* filters) {
    cJSON* clean = cJSON_CreateObject();
    for (const auto& section : SECTIONS) {
        const cJSON* from = cJSON_GetObjectItemCaseSensitive(filters, section.name);
        const std::string keys = " " + std::string(section.keys) + " ";
        cJSON* kept = nullptr;
        const cJSON* v = nullptr;
        cJSON_ArrayForEach(v, from) {
            if (!v->string || keys.find(" " + std::string(v->string) + " ") == std::string::npos) continue;
            if (!cJSON_IsBool(v) && !cJSON_IsNumber(v) && !(cJSON_IsString(v) && strlen(v->valuestring) <= LONGEST_TEXT)) continue;
            if (!kept) kept = cJSON_AddObjectToObject(clean, section.name);
            if (!cJSON_GetObjectItemCaseSensitive(kept, v->string)) cJSON_AddItemToObject(kept, v->string, cJSON_Duplicate(v, 1));
        }
    }
    std::string text;
    if (clean->child) {
        if (char* printed = cJSON_PrintUnformatted(clean)) {
            text = printed;
            cJSON_free(printed);
        }
    }
    cJSON_Delete(clean);
    return text;
}

std::shared_ptr<const FilterRules> channel_filters(const FilterRules& general, const std::string& filters) {
    if (filters.empty()) return nullptr;
    cJSON* own = cJSON_Parse(filters.c_str());
    if (!own) return nullptr;
    auto rules = std::make_shared<FilterRules>(general);
    read_anti_filters(own, *rules);
    // the other sections are read as the general settings are, so the same ranges and choices hold
    BotSettings merged = *g_settings.get();
    apply_bot_settings(own, merged);
    take_filter_settings(merged, *rules);
    cJSON_Delete(own);
    return rules;
}

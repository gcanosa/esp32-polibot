#include "notice_store.h"
#include <cstring>
#include "command_help.h"
#include "irc_text.h"

std::string read_notices(const cJSON* replies, const cJSON* announcements, NoticeBoard& board) {
    std::string problem;
    auto text = [](const cJSON* o, const char* key) -> std::string {
        const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, key);
        return cJSON_IsString(v) ? v->valuestring : "";
    };
    auto note = [&](const std::string& why) {
        if (problem.empty()) problem = why;
    };
    if (replies && (!cJSON_IsArray(replies) || (size_t)cJSON_GetArraySize(replies) > MAX_REPLIES)) {
        note("There can be " + std::to_string(MAX_REPLIES) + " custom replies.");
    }
    if (announcements && (!cJSON_IsArray(announcements) || (size_t)cJSON_GetArraySize(announcements) > MAX_ANNOUNCEMENTS)) {
        note("There can be " + std::to_string(MAX_ANNOUNCEMENTS) + " announcements.");
    }
    const cJSON* entry = nullptr;
    cJSON_ArrayForEach(entry, replies) {
        const std::string channel = text(entry, "channel"), name = irc_lower(text(entry, "name")), said = text(entry, "text");
        std::string why = reply_problem(channel, name, said);
        if (why.empty() && is_command(name)) why = "The bot has a command of that name already.";
        // what cannot work in a hand-edited file is left out
        if (why.empty() && !board.add_reply(text(entry, "network"), channel, name, said)) why = "It could not be added.";
        if (!why.empty()) note("Reply '" + name.substr(0, 30) + "': " + why);
    }
    cJSON_ArrayForEach(entry, announcements) {
        const std::string channel = text(entry, "channel"), said = text(entry, "text");
        const cJSON* minutes_i = cJSON_GetObjectItemCaseSensitive(entry, "minutes");
        const int minutes = cJSON_IsNumber(minutes_i) ? minutes_i->valueint : 0;
        std::string why = announcement_problem(channel, said, minutes);
        if (why.empty() && !board.add_announcement(text(entry, "network"), channel, said, minutes,
                                                   cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(entry, "only_if_active")))) {
            why = "It could not be added.";
        }
        if (!why.empty()) note("Announcement in '" + channel.substr(0, 30) + "': " + why);
    }
    return problem;
}

NoticeStore::NoticeStore(ConfigManager& config_mgr) : config_mgr_(config_mgr) {
    config_mgr_.register_rehash_listener([this](cJSON*) { load(); });
}

void NoticeStore::load() {
    cJSON* replies = config_mgr_.get_item("replies");
    cJSON* announcements = config_mgr_.get_item("announcements");
    {
        std::lock_guard<std::mutex> lock(mutex_);
        board_.clear();
        read_notices(replies, announcements, board_);
    }
    cJSON_Delete(replies);
    cJSON_Delete(announcements);
}

std::string NoticeStore::reply(const std::string& network, const std::string& channel, const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    return board_.reply(network, channel, name);
}

std::vector<std::string> NoticeStore::names(const std::string& network, const std::string& channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    return board_.names(network, channel);
}

PsramVector<Announcement> NoticeStore::announcements(const std::string& network, const std::string& channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    return board_.announcements(network, channel);
}

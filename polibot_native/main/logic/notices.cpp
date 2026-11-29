#include "notices.h"
#include <algorithm>
#include <cstring>
#include <strings.h>
#include "irc_masks.h"

namespace {

bool is(const char* stored, const std::string& value) { return strcasecmp(stored, value.c_str()) == 0; }

// an empty network or channel in an entry means all of them
bool covers(const char* network, const char* channel, const std::string& on, const std::string& in) {
    return (!network[0] || is(network, on)) && (!channel[0] || is(channel, in));
}

bool line_fits(const std::string& text) {
    return !text.empty() && text.size() < sizeof(CustomReply::text) && text.find_first_of(std::string("\r\n\0", 3)) == std::string::npos;
}

template <size_t N>
void copy(char (&field)[N], const std::string& value) {
    memcpy(field, value.c_str(), std::min(value.size(), N - 1));
}

} // namespace

std::string reply_problem(const std::string& channel, const std::string& name, const std::string& text) {
    if (!channel.empty() && !is_channel_name(channel)) return "A channel starts with # or &, or is left empty for all.";
    if (name.empty() || name.size() >= sizeof(CustomReply::name) ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) {
        return "A command name has 1-23 lower case letters, digits, _ or -, without the prefix.";
    }
    return line_fits(text) ? "" : "A reply is one line of 1-399 characters.";
}

std::string announcement_problem(const std::string& channel, const std::string& text, int minutes) {
    if (!is_channel_name(channel)) return "An announcement needs a channel.";
    if (minutes < MIN_ANNOUNCE_MINUTES || minutes > MAX_ANNOUNCE_MINUTES) return "Announcements are 5 minutes to 7 days apart.";
    return line_fits(text) ? "" : "An announcement is one line of 1-399 characters.";
}

std::string fill_reply(const std::string& text, const std::string& nick, const std::string& channel) {
    std::string out = text;
    for (const auto& word : {std::make_pair(std::string("{nick}"), nick), std::make_pair(std::string("{channel}"), channel)}) {
        for (size_t at = out.find(word.first); at != std::string::npos; at = out.find(word.first, at + word.second.size())) {
            out.replace(at, word.first.size(), word.second);
        }
    }
    return out.substr(0, 400);
}

bool NoticeBoard::add_reply(const std::string& network, const std::string& channel, const std::string& name, const std::string& text) {
    CustomReply r = {};
    if (replies_.size() >= MAX_REPLIES || network.size() >= sizeof(r.network) || !reply_problem(channel, name, text).empty()) return false;
    copy(r.network, network);
    copy(r.channel, channel);
    copy(r.name, name);
    copy(r.text, text);
    replies_.push_back(r);
    return true;
}

bool NoticeBoard::add_announcement(const std::string& network, const std::string& channel, const std::string& text, int minutes, bool only_if_active) {
    Announcement a = {};
    if (announcements_.size() >= MAX_ANNOUNCEMENTS || network.size() >= sizeof(a.network) || !announcement_problem(channel, text, minutes).empty()) {
        return false;
    }
    copy(a.network, network);
    copy(a.channel, channel);
    copy(a.text, text);
    a.minutes = minutes;
    a.only_if_active = only_if_active;
    announcements_.push_back(a);
    return true;
}

std::string NoticeBoard::reply(const std::string& network, const std::string& channel, const std::string& name) const {
    const CustomReply* found = nullptr;
    for (const auto& r : replies_) {
        if (!is(r.name, name) || !covers(r.network, r.channel, network, channel)) continue;
        if (!found || (r.channel[0] && !found->channel[0])) found = &r;
    }
    return found ? found->text : "";
}

std::vector<std::string> NoticeBoard::names(const std::string& network, const std::string& channel) const {
    std::vector<std::string> out;
    for (const auto& r : replies_) {
        if (covers(r.network, r.channel, network, channel) && std::find(out.begin(), out.end(), r.name) == out.end()) out.push_back(r.name);
    }
    return out;
}

PsramVector<Announcement> NoticeBoard::announcements(const std::string& network, const std::string& channel) const {
    PsramVector<Announcement> out;
    for (const auto& a : announcements_) {
        if (covers(a.network, a.channel, network, channel)) out.push_back(a);
    }
    return out;
}

uint32_t announcement_key(const Announcement& a) {
    uint32_t hash = 2166136261u; // FNV-1a over what it says and how often
    for (const char* c = a.text; *c; c++) hash = (hash ^ (uint8_t)*c) * 16777619u;
    return (hash ^ (uint32_t)a.minutes) * 16777619u;
}

bool announce_now(AnnounceTimer& timer, const Announcement& a, int64_t now, uint32_t spoken) {
    if (now < timer.due) return false;
    const bool say = !a.only_if_active || spoken != timer.spoken;
    timer.due = now + (int64_t)a.minutes * 60;
    timer.spoken = spoken;
    return say;
}

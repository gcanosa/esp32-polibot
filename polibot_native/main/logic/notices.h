#pragma once

// Replies to commands of the owner's own ("!rules"), and messages said every so often. No ESP-IDF, so
// it can be tested on a PC. Fixed-size records in external RAM. No locking: the owner does that.
#include <cstdint>
#include <string>
#include <vector>
#include "psram_alloc.h"

constexpr size_t MAX_REPLIES = 40, MAX_ANNOUNCEMENTS = 20;
constexpr int MIN_ANNOUNCE_MINUTES = 5, MAX_ANNOUNCE_MINUTES = 7 * 1440;

struct CustomReply {
    char network[33]; // "" = every network
    char channel[65]; // "" = every channel, and in private
    char name[24];    // the command, without the prefix, in lower case
    char text[400];
};

struct Announcement {
    char network[33]; // "" = every network
    char channel[65];
    char text[400];
    int minutes;
    bool only_if_active; // said only if somebody has spoken since the last time
};

// Empty if the entry can work, otherwise why not
std::string reply_problem(const std::string& channel, const std::string& name, const std::string& text);
std::string announcement_problem(const std::string& channel, const std::string& text, int minutes);

// "{nick}" and "{channel}" in a reply stand for who asked and where
std::string fill_reply(const std::string& text, const std::string& nick, const std::string& channel);

class NoticeBoard {
public:
    // False if the list is full or the entry cannot work
    bool add_reply(const std::string& network, const std::string& channel, const std::string& name, const std::string& text);
    bool add_announcement(const std::string& network, const std::string& channel, const std::string& text, int minutes, bool only_if_active);
    // The reply to `name` in `channel` ("" = in private), "" if there is none. A channel's own entry
    // goes before one for every channel.
    std::string reply(const std::string& network, const std::string& channel, const std::string& name) const;
    std::vector<std::string> names(const std::string& network, const std::string& channel) const;
    PsramVector<Announcement> announcements(const std::string& network, const std::string& channel) const;
    void clear() {
        replies_.clear();
        announcements_.clear();
    }

private:
    PsramVector<CustomReply> replies_;
    PsramVector<Announcement> announcements_;
};

// One announcement in one channel
struct AnnounceTimer {
    uint32_t key = 0;     // which announcement
    int64_t due = 0;      // seconds
    uint32_t spoken = 0;  // lines said in the channel when it was last due
};

uint32_t announcement_key(const Announcement& a);
// True when it is to be said now; the timer moves on by one interval either way
bool announce_now(AnnounceTimer& timer, const Announcement& a, int64_t now, uint32_t spoken);

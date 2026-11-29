// IRCClient: a channel's ban and mute lists as the server has them, fetched when the panel asks
#include "irc_client.h"
#include "irc_internal.h"
#include "record_file.h"
#include <algorithm>
#include <cstdlib>

static constexpr int ASK_GAP = 3; // seconds between two requests for the same channel

static ListedBan listed_ban(char mode, const std::string& mask, const std::string& by, int64_t when) {
    ListedBan ban = {};
    ban.mode = mode;
    record::set(ban.mask, mask);
    record::set(ban.by, by.substr(0, by.find('!')));
    ban.when = when;
    return ban;
}

bool IRCClient::request_ban_list(const std::string& channel) {
    const auto cfg = settings();
    bool quiets;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        auto it = channels_.find(irc_lower(channel));
        if (!registered_ || it == channels_.end()) return false;
        ServerBans& bans = it->second.bans;
        if (seconds_now() - bans.asked < ASK_GAP) return true;
        // mutes kept in a list of their own (+q on Solanum); elsewhere they are bans, or q means owner
        quiets = cfg->quiet_mode.rfind("+q ", 0) == 0 && support_.list_modes.find('q') != std::string::npos &&
                 support_.prefix_modes.find('q') == std::string::npos;
        bans.asked = seconds_now();
        bans.loading.clear();
        bans.loading_total = 0;
        bans.waiting = quiets ? 2 : 1;
    }
    send_raw("MODE " + channel + " +b");
    if (quiets) send_raw("MODE " + channel + " +q");
    return true;
}

// 367 <me> <channel> <mask> [<who> <when>]      368 ends it
// 728 <me> <channel> q <mask> <who> <when>      729 ends it
bool IRCClient::on_ban_list(const std::string& command, const std::vector<std::string>& args, const std::string& trailing) {
    if (args.size() < 2) return true;
    std::vector<std::string> words(args.begin() + 2, args.end());
    const bool quiet = command[0] == '7';
    if (quiet && !words.empty()) words.erase(words.begin()); // the mode letter
    const bool end = command == "368" || command == "729";
    if (!end && !trailing.empty()) words.push_back(trailing);
    std::lock_guard<std::mutex> lock(state_mutex_);
    auto it = channels_.find(irc_lower(args[1]));
    if (it == channels_.end() || !it->second.bans.waiting) return true; // nobody asked
    ServerBans& bans = it->second.bans;
    if (end) {
        // shown at each end: a server may refuse the second list and never end it
        bans.entries = bans.loading;
        bans.total = bans.loading_total;
        bans.loaded = true;
        if (--bans.waiting == 0) bans.loading = PsramVector<ListedBan>();
    } else if (!words.empty()) {
        bans.loading_total++;
        if (bans.loading.size() < ServerBans::MAX) {
            bans.loading.push_back(listed_ban(quiet ? 'q' : 'b', words[0], words.size() > 1 ? words[1] : "",
                                              words.size() > 2 ? strtoll(words[2].c_str(), nullptr, 10) : 0));
        }
    }
    return true;
}

// Keeps a fetched list in step with the changes the bot sees
void IRCClient::note_listed_ban(ChannelState& state, const ModeChange& change, const std::string& by) {
    ServerBans& bans = state.bans;
    if (!bans.loaded || change.param.empty()) return;
    const auto found = std::find_if(bans.entries.begin(), bans.entries.end(),
                                    [&](const ListedBan& b) { return b.mode == change.mode && change.param == b.mask; });
    if (change.add) {
        if (found != bans.entries.end()) return;
        bans.total++;
        if (bans.entries.size() < ServerBans::MAX) bans.entries.push_back(listed_ban(change.mode, change.param, by, bot_clock().epoch));
    } else if (found != bans.entries.end()) {
        bans.entries.erase(found);
        if (bans.total) bans.total--;
    }
}

bool IRCClient::ban_list_snapshot(const std::string& channel, ServerBans& out, int& most) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    auto it = channels_.find(irc_lower(channel));
    if (it == channels_.end()) return false;
    out = it->second.bans;
    most = support_.ban_max;
    return true;
}

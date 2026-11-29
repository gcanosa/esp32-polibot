// IRCClient: the owner's own replies, and announcements
#include "irc_client.h"
#include "irc_internal.h"
#include "notice_store.h"
#include <algorithm>

static constexpr int ANNOUNCE_LOOK = 10; // seconds between two looks for announcements that are due

bool IRCClient::custom_command(Command& c) {
    // asked in private, only the replies meant for every channel answer
    const std::string channel = !c.is_pm && !c.target.empty() ? c.target : "";
    const std::string text = g_notices.reply(name_, channel, c.name);
    if (text.empty()) return false;
    send_privmsg(c.reply_to, fill_reply(text, c.nick, channel));
    return true;
}

void IRCClient::note_spoken(const std::string& channel) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    auto it = channels_.find(irc_lower(channel));
    if (it != channels_.end()) it->second.spoken++;
}

// The first one comes an interval after the bot has joined, so that restarting says nothing
void IRCClient::announce() {
    const int64_t now = seconds_now();
    if (now - announce_check_ < ANNOUNCE_LOOK) return;
    announce_check_ = now;
    for (const auto& channel : get_joined_channels()) { // never the report channel
        const PsramVector<Announcement> wanted = g_notices.announcements(name_, channel);
        std::vector<std::string> due;
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            auto it = channels_.find(irc_lower(channel));
            if (it == channels_.end()) continue;
            ChannelState& state = it->second;
            std::vector<AnnounceTimer> timers; // those still wanted
            for (const auto& a : wanted) {
                AnnounceTimer timer{announcement_key(a), now + (int64_t)a.minutes * 60, state.spoken};
                for (const auto& old : state.announced) {
                    if (old.key == timer.key) timer = old;
                }
                if (announce_now(timer, a, now, state.spoken)) due.push_back(a.text);
                timers.push_back(timer);
            }
            state.announced = timers;
        }
        for (const auto& text : due) send_privmsg(channel, text);
    }
}

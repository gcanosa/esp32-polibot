// Who is in a channel, what the bot has banned or muted there (and lifting it), and who is listed
#include "web_server.h"
#include "access_list.h"
#include "bot_memory.h"
#include "irc_masks.h"
#include <algorithm>
#include <strings.h>

namespace {

struct Listed {
    std::vector<std::string> who, masks; // of the list entries and the auto-kick entries, in the order sent
    bool op_admins = false;
};

// The channel's list entries and auto-kick entries, for those who may change them
Listed add_lists(cJSON* res, const std::string& network, const std::string& channel) {
    Listed listed;
    cJSON* access = cJSON_AddArrayToObject(res, "access");
    for (char mode : {'o', 'h', 'v', 'x'}) {
        const char letter[2] = {mode, '\0'};
        for (const auto& who : g_guardian.access_entries(network, channel, mode)) {
            cJSON* item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "mode", letter);
            cJSON_AddStringToObject(item, "who", who.c_str());
            cJSON_AddItemToArray(access, item);
            listed.who.push_back(who);
        }
    }
    cJSON* akicks = cJSON_AddArrayToObject(res, "akicks");
    for (const auto& a : g_guardian.get_akicks()) {
        if ((!a.network.empty() && strcasecmp(a.network.c_str(), network.c_str())) ||
            (!a.channel.empty() && strcasecmp(a.channel.c_str(), channel.c_str()))) continue;
        cJSON* item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "mask", a.mask.c_str());
        cJSON_AddStringToObject(item, "channel", a.channel.c_str()); // "" = all channels
        cJSON_AddStringToObject(item, "reason", a.reason.c_str());
        cJSON_AddItemToArray(akicks, item);
        listed.masks.push_back(a.mask);
    }
    listed.op_admins = g_guardian.auto_modes(network, channel).admins;
    return listed;
}

// Which of them mean this member, by position
void add_matches(cJSON* item, const Listed& listed, const std::string& hostmask, const Identity& who) {
    cJSON* matches = cJSON_AddArrayToObject(item, "auto");
    for (size_t i = 0; i < listed.who.size(); i++) {
        if (access_means(listed.who[i], hostmask, who.account, who.user)) cJSON_AddItemToArray(matches, cJSON_CreateNumber(i));
    }
    if (listed.op_admins && who.level >= get_role_level("admin")) cJSON_AddTrueToObject(item, "admin_op");
    if (who.level >= get_role_level("mod")) return; // staff are never auto-kicked
    cJSON* kicks = cJSON_AddArrayToObject(item, "akick");
    for (size_t i = 0; i < listed.masks.size(); i++) {
        // real names are not kept, so entries by real name show against nobody
        if (akick_means(listed.masks[i], hostmask, who.account, "")) cJSON_AddItemToArray(kicks, cJSON_CreateNumber(i));
    }
}

// The server's own ban and mute lists, as last asked for
void add_server_bans(cJSON* res, IRCClient& client, const std::string& channel) {
    ServerBans bans;
    int most = 0;
    if (!client.ban_list_snapshot(channel, bans, most)) return;
    cJSON* server = cJSON_AddObjectToObject(res, "server_bans");
    cJSON_AddBoolToObject(server, "loaded", bans.loaded);
    cJSON_AddBoolToObject(server, "waiting", bans.waiting > 0);
    cJSON_AddNumberToObject(server, "total", bans.total);
    cJSON_AddNumberToObject(server, "most", most);
    cJSON* list = cJSON_AddArrayToObject(server, "entries");
    for (const auto& b : bans.entries) {
        cJSON* item = cJSON_CreateObject();
        const std::string mode = std::string("+") + b.mode + " " + b.mask;
        cJSON_AddStringToObject(item, "mode", mode.c_str());
        cJSON_AddStringToObject(item, "by", b.by);
        cJSON_AddNumberToObject(item, "when", b.when);
        cJSON_AddBoolToObject(item, "mute", b.mode == 'q' || client.is_mute(mode));
        cJSON_AddItemToArray(list, item);
    }
}

} // namespace

// {"action": "channel_view", "network", "channel"}, asked only while the panel shows a channel
esp_err_t WebServer::channel_view(httpd_req_t* req, IRCClient& client, const std::string& channel, bool admin) {
    PsramVector<Member> members;
    int op = -1;
    std::string topic;
    bool halfops = false;
    const bool joined = client.channel_snapshot(channel, members, op, topic, halfops);

    cJSON* res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "joined", joined);
    cJSON_AddNumberToObject(res, "op", op);
    cJSON_AddStringToObject(res, "topic", topic.c_str());
    cJSON_AddStringToObject(res, "me", client.current_nick().c_str());
    cJSON_AddBoolToObject(res, "halfop", halfops);
    cJSON_AddBoolToObject(res, "admin", admin);
    const Listed listed = admin ? add_lists(res, client.name(), channel) : Listed();
    cJSON* list = cJSON_AddArrayToObject(res, "members");
    for (const auto& m : members) {
        cJSON* item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "nick", m.nick);
        cJSON_AddStringToObject(item, "modes", m.modes);
        cJSON_AddStringToObject(item, "host", m.userhost);
        cJSON_AddItemToArray(list, item);
        if (!m.userhost[0]) continue; // nothing more is known yet
        const std::string hostmask = std::string(m.nick) + "!" + m.userhost;
        const Identity who = g_security_mgr.identify(client.name(), m.nick, hostmask, channel);
        if (!who.account.empty()) cJSON_AddStringToObject(item, "account", who.account.c_str());
        if (admin) add_matches(item, listed, hostmask, who);
    }
    cJSON* bans = cJSON_AddArrayToObject(res, "bans");
    const Clock now = bot_clock();
    for (const auto& r : g_memory.bans.in_channel(client.name(), channel)) {
        cJSON* item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "mode", r.mode);
        cJSON_AddStringToObject(item, "nick", r.nick);
        // seconds left; 0 = until lifted, -1 = timed, waiting for the clock
        cJSON_AddNumberToObject(item, "left", r.deadline > 0 ? std::max<int64_t>(r.deadline - now.steady, 1) : r.deadline);
        cJSON_AddBoolToObject(item, "mute", client.is_mute(r.mode));
        cJSON_AddItemToArray(bans, item);
    }
    add_server_bans(res, client, channel);
    if (admin) { // the channel's own filter settings
        const std::string own = g_guardian.get_channel_config(client.name(), channel).filters;
        cJSON_AddItemToObject(res, "filters", own.empty() ? cJSON_CreateObject() : cJSON_Parse(own.c_str()));
    }
    return send_json(req, res, 200);
}

// {"action": "ban_lift", "network", "channel", "mode"}: moderators lift mutes, administrators bans too
esp_err_t WebServer::ban_lift(httpd_req_t* req, const cJSON* body, IRCClient& client, const std::string& channel,
                              const std::string& user, bool admin) {
    cJSON* mode_i = cJSON_GetObjectItemCaseSensitive(body, "mode");
    const std::string mode = cJSON_IsString(mode_i) ? mode_i->valuestring : "";
    if (!admin && !client.is_mute(mode)) return send_message(req, 403, "Administrator permission required to lift a ban.");
    const auto result = client.lift_ban(channel, mode);
    if (result.first) client.report(ReportKind::moderation, user + " (web panel): " + result.second);
    return send_message(req, result.first ? 200 : 400, result.second);
}

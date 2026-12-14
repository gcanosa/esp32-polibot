#include "guardian.h"
#include "auto_modes.h"
#include "mode_lock.h"
#include "spam.h"
#include <esp_timer.h>
#include <esp_log.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <strings.h>

static const char* TAG = "GUARDIAN";

GuardianEngine::GuardianEngine(ConfigManager& config_mgr, SecurityManager& security_mgr)
    : config_mgr_(config_mgr), security_mgr_(security_mgr) {
    config_mgr_.register_rehash_listener([this](cJSON* root) {
        this->on_rehash(root);
    });
}

void GuardianEngine::load_rules() {
    std::lock_guard<std::mutex> lock(mutex_);
    cJSON* root = config_mgr_.get_root();
    if (!root) return;

    cJSON* g = cJSON_GetObjectItemCaseSensitive(root, "guardian");

    // What the filters do
    FilterRules general;
    read_anti_filters(g, general);
    take_filter_settings(*g_settings.get(), general);
    filters_ = std::make_shared<const FilterRules>(general);

    if (cJSON_IsObject(g)) {
        // What the filters say
        auto reason = [&](const char* filter, std::string& into, const char* fallback) {
            cJSON* section = cJSON_GetObjectItemCaseSensitive(g, filter);
            if (!cJSON_IsObject(section)) return;
            cJSON* kr = cJSON_GetObjectItemCaseSensitive(section, "kick_reason");
            into = cJSON_IsString(kr) ? kr->valuestring : fallback;
        };
        reason("anti_flood", flood_kick_reason_, "Flood protection triggered");
        reason("anti_caps", caps_kick_reason_, "Excessive caps detected");
        reason("anti_badwords", badwords_kick_reason_, "Forbidden term detected");

        // Anti-Badwords
        cJSON* bw = cJSON_GetObjectItemCaseSensitive(g, "anti_badwords");
        if (cJSON_IsObject(bw)) {
            cJSON* words = cJSON_GetObjectItemCaseSensitive(bw, "words");
            global_badwords_.clear();
            if (cJSON_IsArray(words)) {
                int sz = cJSON_GetArraySize(words);
                for (int i = 0; i < sz; i++) {
                    cJSON* w = cJSON_GetArrayItem(words, i);
                    if (w && w->valuestring) {
                        std::string word = w->valuestring;
                        std::transform(word.begin(), word.end(), word.begin(), ::tolower);
                        global_badwords_.push_back(word);
                    }
                }
            }
        }

        // Auto op admins
        cJSON* ao = cJSON_GetObjectItemCaseSensitive(g, "auto_op_admins");
        auto_op_admins_ = ao ? cJSON_IsTrue(ao) : true;

        load_access_locked(g);

        akicks_.clear();
        cJSON* entry = nullptr;
        cJSON_ArrayForEach(entry, cJSON_GetObjectItemCaseSensitive(g, "akick")) {
            auto text = [&](const char* key) -> std::string {
                cJSON* v = cJSON_GetObjectItemCaseSensitive(entry, key);
                return cJSON_IsString(v) ? v->valuestring : "";
            };
            AkickEntry a{text("network"), text("channel"), text("mask"), text("reason")};
            // a mask that matches everybody would empty the channel
            if (akick_mask_ok(a.mask) && akicks_.size() < MAX_AKICKS) akicks_.push_back(a);
        }

        // Channel settings
        channel_settings_.clear();
        cJSON* chs = cJSON_GetObjectItemCaseSensitive(g, "channel_settings");
        if (cJSON_IsObject(chs)) {
            cJSON* ch = nullptr;
            cJSON_ArrayForEach(ch, chs) {
                if (ch->string) {
                    std::string ch_name = ch->string;
                    std::transform(ch_name.begin(), ch_name.end(), ch_name.begin(), ::tolower);
                    ChannelGuardianConfig cfg;

                    cJSON* dyn = cJSON_GetObjectItemCaseSensitive(ch, "dynamic_limit");
                    if (cJSON_IsObject(dyn)) {
                        cJSON* en = cJSON_GetObjectItemCaseSensitive(dyn, "enabled");
                        cJSON* off = cJSON_GetObjectItemCaseSensitive(dyn, "offset");
                        cJSON* ml = cJSON_GetObjectItemCaseSensitive(dyn, "min_limit");
                        cfg.dynamic_limit.enabled = en ? cJSON_IsTrue(en) : true;
                        cfg.dynamic_limit.offset = cJSON_IsNumber(off) ? limit_slots(off) : 3;
                        cfg.dynamic_limit.min_limit = cJSON_IsNumber(ml) ? limit_slots(ml) : 5;
                    }

                    cJSON* em = cJSON_GetObjectItemCaseSensitive(ch, "entrymsg");
                    if (cJSON_IsObject(em)) {
                        cJSON* en = cJSON_GetObjectItemCaseSensitive(em, "enabled");
                        cJSON* nt = cJSON_GetObjectItemCaseSensitive(em, "notice");
                        cJSON* msg = cJSON_GetObjectItemCaseSensitive(em, "message");
                        cfg.entrymsg.enabled = en ? cJSON_IsTrue(en) : false;
                        cfg.entrymsg.notice = nt ? cJSON_IsTrue(nt) : true;
                        cfg.entrymsg.message = (msg && msg->valuestring) ? msg->valuestring : "";
                    }

                    cJSON* words = cJSON_GetObjectItemCaseSensitive(ch, "badwords");
                    if (cJSON_IsArray(words)) {
                        int sz = cJSON_GetArraySize(words);
                        for (int i = 0; i < sz; i++) {
                            cJSON* w = cJSON_GetArrayItem(words, i);
                            if (w && w->valuestring) {
                                std::string word = w->valuestring;
                                std::transform(word.begin(), word.end(), word.begin(), ::tolower);
                                cfg.badwords.push_back(word);
                            }
                        }
                    }

                    cJSON* lk = cJSON_GetObjectItemCaseSensitive(ch, "lockdown");
                    cfg.lockdown = lk ? cJSON_IsTrue(lk) : false;
                    cfg.auto_lockdown = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(ch, "auto_lockdown"));

                    cJSON* voice = cJSON_GetObjectItemCaseSensitive(ch, "timed_voice");
                    cfg.timed_voice.enabled = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(voice, "enabled"));
                    cJSON* minutes = cJSON_GetObjectItemCaseSensitive(voice, "minutes");
                    if (cJSON_IsNumber(minutes)) cfg.timed_voice.minutes = std::min(std::max(minutes->valueint, 1), MAX_VOICE_MINUTES);
                    cJSON* op = cJSON_GetObjectItemCaseSensitive(ch, "auto_op");
                    if (cJSON_IsBool(op)) cfg.auto_op = cJSON_IsTrue(op);
                    cJSON* topic = cJSON_GetObjectItemCaseSensitive(ch, "topic_lock");
                    cJSON* kept = cJSON_GetObjectItemCaseSensitive(topic, "topic");
                    cfg.topic_lock = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(topic, "enabled"));
                    if (cJSON_IsString(kept)) cfg.topic = kept->valuestring;
                    cJSON* modes = cJSON_GetObjectItemCaseSensitive(ch, "mode_lock");
                    if (cJSON_IsString(modes)) cfg.mode_lock = clean_mode_lock(modes->valuestring);
                    cfg.filters = clean_filters(cJSON_GetObjectItemCaseSensitive(ch, "filters"));
                    cfg.rules = channel_filters(*filters_, cfg.filters);

                    channel_settings_[ch_name] = cfg;
                }
            }
        }
    }
    cJSON_Delete(root);
    ESP_LOGI(TAG, "Guardian rules loaded.");
}

void GuardianEngine::on_rehash(cJSON* root) {
    load_rules();
    std::lock_guard<std::mutex> lock(mutex_);
    messages_.clear();
    ESP_LOGI(TAG, "Guardian message history reset via rehash.");
}

static std::string rules_key(const std::string& network, const std::string& channel) {
    std::string key = network + "/" + channel;
    std::transform(key.begin(), key.end(), key.begin(), ::tolower);
    return key;
}

const ChannelGuardianConfig* GuardianEngine::find_channel_locked(const std::string& network, const std::string& channel) const {
    for (const auto& key : {rules_key(network, channel), irc_lower(channel)}) {
        auto it = channel_settings_.find(key);
        if (it != channel_settings_.end()) return &it->second;
    }
    return nullptr;
}

ChannelGuardianConfig GuardianEngine::get_channel_config(const std::string& network, const std::string& channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    const ChannelGuardianConfig* stored = find_channel_locked(network, channel);
    return stored ? *stored : ChannelGuardianConfig();
}

const std::shared_ptr<const FilterRules>& GuardianEngine::filters_locked(const std::string& network, const std::string& channel) const {
    const ChannelGuardianConfig* stored = find_channel_locked(network, channel);
    return stored && stored->rules ? stored->rules : filters_;
}

std::shared_ptr<const FilterRules> GuardianEngine::filters(const std::string& network, const std::string& channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    return filters_locked(network, channel);
}

bool GuardianEngine::save_channel_config(const std::string& network, const std::string& channel, const ChannelGuardianConfig& cfg) {
    const std::string ch_lower = rules_key(network, channel);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        ChannelGuardianConfig& stored = channel_settings_[ch_lower];
        stored = cfg;
        stored.rules = channel_filters(*filters_, cfg.filters);
    }

    cJSON* ch_obj = cJSON_CreateObject();
    cJSON* dyn = cJSON_CreateObject();
    cJSON_AddBoolToObject(dyn, "enabled", cfg.dynamic_limit.enabled);
    cJSON_AddNumberToObject(dyn, "offset", cfg.dynamic_limit.offset);
    cJSON_AddNumberToObject(dyn, "min_limit", cfg.dynamic_limit.min_limit);
    cJSON_AddItemToObject(ch_obj, "dynamic_limit", dyn);

    cJSON* em = cJSON_CreateObject();
    cJSON_AddBoolToObject(em, "enabled", cfg.entrymsg.enabled);
    cJSON_AddBoolToObject(em, "notice", cfg.entrymsg.notice);
    cJSON_AddStringToObject(em, "message", cfg.entrymsg.message.c_str());
    cJSON_AddItemToObject(ch_obj, "entrymsg", em);

    cJSON* bw = cJSON_CreateArray();
    for (const auto& w : cfg.badwords) {
        cJSON_AddItemToArray(bw, cJSON_CreateString(w.c_str()));
    }
    cJSON_AddItemToObject(ch_obj, "badwords", bw);
    cJSON_AddBoolToObject(ch_obj, "lockdown", cfg.lockdown);
    cJSON_AddBoolToObject(ch_obj, "auto_lockdown", cfg.lockdown && cfg.auto_lockdown);
    cJSON* voice = cJSON_AddObjectToObject(ch_obj, "timed_voice");
    cJSON_AddBoolToObject(voice, "enabled", cfg.timed_voice.enabled);
    cJSON_AddNumberToObject(voice, "minutes", cfg.timed_voice.minutes);
    if (cfg.auto_op >= 0) cJSON_AddBoolToObject(ch_obj, "auto_op", cfg.auto_op == 1);
    if (cfg.topic_lock || !cfg.topic.empty()) {
        cJSON* topic = cJSON_AddObjectToObject(ch_obj, "topic_lock");
        cJSON_AddBoolToObject(topic, "enabled", cfg.topic_lock);
        cJSON_AddStringToObject(topic, "topic", cfg.topic.c_str());
    }
    if (!cfg.mode_lock.empty()) cJSON_AddStringToObject(ch_obj, "mode_lock", cfg.mode_lock.c_str());
    if (!cfg.filters.empty()) cJSON_AddItemToObject(ch_obj, "filters", cJSON_Parse(cfg.filters.c_str()));

    return config_mgr_.update([&](cJSON* root) {
        cJSON* g = cJSON_GetObjectItemCaseSensitive(root, "guardian");
        if (!g) g = cJSON_AddObjectToObject(root, "guardian");
        cJSON* chs = cJSON_GetObjectItemCaseSensitive(g, "channel_settings");
        if (!chs) chs = cJSON_AddObjectToObject(g, "channel_settings");
        cJSON_DeleteItemFromObjectCaseSensitive(chs, ch_lower.c_str());
        cJSON_AddItemToObject(chs, ch_lower.c_str(), ch_obj);
        return true;
    });
}

AutoModeRules GuardianEngine::auto_modes(const std::string& network, const std::string& channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    const ChannelGuardianConfig* stored = find_channel_locked(network, channel);
    AutoModeRules rules;
    rules.admins = stored && stored->auto_op >= 0 ? stored->auto_op == 1 : auto_op_admins_;
    rules.listed = access_.any(network, channel);
    if (stored) {
        rules.voice_minutes = stored->timed_voice.enabled ? stored->timed_voice.minutes : 0;
        rules.lockdown = stored->lockdown;
    }
    return rules;
}

std::vector<std::string> GuardianEngine::get_global_badwords() {
    std::lock_guard<std::mutex> lock(mutex_);
    return global_badwords_;
}

std::vector<AkickEntry> GuardianEngine::get_akicks() {
    std::lock_guard<std::mutex> lock(mutex_);
    return akicks_;
}

static bool same(const std::string& a, const std::string& b) { return strcasecmp(a.c_str(), b.c_str()) == 0; }

static bool applies(const AkickEntry& a, const std::string& network, const std::string& channel) {
    return (a.network.empty() || same(a.network, network)) && (a.channel.empty() || same(a.channel, channel));
}

bool GuardianEngine::akicks_name(const std::string& network, const std::string& channel, const char* kind) {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::any_of(akicks_.begin(), akicks_.end(), [&](const AkickEntry& a) {
        return applies(a, network, channel) && strncasecmp(a.mask.c_str(), kind, strlen(kind)) == 0;
    });
}

bool GuardianEngine::akick_match(const std::string& network, const std::string& channel, const std::string& hostmask, const std::string& account,
                                 const std::string& realname, AkickEntry& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& a : akicks_) {
        if (applies(a, network, channel) && akick_means(a.mask, hostmask, account, realname)) {
            out = a;
            return true;
        }
    }
    return false;
}

// Writes the list to guardian.akick and saves; call without holding mutex_
static bool save_akicks(ConfigManager& config_mgr, const std::vector<AkickEntry>& list) {
    return config_mgr.update([&](cJSON* root) {
        cJSON* g = cJSON_GetObjectItemCaseSensitive(root, "guardian");
        if (!g) g = cJSON_AddObjectToObject(root, "guardian");
        cJSON_DeleteItemFromObjectCaseSensitive(g, "akick");
        cJSON* arr = cJSON_AddArrayToObject(g, "akick");
        for (const auto& a : list) {
            cJSON* o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "network", a.network.c_str());
            cJSON_AddStringToObject(o, "channel", a.channel.c_str());
            cJSON_AddStringToObject(o, "mask", a.mask.c_str());
            cJSON_AddStringToObject(o, "reason", a.reason.c_str());
            cJSON_AddItemToArray(arr, o);
        }
        return true;
    });
}

bool GuardianEngine::add_akick(const AkickEntry& entry) {
    std::lock_guard<std::mutex> saving(list_saving_);
    std::vector<AkickEntry> list = get_akicks();
    auto it = std::find_if(list.begin(), list.end(), [&](const AkickEntry& a) {
        return same(a.network, entry.network) && same(a.channel, entry.channel) && same(a.mask, entry.mask);
    });
    if (it != list.end()) *it = entry;
    else if (list.size() >= MAX_AKICKS) return false;
    else list.push_back(entry);
    if (!save_akicks(config_mgr_, list)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    akicks_ = list;
    return true;
}

bool GuardianEngine::remove_akick(const std::string& network, const std::string& channel, const std::string& mask) {
    std::lock_guard<std::mutex> saving(list_saving_);
    std::vector<AkickEntry> list = get_akicks();
    const size_t before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const AkickEntry& a) {
        // an entry written in the panel for every network (empty) can be removed from any of them
        return (a.network.empty() || same(a.network, network)) && same(a.channel, channel) && same(a.mask, mask);
    }), list.end());
    if (list.size() == before || !save_akicks(config_mgr_, list)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    akicks_ = list;
    return true;
}

GuardianAction GuardianEngine::verdict_locked(const std::string& action, const std::string& reason, const std::string& channel,
                                              const std::string& nick, const std::string& offender, const BotSettings& settings) {
    GuardianAction act;
    act.type = action;
    act.channel = channel;
    act.nick = nick;
    act.reason = reason;
    if (action == "ban") act.seconds = settings.ban_minutes * 60;
    if (action == "quiet") act.seconds = settings.quiet_minutes * 60;
    if (action == "escalate") {
        const int offence = strikes_.add(offender, esp_timer_get_time() / 1000000, settings.strike_reset_minutes * 60);
        const std::vector<std::string> steps = parse_steps(settings.escalation_steps);
        act.type = steps.empty() ? "kick" : steps[std::min<size_t>(offence, steps.size()) - 1];
        if (act.type == "quiet") act.seconds = settings.escalate_quiet_minutes * 60;
        if (act.type == "ban") act.seconds = settings.escalate_ban_minutes * 60;
        act.reason += " (offence " + std::to_string(offence) + ")";
    }
    return act;
}

bool GuardianEngine::spared(const std::string& network, const std::string& nick, const std::string& hostmask, const std::string& channel) {
    const Identity who = security_mgr_.identify(network, nick, hostmask, channel);
    if (who.level >= get_role_level("mod")) return true;
    return listed_modes(network, channel, hostmask, who.account, who.user) & AUTO_EXEMPT;
}

std::vector<GuardianAction> GuardianEngine::inspect_message(const std::string& network, const std::string& channel, const std::string& nick, const std::string& hostmask,
                                                            const std::string& message, const LineContext& line) {
    std::vector<GuardianAction> actions;

    if (spared(network, nick, hostmask, channel)) return actions;

    const auto settings = g_settings.get();
    const int64_t now_sec = esp_timer_get_time() / 1000000;
    // counted by user@host, so that changing nickname does not start a new count
    const std::string who = user_host(hostmask).empty() ? nick : user_host(hostmask);
    const std::string room = irc_lower(network + "/" + channel);
    const std::string offender = room + ":" + irc_lower(who);

    std::lock_guard<std::mutex> lock(mutex_);
    const FilterRules& rules = *filters_locked(network, channel);

    // 1. Anti-Flood Check
    if (rules.flood_enabled) {
        const int recent = messages_.hit(offender, now_sec, rules.flood_seconds + 1);
        if (recent > rules.flood_lines) {
            actions.push_back(verdict_locked(rules.flood_action, flood_kick_reason_, channel, nick, offender, *settings));
            messages_.clear(offender);
            ESP_LOGW(TAG, "Flood tripped by %s in %s (%d lines in %ds)", nick.c_str(), channel.c_str(), recent, rules.flood_seconds);
            return actions;
        }
    }

    const std::string text = plain_text(message);

    // 2. Anti-Badwords Check
    if (rules.words_enabled) {
        const std::string msg_lower = irc_lower(text);

        // the channel's own words after the global ones, neither list copied
        const ChannelGuardianConfig* stored = find_channel_locked(network, channel);
        auto found = [&](const std::vector<std::string>& words) -> const std::string* {
            for (const auto& w : words) {
                if (!w.empty() && msg_lower.find(w) != std::string::npos) return &w;
            }
            return nullptr;
        };
        const std::string* word = found(global_badwords_);
        if (!word && stored) word = found(stored->badwords);
        if (word) {
            actions.push_back(verdict_locked(rules.words_action, badwords_kick_reason_ + " (" + *word + ")", channel, nick, offender, *settings));
            ESP_LOGW(TAG, "Badword '%s' tripped by %s in %s", word->c_str(), nick.c_str(), channel.c_str());
            return actions;
        }
    }

    // 3. Advertising: addresses and other channels
    if (rules.links_action != "off" && !(rules.links_spare_voiced && line.voiced)) {
        const std::string advert = find_advert(message, channel, rules.links_channels, rules.links_allowed);
        if (!advert.empty()) {
            actions.push_back(verdict_locked(rules.links_action, settings->links_reason + " (" + advert.substr(0, 60) + ")", channel, nick, offender, *settings));
            return actions;
        }
    }

    // 4. Naming many of those present at once
    if (rules.highlight_action != "off" && line.named >= rules.highlight_nicks) {
        actions.push_back(verdict_locked(rules.highlight_action, settings->highlight_reason, channel, nick, offender, *settings));
        return actions;
    }

    // 5. Anti-Caps Check
    if (rules.caps_enabled) {
        size_t letters = 0;
        size_t caps = 0;
        for (char c : text) {
            if (std::isalpha((unsigned char)c)) {
                letters++;
                if (std::isupper((unsigned char)c)) {
                    caps++;
                }
            }
        }
        if (letters >= (size_t)rules.caps_min_length) {
            int pct = (caps * 100) / letters;
            if (pct >= rules.caps_percent) {
                actions.push_back(verdict_locked(rules.caps_action, caps_kick_reason_, channel, nick, offender, *settings));
                ESP_LOGW(TAG, "Caps (%d%%) tripped by %s in %s", pct, nick.c_str(), channel.c_str());
                return actions;
            }
        }
    }

    // 6. The same text from several users
    if (rules.clone_action != "off" && (int)message.size() >= rules.clone_min_length) {
        const std::vector<std::string> nicks = clones_.add(room, who, nick, message, now_sec, rules.clone_users, rules.clone_seconds);
        if (nicks.empty()) return actions;
        if (rules.clone_action == "report" || rules.clone_action == "lockdown") {
            std::string names;
            for (const auto& n : nicks) names += (names.empty() ? "" : ", ") + n;
            actions.push_back(verdict_locked(rules.clone_action, "Same text from several users: " + names.substr(0, 200), channel, nick, offender, *settings));
        } else {
            for (const auto& n : nicks) {
                // strikes of the earlier senders are counted by nickname: their host is not kept here
                const std::string key = n == nick ? offender : room + ":" + irc_lower(n);
                actions.push_back(verdict_locked(rules.clone_action, "Repeated text flood", channel, n, key, *settings));
            }
        }
    }

    return actions;
}
std::vector<GuardianAction> GuardianEngine::on_user_join(const std::string& network, const std::string& channel, const std::string& nick, const std::string& hostmask,
                                                         const std::string& realname, bool count_for_raid) {
    std::vector<GuardianAction> actions;
    const Identity who = security_mgr_.identify(network, nick, hostmask, channel);
    const bool staff = who.level >= get_role_level("mod");

    // Auto-kick list
    AkickEntry listed;
    if (!staff && akick_match(network, channel, hostmask, who.account, realname, listed)) {
        GuardianAction act;
        act.type = "akick";
        act.channel = channel;
        act.nick = nick;
        act.mode = listed.mask;
        act.reason = listed.reason.empty() ? "You are on the auto-kick list" : listed.reason;
        actions.push_back(act);
    }

    // Join flood (counted even for the listed ones: they are part of a raid too)
    if (count_for_raid && !spared(network, nick, hostmask, channel)) {
        std::lock_guard<std::mutex> lock(mutex_);
        const FilterRules& rules = *filters_locked(network, channel);
        const std::string room = irc_lower(network + "/" + channel);
        const int joins = rules.join_action == "off" ? 0 : joins_.hit(room, esp_timer_get_time() / 1000000, rules.join_seconds);
        if (joins && joins >= rules.join_count) {
            joins_.clear(room);
            GuardianAction act;
            act.type = rules.join_action;
            act.channel = channel;
            act.reason = "Join flood: " + std::to_string(joins) + " joins within " + std::to_string(rules.join_seconds) + "s";
            actions.push_back(act);
        }
    }
    if (!actions.empty() && actions.front().type == "akick") return actions;

    // Per-channel entry message
    ChannelGuardianConfig ch_cfg = get_channel_config(network, channel);
    if (ch_cfg.entrymsg.enabled && !ch_cfg.entrymsg.message.empty()) {
        GuardianAction act;
        act.type = ch_cfg.entrymsg.notice ? "notice" : "privmsg";
        act.target = nick;
        act.message = ch_cfg.entrymsg.message;
        actions.push_back(act);
    }

    return actions;
}

std::vector<GuardianAction> GuardianEngine::on_nick_change(const std::string& network, const std::vector<std::string>& channels, const std::string& nick,
                                                           const std::string& hostmask) {
    std::vector<GuardianAction> actions;
    const auto settings = g_settings.get();
    // staff in any of the channels are left alone altogether
    for (const auto& channel : channels) {
        if (security_mgr_.has_permission(network, nick, hostmask, "mod", channel)) return actions;
    }
    const std::string who = user_host(hostmask).empty() ? nick : user_host(hostmask);
    bool reported = false;

    for (const auto& channel : channels) {
        if (spared(network, nick, hostmask, channel)) continue;
        const std::string offender = irc_lower(network + "/" + channel + ":" + who);
        std::lock_guard<std::mutex> lock(mutex_);
        const FilterRules& rules = *filters_locked(network, channel);
        if (rules.nick_action == "off") continue;
        if (churn_.hit("nick " + offender, esp_timer_get_time() / 1000000, rules.nick_seconds) <= rules.nick_changes) continue;
        churn_.clear("nick " + offender);
        if (rules.nick_action == "report") {
            if (reported) continue; // once is enough
            reported = true;
        }
        actions.push_back(verdict_locked(rules.nick_action, settings->nick_reason, channel, nick, offender, *settings));
    }
    return actions;
}

std::vector<GuardianAction> GuardianEngine::on_presence(const std::string& network, const std::string& channel, const std::string& nick,
                                                        const std::string& hostmask, bool joined) {
    std::vector<GuardianAction> actions;
    const auto settings = g_settings.get();
    if (spared(network, nick, hostmask, channel)) return actions;
    const std::string who = user_host(hostmask).empty() ? nick : user_host(hostmask);
    const std::string offender = irc_lower(network + "/" + channel + ":" + who);

    std::lock_guard<std::mutex> lock(mutex_);
    const FilterRules& rules = *filters_locked(network, channel);
    if (rules.presence_action == "off") return actions;
    const int count = churn_.hit("stay " + offender, esp_timer_get_time() / 1000000, rules.presence_seconds);
    if (!joined || count <= rules.presence_count) return actions;
    churn_.clear("stay " + offender);
    GuardianAction act = verdict_locked(rules.presence_action, settings->presence_reason, channel, nick, offender, *settings);
    act.seconds = rules.presence_minutes * 60;
    actions.push_back(act);
    return actions;
}

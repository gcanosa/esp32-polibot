#pragma once

// The custom replies and announcements of config.json ("replies" and "announcements"), as every
// connection reads them
#include <mutex>
#include "config_manager.h"
#include "notices.h"

class NoticeStore {
public:
    explicit NoticeStore(ConfigManager& config_mgr);
    void load();

    std::string reply(const std::string& network, const std::string& channel, const std::string& name);
    std::vector<std::string> names(const std::string& network, const std::string& channel);
    PsramVector<Announcement> announcements(const std::string& network, const std::string& channel);

private:
    ConfigManager& config_mgr_;
    std::mutex mutex_;
    NoticeBoard board_;
};

extern NoticeStore g_notices;

// Reads the two lists into `board`; empty if every entry works, otherwise why the first one does not
std::string read_notices(const cJSON* replies, const cJSON* announcements, NoticeBoard& board);

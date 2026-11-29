// What the bot did: looking it up, and emptying the list
#include "web_server.h"
#include "bot_memory.h"

static constexpr size_t PAGE = 60; // entries per answer

// {"action": "history", "query", "before": id of the oldest entry already shown} for moderators,
// {"action": "history_clear"} for administrators
esp_err_t WebServer::history_action(httpd_req_t* req, const cJSON* body, const std::string& action, const std::string& user, int level) {
    if (action == "history_clear") {
        if (level < get_role_level("admin")) return send_message(req, 403, "Administrator permission required.");
        g_memory.history.clear();
        g_irc_manager.report(ReportKind::system, user + " (web panel) emptied the moderation history.");
        return send_message(req, 200, "The history is empty.");
    }
    if (level < get_role_level("mod")) return send_message(req, 403, "Moderator permission required.");
    cJSON* query_i = cJSON_GetObjectItemCaseSensitive(body, "query");
    cJSON* before_i = cJSON_GetObjectItemCaseSensitive(body, "before");
    bool more = false;
    const auto found = g_memory.history.search(cJSON_IsString(query_i) ? query_i->valuestring : "",
                                               cJSON_IsNumber(before_i) ? (uint32_t)before_i->valuedouble : 0, PAGE, more);
    cJSON* res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "more", more);
    cJSON_AddBoolToObject(res, "enabled", g_settings.get()->history_enabled);
    cJSON* list = cJSON_AddArrayToObject(res, "entries");
    for (const auto& r : found) {
        cJSON* item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "id", r.id);
        cJSON_AddNumberToObject(item, "when", r.when);
        cJSON_AddStringToObject(item, "kind", r.kind == 'r' ? "raid" : "moderation");
        cJSON_AddStringToObject(item, "network", r.network);
        cJSON_AddStringToObject(item, "text", r.text);
        cJSON_AddItemToArray(list, item);
    }
    return send_json(req, res, 200);
}

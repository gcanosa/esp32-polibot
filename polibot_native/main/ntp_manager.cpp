#include "ntp_manager.h"
#include <esp_log.h>
#include <esp_sntp.h>
#include <time.h>
#include <sys/time.h>
#include <cstring>

static const char* TAG = "NTP";

static void time_sync_notification_cb(struct timeval* tv) {
    ESP_LOGI(TAG, "SNTP time synchronized with server!");
}

NtpManager::NtpManager(ConfigManager& config_mgr) : config_mgr_(config_mgr) {
    config_mgr_.register_rehash_listener([this](cJSON* root) {
        this->on_rehash(root);
    });
}

NtpManager::~NtpManager() {
    stop();
}

void NtpManager::load_config_locked() {
    cJSON* root = config_mgr_.get_root();
    if (!root) return;

    cJSON* ntp = cJSON_GetObjectItemCaseSensitive(root, "ntp");
    if (cJSON_IsObject(ntp)) {
        cJSON* en = cJSON_GetObjectItemCaseSensitive(ntp, "enabled");
        cJSON* srv = cJSON_GetObjectItemCaseSensitive(ntp, "server");
        cJSON* tz = cJSON_GetObjectItemCaseSensitive(ntp, "timezone");
        cJSON* loc = cJSON_GetObjectItemCaseSensitive(ntp, "location");

        enabled_ = en ? cJSON_IsTrue(en) : true;
        if (srv && srv->valuestring) server_ = srv->valuestring;
        if (tz && tz->valuestring) timezone_ = tz->valuestring;
        if (loc && loc->valuestring) location_ = loc->valuestring;
    }
    cJSON_Delete(root);
}

void NtpManager::apply_timezone_locked() {
    setenv("TZ", timezone_.c_str(), 1);
    tzset();
    ESP_LOGI(TAG, "Applied Timezone: '%s' (Location: %s)", timezone_.c_str(), location_.c_str());
}

bool NtpManager::init() {
    std::lock_guard<std::mutex> lock(mutex_);
    load_config_locked();
    apply_timezone_locked();
    return true;
}

void NtpManager::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    start_locked();
}

void NtpManager::start_locked() {
    if (!enabled_ || started_) return;

    ESP_LOGI(TAG, "Initializing SNTP client with server: %s", server_.c_str());
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, server_.c_str());
    sntp_set_time_sync_notification_cb(time_sync_notification_cb);
    esp_sntp_set_sync_mode(SNTP_SYNC_MODE_IMMED);
    esp_sntp_init();

    started_ = true;
}

void NtpManager::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (started_) {
        esp_sntp_stop();
        started_ = false;
        ESP_LOGI(TAG, "SNTP stopped.");
    }
}

void NtpManager::on_rehash(cJSON* root) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string old_server = server_;
    std::string old_tz = timezone_;

    load_config_locked();

    if (timezone_ != old_tz) {
        apply_timezone_locked();
    }

    if (!enabled_ && started_) {
        esp_sntp_stop();
        started_ = false;
    } else if (enabled_ && !started_) {
        start_locked();
    } else if (enabled_ && started_ && server_ != old_server) {
        esp_sntp_stop();
        esp_sntp_setservername(0, server_.c_str());
        esp_sntp_init();
        ESP_LOGI(TAG, "SNTP server updated to: %s", server_.c_str());
    }
}

bool NtpManager::is_synced() const {
    sntp_sync_status_t status = sntp_get_sync_status();
    return (status == SNTP_SYNC_STATUS_COMPLETED);
}

std::string NtpManager::get_server() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return server_;
}

std::string NtpManager::get_timezone() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return timezone_;
}

std::string NtpManager::get_location() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return location_;
}

std::string NtpManager::get_formatted_time(const std::string& fmt) {
    time_t now;
    time(&now);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);

    char buf[128];
    strftime(buf, sizeof(buf), fmt.c_str(), &timeinfo);
    return std::string(buf);
}

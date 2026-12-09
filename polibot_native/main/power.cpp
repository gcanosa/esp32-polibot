#include "power.h"
#include "bot_settings.h"
#include "log_buffer.h"
#include <esp_pm.h>
#include <esp_system.h>
#include <sdkconfig.h>

static constexpr int MIN_MHZ = 40; // the crystal
static bool s_saving = false; // the chip starts at full speed

int power_min_mhz() { return s_saving ? MIN_MHZ : CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ; }

// Saving: 240 MHz while a driver asks for full speed, 80 MHz while Wi-Fi works, 40 MHz (the crystal) otherwise.
// Wi-Fi keeps its own default saving (the radio sleeps between the router's beacons) either way.
// ponytail: no automatic light sleep: it delays every packet and the LED task wakes the chip ten times a second
void power_apply() {
    // after a crash or a hang restart, full speed until the next start: a fault must not repeat for ever
    static const bool fault = [] {
        const esp_reset_reason_t r = esp_reset_reason();
        const bool f = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
        if (f) g_log_buffer.log("Power saving held off until the next restart: the last one followed a fault.");
        return f;
    }();
    const bool save = g_settings.get()->power_save && !fault;
    if (s_saving == save) return;
    const esp_pm_config_t pm = {.max_freq_mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ, .min_freq_mhz = save ? MIN_MHZ : CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ, .light_sleep_enable = false};
    const esp_err_t err = esp_pm_configure(&pm);
    if (err != ESP_OK) {
        g_log_buffer.log(std::string("Could not change the CPU speed: ") + esp_err_to_name(err));
        return;
    }
    g_log_buffer.log(save ? "Power saving on: the CPU slows down while idle." : "Power saving off: the CPU runs at full speed.");
    s_saving = save;
}

static esp_pm_lock_handle_t full_speed_lock() {
    static const esp_pm_lock_handle_t lock = [] {
        esp_pm_lock_handle_t l = nullptr;
        esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "full_speed", &l);
        return l;
    }();
    return lock;
}
// the lock counts, so nested holds are fine; without one (creation failed) nothing changes
FullSpeed::FullSpeed() { if (full_speed_lock()) esp_pm_lock_acquire(full_speed_lock()); }
FullSpeed::~FullSpeed() { if (full_speed_lock()) esp_pm_lock_release(full_speed_lock()); }

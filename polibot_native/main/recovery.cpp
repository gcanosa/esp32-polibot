#include "recovery.h"
#include <esp_timer.h>
#include "alerts.h"
#include "bot_settings.h"
#include "button.h"
#include "hold_button.h"
#include "irc_client.h"
#include "log_buffer.h"
#include "security_manager.h"
#include "status_led.h"

void recovery_tick() {
    static HoldButton button;
    const auto settings = g_settings.get();
    const bool held = settings->recovery_button && boot_button_pressed();
    if (!button.step(held, esp_timer_get_time() / 1000, (int64_t)settings->recovery_hold_seconds * 1000)) return;

    const std::string names = g_security_mgr.reset_owner_passwords();
    const std::string said = names.empty() ? "BOOT button held, but there is no owner account to reset."
        : "BOOT button held: the password of " + names + " is the default one again. Sign in to the web panel now and choose another.";
    if (!names.empty()) status_led_confirm();
    g_log_buffer.log(said);
    g_irc_manager.report(ReportKind::security, said);
    alert(said);
}

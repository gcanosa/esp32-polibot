#include "button.h"
#include <driver/gpio.h>

static constexpr gpio_num_t BOOT_BUTTON = GPIO_NUM_0;

bool boot_button_pressed() {
    static const bool ready = [] {
        gpio_config_t input = {};
        input.pin_bit_mask = 1ULL << BOOT_BUTTON;
        input.mode = GPIO_MODE_INPUT;
        input.pull_up_en = GPIO_PULLUP_ENABLE;
        return gpio_config(&input) == ESP_OK;
    }();
    return ready && gpio_get_level(BOOT_BUTTON) == 0; // pressed pulls it to ground
}

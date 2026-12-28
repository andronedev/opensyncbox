#include "gsv2002_i2c.h"
#include "gsv2002.h"
#include <string.h>
#include "driver/i2c_master.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define CHIP_ADDRESS 0x58
#define PIN_SDA 25
#define PIN_SCL 26
#define CLOCK_HZ 400000
#define TIMEOUT_MS 20
#define MAX_WRITE 128

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_chip;

bool gsv_i2c_open(void)
{
    if (s_bus == NULL) {
        const i2c_master_bus_config_t bus = {
            .i2c_port = I2C_NUM_0,
            .sda_io_num = PIN_SDA,
            .scl_io_num = PIN_SCL,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };
        const i2c_device_config_t chip = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = CHIP_ADDRESS,
            .scl_speed_hz = CLOCK_HZ,
        };
        if (i2c_new_master_bus(&bus, &s_bus) != ESP_OK) return false;
        if (i2c_master_bus_add_device(s_bus, &chip, &s_chip) != ESP_OK) return false;
    }
    return i2c_master_probe(s_bus, CHIP_ADDRESS, TIMEOUT_MS) == ESP_OK;
}

bool gsv_hal_read(uint16_t reg, uint8_t *data, size_t len)
{
    const uint8_t address[2] = {(uint8_t) (reg >> 8), (uint8_t) reg};
    return i2c_master_transmit_receive(s_chip, address, sizeof(address), data, len, TIMEOUT_MS) == ESP_OK;
}

bool gsv_hal_write(uint16_t reg, const uint8_t *data, size_t len)
{
    uint8_t frame[2 + MAX_WRITE] = {(uint8_t) (reg >> 8), (uint8_t) reg};
    if (len > MAX_WRITE) return false;
    memcpy(frame + 2, data, len);
    return i2c_master_transmit(s_chip, frame, 2 + len, TIMEOUT_MS) == ESP_OK;
}

void gsv_hal_sleep_ms(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms) + 1); }

uint32_t gsv_hal_now_ms(void) { return (uint32_t) (esp_timer_get_time() / 1000); }

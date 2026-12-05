#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct {
  pin_t pin_vcc;
  pin_t pin_gnd;
  pin_t pin_addr;
  uint32_t lux_attr;
  uint16_t raw_lux;
  uint8_t read_index;
} chip_state_t;

static bool on_i2c_connect(void *user_data, uint32_t address, bool read) {
  (void)address;
  chip_state_t *chip = (chip_state_t *)user_data;

  if (read) {
    float lux = attr_read_float(chip->lux_attr);
    if (lux < 0.0f) {
      lux = 0.0f;
    } else if (lux > 54612.5f) {
      lux = 54612.5f;
    }
    chip->raw_lux = (uint16_t)(lux * 1.2f + 0.5f);
    chip->read_index = 0;
  }

  return true;
}

static uint8_t on_i2c_read(void *user_data) {
  chip_state_t *chip = (chip_state_t *)user_data;
  uint8_t value = 0x00;

  if (chip->read_index == 0) {
    value = (uint8_t)((chip->raw_lux >> 8) & 0xFF);
  } else if (chip->read_index == 1) {
    value = (uint8_t)(chip->raw_lux & 0xFF);
  }

  chip->read_index++;
  return value;
}

static bool on_i2c_write(void *user_data, uint8_t data) {
  (void)user_data;
  (void)data;
  return true;
}

static void on_i2c_disconnect(void *user_data) {
  chip_state_t *chip = (chip_state_t *)user_data;
  chip->read_index = 0;
}

void chip_init(void) {
  chip_state_t *chip = (chip_state_t *)malloc(sizeof(chip_state_t));
  chip->pin_vcc = pin_init("VCC", INPUT);
  chip->pin_gnd = pin_init("GND", INPUT);
  chip->pin_addr = pin_init("ADDR", INPUT_PULLDOWN);
  chip->lux_attr = attr_init_float("lux", 120.0f);
  chip->raw_lux = 0;
  chip->read_index = 0;

  const i2c_config_t i2c_config = {
    .address = 0x23,
    .sda = pin_init("SDA", INPUT),
    .scl = pin_init("SCL", INPUT),
    .connect = on_i2c_connect,
    .read = on_i2c_read,
    .write = on_i2c_write,
    .disconnect = on_i2c_disconnect,
    .user_data = chip,
  };

  i2c_init(&i2c_config);
}

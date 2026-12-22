/* Compile with actual SDK map types. This unit is not linked into the image. */
#include <common/bk_include.h>
#include <driver/gpio.h>
#include "gpio_driver.h"
#include "gpio_map.h"
#include "usr_gpio_cfg.h"
#include "spi_ll.h"
#include "picocalc.h"
_Static_assert(SPI1_LL_SCK_PIN == (gpio_id_t)PC_LCD_CLK && SPI1_LL_CSN_PIN == (gpio_id_t)PC_LCD_CS,"LCD clock / CS");
_Static_assert(SPI1_LL_MOSI_PIN == (gpio_id_t)PC_LCD_MOSI && SPI1_LL_MISO_PIN == (gpio_id_t)PC_LCD_MISO,"LCD data");
const gpio_default_map_t pc_usage[] = GPIO_DEFAULT_DEV_CONFIG;
const struct {gpio_id_t pin; gpio_dev_t dev;} pc_pwm[2][6] = GPIO_PWM_MAP_TABLE;

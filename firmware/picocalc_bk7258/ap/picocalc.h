#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* BK GPIO numbers, from the A9.5-EVT-R1 assembly, never RP2040 GP numbers. */
enum {
    PC_SDA=35, PC_SCL=36, PC_LCD_CLK=2, PC_LCD_CS=3, PC_LCD_MOSI=4,
    PC_LCD_MISO=5, PC_LCD_DC=8, PC_LCD_RST=25,
    PC_SD_CLK=14, PC_SD_CS=15, PC_SD_MOSI=16, PC_SD_MISO=17, PC_SD_DET=34,
    PC_RAM_CLK=38, PC_RAM_CS=39, PC_RAM_MOSI=32, PC_RAM_MISO=33,
    PC_RAM_IO2=43, PC_RAM_IO3=42, PC_AUDIO_L=22, PC_AUDIO_R=23,
    PC_UART_TX=41, PC_UART_RX=40, PC_WIDTH=320, PC_HEIGHT=320, PC_KBD_ADDR=0x1f
};
enum { PC_OK=0, PC_IO=-1, PC_TIMEOUT=-2, PC_NACK=-3, PC_INVALID=-4,
       PC_RESPONSE=-5, PC_CRC=-6, PC_NO_CARD=-7 };
enum { PC_IDLE=0, PC_DOWN=1, PC_HOLD=2, PC_UP=3 };
typedef struct { uint8_t state, code; } pc_key;
typedef struct { uint8_t percent; bool charging; } pc_battery;
typedef struct { bool ready, block_addressed; } pc_sd;

/* One owner task. A failed transport never returns a fabricated key or battery. */
int pc_lcd_init(void);
int pc_lcd_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t rgb565);
int pc_lcd_blit(unsigned x, unsigned y, unsigned w, unsigned h, const uint16_t *pixels, size_t count);
/* 8-bit indexed 320x200 source, 256 triples of RGB888. Single display owner. */
int pc_lcd_indexed(const uint8_t *pixels, size_t bytes, const uint8_t *rgb, size_t colors);
int pc_keyboard_version(uint8_t *version);
int pc_keyboard_read(pc_key *event);
int pc_read_battery(pc_battery *result);
int pc_light(bool keyboard, uint8_t value, uint8_t *actual);
int pc_sd_open(pc_sd *card);
int pc_sd_read(pc_sd *card, uint32_t lba, uint8_t sector[512]);
int pc_ram_id(uint8_t id[8]);
int pc_beep(bool right, unsigned hz, unsigned ms);

/* Port layer. A register exchange is STOP, wait, START, not a repeated START. */
int pc_hw_setup(void);
void pc_ms(unsigned ms);
uint32_t pc_now(void);
uint64_t pc_microseconds(void);
void *pc_frame_alloc(size_t n);
void pc_frame_free(void *p);
void pc_out(unsigned pin, bool high);
int pc_lcd_tx(const uint8_t *data, size_t count);
int pc_exchange(const uint8_t *bytes, unsigned count, uint8_t reply[2]);
bool pc_card_present(void);
uint8_t pc_spi_byte(bool ram, uint8_t data);
int pc_tone(bool right, unsigned hz, unsigned ms);
int pc_console_test(void);
void pc_log(const char *line);
void pc_run(void);

/* Run the LCD transport against a fake FIFO, IRQ and millisecond clock. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>

typedef int spi_hw_t;
typedef int spi_id_t;
enum { PC_OK, PC_IO, PC_INVALID, PC_TIMEOUT };
enum { BK_OK = 0, SPI_ID_1 = 1 };
enum { NORMAL, STUCK_FIFO, LOST_IRQ };
static spi_hw_t device;
static unsigned now_ms, fault, left, sent, chunks;
#define SPI1_INTERRUPT_CTRL_BIT 1
#define sys_drv_int_disable(bit) assert((bit) == SPI1_INTERRUPT_CTRL_BIT)
#define spi_ll_clear_interrupt_status(hw, bits) ((void)(hw))
#define spi_ll_get_interrupt_status(hw) (left == 0 && fault != LOST_IRQ)
#define spi_ll_is_tx_finish_int_triggered(hw, bits) (bits)

#define SOC_SPI1_REG_BASE (&device)
#define spi_ll_disable_tx(hw) ((void)(hw))
#define spi_ll_disable_tx_fifo_int(hw) ((void)(hw))
#define spi_ll_clear_tx_fifo(hw) ((void)(hw))
#define spi_ll_clear_tx_finish_int_status(hw) ((void)(hw))
#define spi_ll_enable_tx(hw) ((void)(hw))

static unsigned pc_now(void) { return now_ms++; }

static void spi_ll_set_tx_trans_len(spi_hw_t *hw, unsigned n)
{
    assert(hw == &device && n && n < 4096);
    left = n;
    chunks++;
}

static int spi_ll_is_tx_fifo_wr_ready(spi_hw_t *hw)
{
    assert(hw == &device);
    return fault != STUCK_FIFO;
}

static void spi_ll_write_byte(spi_hw_t *hw, uint8_t data)
{
    assert(hw == &device && left && data == (uint8_t)sent);
    sent++;
    --left;
}

#include "panel_spi.h"

int main(void)
{
    uint8_t data[7680];
    for (unsigned i = 0; i < sizeof data; ++i) data[i] = (uint8_t)i;
    assert(panel_bus_init() == PC_OK);
    assert(pc_lcd_tx(data, sizeof data) == PC_OK && sent == sizeof data && chunks == 8);
    assert(pc_lcd_tx(data, 0) == PC_INVALID);
    assert(pc_lcd_tx(data, sizeof data + 1) == PC_INVALID);
    assert(pc_lcd_tx(NULL, 1) == PC_INVALID);
    for (unsigned failure = STUCK_FIFO; failure <= LOST_IRQ; ++failure) {
        sent = 0;
        fault = failure;
        now_ms = UINT32_MAX - 15;
        assert(pc_lcd_tx(data, 24) == PC_TIMEOUT && now_ms < 100);
        sent = 0;
        fault = NORMAL;
        assert(pc_lcd_tx(data, 1) == PC_OK);
    }
    puts("PASS LCD strip, bounds, FIFO stall, missing TX finish, timer wrap and recovery");
    return 0;
}

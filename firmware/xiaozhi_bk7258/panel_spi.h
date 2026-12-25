/* SPI1 is dedicated to the panel. The SDK master ISR clears all pending
 * flags on entry. Give TX completion a single owner, the display worker,
 * and bound both waits. Do not disable system or microphone interrupts. */
#pragma once
#include "spi_ll.h"
#include "sys_driver.h"
#include "sys_types.h"

#include <stdatomic.h>
static _Atomic unsigned panel_fifo_timeout, panel_finish_timeout;

static int panel_bus_init(void)
{
    sys_drv_int_disable(SPI1_INTERRUPT_CTRL_BIT);
    return PC_OK;
}

static int panel_tx_chunk(const uint8_t *data, unsigned count)
{
    spi_hw_t *hw = (spi_hw_t *)SOC_SPI1_REG_BASE;
    unsigned start_ms = pc_now(), spins = 0;
    spi_ll_disable_tx(hw);
    spi_ll_disable_tx_fifo_int(hw);
    spi_ll_clear_tx_fifo(hw);
    spi_ll_clear_interrupt_status(hw, spi_ll_get_interrupt_status(hw));
    spi_ll_set_tx_trans_len(hw, count);
    spi_ll_enable_tx(hw);
    for (unsigned i = 0; i < count; ++i) {
        while (!spi_ll_is_tx_fifo_wr_ready(hw)) {
            if (!(++spins & 63u) && pc_now() - start_ms >= 40) {
                panel_fifo_timeout++;
                goto timeout;
            }
        }
        spi_ll_write_byte(hw, data[i]);
        /* Allow the peripheral FIFO ready flag to cross clock domains
         * before polling for another slot at the higher audio CPU rate. */
        (void)spi_ll_get_interrupt_status(hw);
    }
    while (!spi_ll_is_tx_finish_int_triggered(hw, spi_ll_get_interrupt_status(hw))) {
        if (!(++spins & 63u) && pc_now() - start_ms >= 40) {
            panel_finish_timeout++;
            goto timeout;
        }
    }
    spi_ll_disable_tx(hw);
    spi_ll_clear_tx_finish_int_status(hw);
    return PC_OK;
timeout:
    spi_ll_disable_tx(hw);
    spi_ll_clear_tx_fifo(hw);
    spi_ll_clear_tx_finish_int_status(hw);
    return PC_TIMEOUT;
}

int pc_lcd_tx(const uint8_t *data, size_t count)
{
    if (!data || !count || count > 320u*8u*3u) return PC_INVALID;
    while (count) {
        /* One RGB666 scanline per transaction. */
        unsigned n = count > 960 ? 960 : (unsigned)count;
        int rc = panel_tx_chunk(data, n);
        if (rc != PC_OK) return rc;
        data += n;
        count -= n;
    }
    return PC_OK;
}

#include "board.h"
#include <common/bk_include.h>
#include <components/log.h>
#include <os/os.h>
#include <os/mem.h>
#include <driver/aon_rtc.h>
#include <driver/gpio.h>
#include <driver/spi.h>
#include <driver/pwm.h>
#include <driver/uart.h>
#include "gpio_driver.h"
#include "bk_private/bk_init.h"

#if !CONFIG_PWM || CONFIG_PWM_USE_DEFAULT_GPIO_MAP
#error "PicoCalc needs the custom PWM2/PWM3 pin map (P22/P23)"
#endif
#if !CONFIG_SPI || SOC_SPI_UNIT_NUM < 2
#error "PicoCalc needs hardware SPI1"
#endif

extern void bk_delay_us(uint32_t us);
#define CHECK(call) do { if ((call)!=BK_OK) { pc_log(#call " failed"); return PC_IO; } } while (0)
void pc_log(const char *s) { BK_LOGI("PicoCalc","%s\r\n",s); }
void pc_ms(unsigned ms) { rtos_delay_milliseconds(ms); }
uint32_t pc_now(void) { return rtos_get_time(); }
uint64_t pc_microseconds(void) { return bk_aon_rtc_get_us(); }
void *pc_frame_alloc(size_t n) { return psram_malloc(n); }
void pc_frame_free(void *p) { psram_free(p); }
void pc_out(unsigned p, bool high)
{
    if (high) bk_gpio_set_output_high((gpio_id_t)p);
    else bk_gpio_set_output_low((gpio_id_t)p);
}
static int output(unsigned p, bool high)
{
    CHECK(gpio_dev_unmap((gpio_id_t)p));
    /* BK7258 gpio_struct.h: bit 3 = output disabled, bit 1 = latch.
     * bk_gpio_set_output_* requires an already enabled output. Preload
     * while released so CS and reset never pulse low during setup. */
    CHECK(bk_gpio_set_value((gpio_id_t)p, high?0x0au:0x08u));
    CHECK(bk_gpio_enable_output((gpio_id_t)p));
    return 0;
}
static int input(unsigned p, bool pull)
{
    CHECK(gpio_dev_unmap((gpio_id_t)p));
    CHECK(bk_gpio_set_value((gpio_id_t)p,0x08u));
    CHECK(bk_gpio_enable_input((gpio_id_t)p));
    if (pull) {
        CHECK(bk_gpio_pull_up((gpio_id_t)p));
        CHECK(bk_gpio_enable_pull((gpio_id_t)p));
    }
    return 0;
}

int pc_hw_setup(void)
{
    /* Leave the keyboard bus released. R303/R304 are on the baseboard. */
    CHECK(input(PC_SDA,false)); CHECK(input(PC_SCL,false));
    CHECK(output(PC_SD_CS,true)); CHECK(output(PC_RAM_CS,true));
    CHECK(output(PC_SD_CLK,false)); CHECK(output(PC_SD_MOSI,true));
    CHECK(input(PC_SD_MISO,true)); CHECK(input(PC_SD_DET,true));
    CHECK(output(PC_RAM_CLK,false)); CHECK(output(PC_RAM_MOSI,false));
    CHECK(input(PC_RAM_MISO,true)); CHECK(input(PC_RAM_IO2,true)); CHECK(input(PC_RAM_IO3,true));
    CHECK(output(PC_AUDIO_L,false)); CHECK(output(PC_AUDIO_R,false));
    CHECK(output(PC_LCD_DC,true)); CHECK(output(PC_LCD_RST,true));
    CHECK(bk_spi_driver_init());
    const spi_config_t spi={
        .role=SPI_ROLE_MASTER, .bit_width=SPI_BIT_WIDTH_8BITS,
        .polarity=SPI_POLARITY_LOW, .phase=SPI_PHASE_1ST_EDGE,
        .wire_mode=SPI_4WIRE_MODE, .baud_rate=8000000, .bit_order=SPI_MSB_FIRST,
    };
    CHECK(bk_spi_init(SPI_ID_1,&spi));
    return PC_OK;
}
int pc_lcd_tx(const uint8_t *data, size_t count)
{
    if (!count || count>960) return PC_INVALID;
    return bk_spi_write_bytes(SPI_ID_1,data,(uint32_t)count)==BK_OK ? PC_OK : PC_IO;
}

/* Open drain: low latch preloaded in input(); never drive either line high.
 * Bounded SCL stretching prevents a missing STM32 from hanging the task. */
static void release_line(unsigned p) { bk_gpio_disable_output((gpio_id_t)p); }
static void low(unsigned p) { bk_gpio_enable_output((gpio_id_t)p); }
static bool sense(unsigned p) { return bk_gpio_get_input((gpio_id_t)p); }
static void half(void) { bk_delay_us(50); }
typedef struct { unsigned sda,scl; } rm_bus;
static const rm_bus keyboard={PC_SDA,PC_SCL}, gauge={BK_FG_SDA,BK_FG_SCL};
static int rise(const rm_bus *bus)
{
    release_line(bus->scl);
    for (int n=0;n<400;n++) {
        if (sense(bus->scl)) return PC_OK;
        bk_delay_us(10);
    }
    return PC_TIMEOUT;
}
static int start(const rm_bus *bus)
{
    release_line(bus->sda);
    if (rise(bus)) return PC_TIMEOUT;
    half();
    if (!sense(bus->sda)) return PC_IO;
    low(bus->sda); half(); low(bus->scl);
    return PC_OK;
}
static int stop(const rm_bus *bus)
{
    low(bus->scl); low(bus->sda); half();
    int e=rise(bus); half(); release_line(bus->sda); half();
    return e ? e : (sense(bus->sda)?PC_OK:PC_IO);
}
static int bit_xfer(const rm_bus *bus,bool release, unsigned *value)
{
    if (release) release_line(bus->sda); else low(bus->sda);
    half();
    if (rise(bus)) return PC_TIMEOUT;
    half();
    if (value) *value=sense(bus->sda);
    low(bus->scl);
    return PC_OK;
}
static int send8(const rm_bus *bus,uint8_t b)
{
    unsigned nak=0;
    for (unsigned m=128;m;m>>=1)
        if (bit_xfer(bus,(b&m)!=0,NULL)) return PC_TIMEOUT;
    if (bit_xfer(bus,true,&nak)) return PC_TIMEOUT;
    return nak ? PC_NACK : PC_OK;
}
static int recv8(const rm_bus *bus,uint8_t *b, bool last)
{
    *b=0;
    for (unsigned i=0;i<8;i++) {
        unsigned bit;
        if (bit_xfer(bus,true,&bit)) return PC_TIMEOUT;
        *b=(uint8_t)((*b<<1)|bit);
    }
    return bit_xfer(bus,last,NULL);
}
int pc_exchange(const uint8_t *bytes, unsigned count, uint8_t reply[2])
{
    const rm_bus *bus=&keyboard;
    if (!bytes || !reply || !count || count>2) return PC_INVALID;
    int e=start(bus);
    if (!e) e=send8(bus,PC_KBD_ADDR<<1);
    for (unsigned i=0;i<count && !e;i++) e=send8(bus,bytes[i]);
    int close=stop(bus);
    if (e || close) return e ? e : close;
    pc_ms(16);
    e=start(bus);
    if (!e) e=send8(bus,(PC_KBD_ADDR<<1)|1);
    if (!e) e=recv8(bus,&reply[0],false);
    if (!e) e=recv8(bus,&reply[1],true);
    close=stop(bus);
    return e ? e : close;
}


unsigned rm_pin_read(unsigned pin) { return sense(pin); }
int rm_pin_setup(void)
{
    CHECK(output(RM_AMP,false));
    CHECK(output(RM_LED,false));
    CHECK(input(BK_STAT1,false)); CHECK(input(BK_STAT2,false));
    CHECK(input(BK_FG_ALRT_N,false));
    CHECK(input(BK_FG_SDA,false)); CHECK(input(BK_FG_SCL,false));
    return PC_OK;
}
static int fg_reg(uint8_t a,uint8_t reg,uint8_t *data,unsigned count,bool write)
{
    if (a!=BK_FG_ADDR7 || !data || count==0 || count>2) return PC_INVALID;
    const rm_bus *bus=&gauge;
    int e=start(bus);
    if (!e) e=send8(bus,a<<1);
    if (!e) e=send8(bus,reg);
    if (write) {
        if (!e) e=send8(bus,data[0]);
    } else {
        if (!e) e=start(bus);
        if (!e) e=send8(bus,(a<<1)|1);
        for (unsigned i=0;i<count && !e;i++) e=recv8(bus,&data[i],i+1==count);
    }
    int close=stop(bus);
    return e ? e : close;
}
int rm_fg_read(uint8_t a,uint8_t reg,uint8_t *buf,uint8_t n)
{
    return fg_reg(a,reg,buf,n,false);
}
int rm_fg_write(uint8_t a,uint8_t reg,uint8_t value)
{
    if (reg!=0x0a || value!=0) return PC_INVALID;
    return fg_reg(a,reg,&value,1,true);
}

bool pc_card_present(void) { return !sense(PC_SD_DET); }
/* Independent SPI-mode-0 buses. Keep CS asserted over a whole SD transaction. */
uint8_t pc_spi_byte(bool ram, uint8_t byte)
{
    unsigned clk=ram?PC_RAM_CLK:PC_SD_CLK;
    unsigned out=ram?PC_RAM_MOSI:PC_SD_MOSI;
    unsigned in=ram?PC_RAM_MISO:PC_SD_MISO;
    uint8_t r=0;
    for (int bit=7;bit>=0;--bit) {
        pc_out(out,(byte>>bit)&1);
        if (!ram) bk_delay_us(2);
        pc_out(clk,true);
        if (!ram) bk_delay_us(2);
        r=(uint8_t)((r<<1)|sense(in));
        pc_out(clk,false);
    }
    return r;
}

int pc_tone(bool right, unsigned hz, unsigned ms)
{
    static bool ready;
    if (!ready) { CHECK(bk_pwm_driver_init()); ready=true; }
    const pwm_chan_t ch=right?PWM_ID_3:PWM_ID_2;
    const uint32_t period=26000000u/hz;
    const pwm_init_config_t cfg={.period_cycle=period,.duty_cycle=period/64};
    CHECK(bk_pwm_init(ch,&cfg));
    int e=bk_pwm_start(ch);
    if (e==BK_OK) { pc_ms(ms); e=bk_pwm_stop(ch); }
    int de=bk_pwm_deinit(ch);
    CHECK(output(right?PC_AUDIO_R:PC_AUDIO_L,false));
    return (e==BK_OK && de==BK_OK)?PC_OK:PC_IO;
}

/* GP0/GP1 connect to the baseboard's USB bridge, not the BK boot UART.
 * Open only on an explicit F7 press. The SDK assumes P31/P30 by default.
 * Restore P30 (gauge alert) immediately after SDK UART2 RX initialization. */
int pc_console_test(void)
{
    static bool configured;
    static const char msg[]="RoboMon BK7258 / PicoCalc / UART2 115200 8N1\r\n";
    if (!configured) {
        const uart_config_t cfg={
            .baud_rate=115200, .data_bits=UART_DATA_8_BITS, .parity=UART_PARITY_NONE,
            .stop_bits=UART_STOP_BITS_1, .flow_ctrl=UART_FLOWCTRL_DISABLE,
            .src_clk=UART_SCLK_XTAL_26M,
        };
        CHECK(bk_uart_driver_init());
        int result=bk_uart_init(UART_ID_2,&cfg);
        CHECK(input(BK_FG_ALRT_N,false));
        CHECK(result);
        CHECK(gpio_dev_map((gpio_id_t)PC_UART_RX,GPIO_DEV_UART2_RXD));
        CHECK(gpio_dev_map((gpio_id_t)PC_UART_TX,GPIO_DEV_UART2_TXD));
        configured=true;
    }
    CHECK(bk_uart_write_bytes(UART_ID_2,msg,sizeof(msg)-1));
    return 0;
}

static void worker(void *arg)
{
    (void)arg;
    pc_ms(350);
    pc_run();
    rtos_delete_thread(NULL);
}
int main(void)
{
    static beken_thread_t thread;
    bk_init();
    if (rtos_create_thread(&thread,BEKEN_DEFAULT_WORKER_PRIORITY,"picocalc",worker,8192,NULL)!=BK_OK)
        pc_log("task creation failed");
    return 0;
}

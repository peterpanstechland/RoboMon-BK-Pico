/* Host-only model of GPIO latch and input/output behaviour in the BK7258 HAL.
 * The target build never includes this file. No mocked SDK declarations are
 * used in the cross compile. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "board.h"
#define CONFIG_PWM 1
#define CONFIG_SPI 1
#define CONFIG_PWM_USE_DEFAULT_GPIO_MAP 0
#define SOC_SPI_UNIT_NUM 2
#define BK_OK 0
#define BK_LOGI(tag,fmt,s) ((void)(s))
#define BEKEN_DEFAULT_WORKER_PRIORITY 6
enum { SPI_ID_1=1,SPI_ROLE_MASTER,SPI_BIT_WIDTH_8BITS,SPI_POLARITY_LOW,SPI_PHASE_1ST_EDGE,
       SPI_4WIRE_MODE,SPI_MSB_FIRST,PWM_ID_2,PWM_ID_3,UART_ID_2,UART_DATA_8_BITS,UART_PARITY_NONE,
       UART_STOP_BITS_1,UART_FLOWCTRL_DISABLE,UART_SCLK_XTAL_26M,GPIO_DEV_UART2_RXD,GPIO_DEV_UART2_TXD };
typedef unsigned gpio_id_t,pwm_chan_t,beken_thread_t;
typedef struct { unsigned role,bit_width,polarity,phase,wire_mode,baud_rate,bit_order; } spi_config_t;
typedef struct { unsigned period_cycle,duty_cycle; } pwm_init_config_t;
typedef struct { unsigned baud_rate,data_bits,parity,stop_bits,flow_ctrl,src_clk; } uart_config_t;
static unsigned regs[64],us,ms,nread,nclock;
#define bk_aon_rtc_get_us() (ms*1000ULL+us)
#define psram_malloc(n) ((void)(n),(void *)0)
#define psram_free(p) ((void)(p))
static int stuck;
static const char *bits;
static int gpio_dev_unmap(unsigned p) { regs[p]=10; return 0; }
static int bk_gpio_set_value(unsigned p, unsigned n) { assert(n&8); regs[p]=n; return 0; }
static int bk_gpio_set_output_high(unsigned p) {
    assert(p!=PC_SDA && p!=PC_SCL && p!=BK_FG_SDA && p!=BK_FG_SCL && !(regs[p]&8)); regs[p]|=2;return 0;
}
static int bk_gpio_set_output_low(unsigned p) { assert(!(regs[p]&8));regs[p]&=~2u;return 0; }
static int bk_gpio_enable_output(unsigned p) {
    if (p==PC_SDA || p==PC_SCL || p==BK_FG_SDA || p==BK_FG_SCL) assert((regs[p]&6)==4);
    regs[p]&=~8u; return 0;
}
static int bk_gpio_disable_output(unsigned p) { regs[p]|=8; return 0; }
static int bk_gpio_enable_input(unsigned p) { regs[p]|=4; return 0; }
static int bk_gpio_get_input(unsigned p) {
    assert((regs[p]&12)==12);
    if (p==PC_SCL || p==BK_FG_SCL) {nclock++;return !stuck;}
    assert((p==PC_SDA || p==BK_FG_SDA) && bits[nread]);return bits[nread++]=='1';
}
static int rtos_delay_milliseconds(unsigned t) {ms+=t;return 0;}
static uint32_t rtos_get_time(void) {return ms;}
void bk_delay_us(uint32_t t) { us+=t; }
static int bk_spi_init(unsigned id,const spi_config_t *s) { assert(id==1 && s->baud_rate==8000000); return 0; }
#define bk_gpio_pull_up(p) 0
#define bk_gpio_enable_pull(p) 0
#define bk_spi_driver_init() 0
#define bk_spi_write_bytes(id,p,n) ((void)(p),0)
#define bk_pwm_driver_init() 0
#define bk_pwm_init(ch,cfg) ((void)(cfg),0)
#define bk_pwm_start(ch) ((void)(ch),0)
#define bk_pwm_stop(ch) 0
#define bk_pwm_deinit(ch) 0
#define bk_uart_driver_init() 0
#define bk_uart_init(id,cfg) ((void)(cfg),0)
#define gpio_dev_map(p,d) 0
#define bk_uart_write_bytes(id,p,n) ((void)(p),0)
#define rtos_delete_thread(p) ((void)0)
#define rtos_create_thread(t,prio,name,w,size,arg) ((void)(t),(void)(w),0)
#define bk_init() ((void)0)
void pc_run(void) {}
#define main firmware_main
#include "../ap/bk_port.c"
#undef main
int main(void)
{
    assert(pc_hw_setup()==0);
    assert((regs[PC_SD_CS]&10)==2 && (regs[PC_RAM_CS]&10)==2);
    assert((regs[PC_LCD_RST]&10)==2);
    assert(regs[PC_SDA]==12 && regs[PC_SCL]==12);
    const uint8_t rd=9;
    uint8_t out[2]={0};
    assert(!rm_pin_setup() && (regs[RM_AMP]&10)==0 && (regs[RM_LED]&10)==0);
    assert(regs[BK_STAT1]==12 && regs[BK_STAT2]==12 && regs[BK_FG_ALRT_N]==12);
    bits="10010" "00110001" "00000001" "1";
    assert(!rm_fg_read(0x62,2,out,2) && out[0]==49 && out[1]==1 && !bits[nread]);
    assert(!ms && regs[BK_FG_SDA]==12 && regs[BK_FG_SCL]==12);
    assert(rm_fg_write(0x62,0x10,0)==PC_INVALID);
    bits="10001"; nread=0;
    assert(!rm_fg_write(0x62,10,0) && !bits[nread]);
    nread=0;
    bits="1001" "10" "00000001" "01000001" "1";
    assert(pc_exchange(&rd,1,out)==0 && ms==16 && out[0]==1 && out[1]=='A');
    assert(bits[nread]==0 && regs[PC_SDA]==12 && regs[PC_SCL]==12);
    bits="111";nread=0;
    assert(pc_exchange(&rd,1,out)==PC_NACK && bits[nread]==0);
    assert(regs[PC_SDA]==12 && regs[PC_SCL]==12);
    stuck=1;nclock=0;us=0;
    assert(pc_exchange(&rd,1,out)==PC_TIMEOUT && nclock<=800 && us<9000);
    assert(regs[PC_SDA]==12 && regs[PC_SCL]==12);
    puts("PASS GPIO startup levels, open drain, read + ACK, NACK, stuck SCL, STOP");
    return 0;
}

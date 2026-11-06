#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#define BSP_UART0_HW_ENABLE 0
#define TRUE 1
#define FALSE 0
#define DDL_ZERO_STRUCT(x) memset(&(x), 0, sizeof(x))
typedef struct { unsigned CTEN, MD, UIE; } cr_t;
typedef struct { unsigned ARR,CNT,M0CR,ICLR,IFR; cr_t M0CR_f; } tim_t;
typedef struct { unsigned PAIN,PAOUT,PAFIE,PA_ICLR,PA_STAT; } gpio_t;
static tim_t t0,t1;
static gpio_t gpio;
#define M0P_TIM0_MODE0 (&t0)
#define M0P_TIM1_MODE0 (&t1)
#define M0P_GPIO (&gpio)
typedef struct { int enDir,enPu,enPd,bOutputVal; } stc_gpio_cfg_t;
enum { GpioPortA,GpioPin8=8,GpioPin9,GpioPin10,GpioAf0=0,GpioDirOut=1,
       GpioDirIn=0,GpioPuEnable=1,GpioPuDisable=0,GpioPdDisable=0,
       SysctrlPeripheralBaseTim=8,UART0_2_IRQn=6,PORTA_IRQn=0,TIM0_IRQn=14,TIM1_IRQn=15 };
static unsigned pins;
static int Gpio_Init(int p,int n,void *c) {
    stc_gpio_cfg_t *cfg=c;
    pins|=1u<<n;
    if(cfg->bOutputVal) gpio.PAOUT|=1u<<n;
    else gpio.PAOUT&=~(1u<<n);
    return 0;
}
static int Gpio_SetAfMode(int p,int n,int a) { assert(a==0); return 0; }
static unsigned Sysctrl_GetPClkFreq(void) { return 4000000; }
static int Sysctrl_SetPeripheralGate(int p,int v) { return 0; }
static void NVIC_DisableIRQ(int x) {}
static void NVIC_EnableIRQ(int x) {}
static void NVIC_ClearPendingIRQ(int x) {}
static void NVIC_SetPriority(int x,int y) {}
static unsigned masked, now, timeout_mode;
static unsigned __get_PRIMASK(void) { return masked; }
static unsigned TimerSystemTime(void) { return now; }
void TIM1_IRQHandler(void);
static unsigned trace[12],trace_n;
static unsigned inject_rx;
static void receive(unsigned data,unsigned stop);
static void pump(void) {
    if(inject_rx) { inject_rx=0; receive(0x3c,1); }
    TIM1_IRQHandler(); trace[trace_n++]=!!(gpio.PAOUT&256);
    if(timeout_mode) now=20;
}
#define __NOP() pump()
#include "uart_under_test.h"
static void level(unsigned v) { gpio.PAIN=v?512:0; }
static void receive(unsigned data,unsigned stop) {
    unsigned i;
    level(0); gpio.PA_STAT=512; PORTA_IRQHandler();
    TIM0_IRQHandler();
    for(i=0;i<8;i++) { level((data>>i)&1); TIM0_IRQHandler(); }
    level(stop); TIM0_IRQHandler();
}
int main(void) {
    unsigned i; uint8_t b[256],tx=0xa5;
    BspUart0Init(9600);
    assert(pins==((1u<<8)|(1u<<9)));
    assert(gpio.PAOUT&256);
    assert(t0.ARR==65536u-417u);
    for(i=0;i<256;i++) { receive(i,1); assert(BspUart0Read(b,1)==1); assert(b[0]==i); }
    receive(0x55,0); assert(BspUart0Read(b,1)==0);
    level(0); gpio.PA_STAT=512; PORTA_IRQHandler();
    level(1); TIM0_IRQHandler(); assert(!t0.M0CR_f.CTEN);
    for(i=0;i<256;i++) receive(i,1);
    assert(BspUart0Read(b,256)==255);
    for(i=0;i<255;i++) assert(b[i]==i);
    assert(BspUart0Read(NULL,1)==0);
    inject_rx=1;
    BspUart0Write(&tx,1);
    assert(trace_n==10);
    for(i=0;i<8;i++) assert(trace[i]==((tx>>i)&1));
    assert(trace[8]==1 && trace[9]==1 && !t1.M0CR_f.CTEN);
    assert(BspUart0Read(b,1)==1 && b[0]==0x3c);
    trace_n=0; masked=1; BspUart0Write(&tx,1); assert(trace_n==0);
    masked=0; timeout_mode=1; BspUart0Write(&tx,1);
    assert(!t1.M0CR_f.CTEN && (gpio.PAOUT&256));
    BspUart0Init(0); trace_n=0; BspUart0Write(&tx,1); assert(trace_n==0);
    puts("PASS: RX all bytes, invalid stop, false start, ring overflow, TX 8N1");
    return 0;
}

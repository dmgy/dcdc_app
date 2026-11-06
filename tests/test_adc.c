#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef int en_adc_samp_ch_sel_t;
typedef struct {
    int enAdcMode, enAdcClkDiv, enAdcSampCycleSel, enAdcRefVolSel;
    int enAdcOpBuf, enInRef, enAdcAlign;
} stc_adc_cfg_t;
enum { FALSE, TRUE, GpioPortA, GpioPortB, GpioPin1, GpioPin2,
       AdcMskIrqSgl, AdcSglMode, AdcMskClkDiv1, AdcMskSampCycle12Clk,
       AdcMskRefVolSelExtern1, AdcMskBufDisable, AdcMskInRefDisable,
       AdcAlignRight, AdcExInputCH1, AdcExInputCH2 };
#define DDL_ZERO_STRUCT(x) memset(&(x), 0, sizeof(x))
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static int bgr_ready, adc_ready, channel, timeout;
static uint32_t tick;
static uint16_t current_raw, voltage_raw;
static void Gpio_SetAnalogMode(int port, int pin) { (void)port; (void)pin; }
/* The DDL function enables BGR and waits 20 us before returning. */
static void Bgr_BgrEnable(void) { bgr_ready = 1; }
static int Adc_Init(stc_adc_cfg_t *cfg) {
    CHECK(bgr_ready);
    CHECK(cfg->enAdcRefVolSel == AdcMskRefVolSelExtern1);
    CHECK(cfg->enInRef == AdcMskInRefDisable);
    adc_ready = 1; return 0;
}
static void Adc_ClrIrqStatus(int irq) { (void)irq; }
static int Adc_CfgSglChannel(int ch) { channel = ch; return 0; }
static void Adc_SGL_Start(void) { CHECK(adc_ready); }
static void Adc_SGL_Stop(void) {}
static int Adc_GetIrqStatus(int irq) { (void)irq; return !timeout; }
static uint32_t TimerSystemTime(void) { return tick++; }
static uint32_t Adc_GetSglResult(void) {
    return channel == AdcExInputCH1 ? current_raw : voltage_raw;
}
#include "adc_under_test.h"
int main(void) {
    BspAdcInit();
    CHECK(BspAdcGetOutputVoltageX10() == 0);
    CHECK(BspAdcGetOutputCurrentX10() == 0);
    voltage_raw = 2213; current_raw = 819;
    CHECK(BspAdcGetOutputVoltageX10() == 520);
    CHECK(BspAdcGetOutputCurrentX10() == 100);
    voltage_raw = current_raw = 4095;
    CHECK(BspAdcGetOutputVoltageX10() == 962);
    CHECK(BspAdcGetOutputCurrentX10() == 500);
    timeout = 1;
    CHECK(BspAdcGetOutputVoltageX10() == 962);
    CHECK(BspAdcGetOutputCurrentX10() == 500);
    puts("PASS: ADC startup order, external reference, channel scaling, timeout");
    return 0;
}

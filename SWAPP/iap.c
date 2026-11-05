#include "iap.h"
#include "ModbusCRC.h"
#include "wdt.h"

#define IAP_MARK_WORDS (4u)
#define IAP_COPY_CHUNK_WORDS (64u) /* APP2->APP1 每次编程 64 字(256B) */

/* Cortex-M0+ 内核寄存器（HC32L07x 实测支持 VTOR，见启动文件 0xE000ED08 写入） */
#define IAP_SYSTICK_CTRL   (*(volatile uint32_t *)0xE000E010u)
#define IAP_SYSTICK_LOAD   (*(volatile uint32_t *)0xE000E014u)
#define IAP_SYSTICK_VAL    (*(volatile uint32_t *)0xE000E018u)
#define IAP_NVIC_ICER0     (*(volatile uint32_t *)0xE000E180u) /* 中断使能清除 */
#define IAP_NVIC_ICPR0     (*(volatile uint32_t *)0xE000E280u) /* 中断挂起清除 */
#define IAP_SCB_ICSR       (*(volatile uint32_t *)0xE000ED04u)
#define IAP_SCB_VTOR       (*(volatile uint32_t *)0xE000ED08u)
#define IAP_ICSR_PENDSTCLR (1uL << 25)
#define IAP_ICSR_PENDSVCLR (1uL << 27)

static uint32_t s_mark_words[IAP_MARK_WORDS];
volatile iap_diag_t g_iap_diag;

static uint8_t iap_result(uint8_t result)
{
    g_iap_diag.result = result;
    if ((result != FLASH_OK) && (g_iap_diag.first_failure_stage == 0u))
    {
        g_iap_diag.first_failure_result = result;
        g_iap_diag.first_failure_address = g_iap_diag.address;
        g_iap_diag.first_failure_crc = g_iap_diag.actual_crc;
        g_iap_diag.first_flash_operation = g_boot_flash_diag.operation;
        g_iap_diag.first_ddl_result = g_boot_flash_diag.ddl_result;
        /* Publish stage last; retries leave this snapshot unchanged. */
        g_iap_diag.first_failure_stage = g_iap_diag.stage;
    }
    return result;
}

uint32_t get_iap_mark(void)
{
    return BspFlashReadWord(FLASH_IAP_MARK_ADDR);
}

void set_iap_mark(uint32_t mark)
{
    iap_mark_t m;
    iap_get_mark(&m);
    m.mark = mark;
    (void)iap_set_mark(&m);
}

void iap_get_mark(iap_mark_t* out)
{
    if (!out) return;
    BspFlashRead(FLASH_IAP_MARK_ADDR, s_mark_words, IAP_MARK_WORDS);
    out->mark = s_mark_words[0];
    out->app_len_bytes = s_mark_words[1];
    out->app_crc32 = s_mark_words[2];
    out->reserved = s_mark_words[3];
}

uint8_t iap_set_mark(const iap_mark_t* in)
{
    if (!in) return FLASH_ERROR_TOHER;
    s_mark_words[0] = in->mark;
    s_mark_words[1] = in->app_len_bytes;
    s_mark_words[2] = in->app_crc32;
    s_mark_words[3] = in->reserved;
    return BspFlashWrite(FLASH_IAP_MARK_ADDR, s_mark_words, IAP_MARK_WORDS);
}

static uint32_t calc_crc32_flash(uint32_t addr, uint32_t len)
{
    uint32_t crc = 0x00u;
    uint8_t buf[128];
    while (len)
    {
        Wdt_Feed();
        uint32_t chunk = (len > sizeof(buf)) ? sizeof(buf) : len;
        for (uint32_t i = 0; i < chunk; i++)
        {
            buf[i] = *(volatile const uint8_t *)(addr + i);
        }
        crc = CheckCRC_32(crc, buf, chunk);
        addr += chunk;
        len -= chunk;
    }
    return crc;
}

static uint8_t erase_app1(uint32_t len_bytes)
{
    uint32_t erase_len_words = (len_bytes + 3u) / 4u;
    if (erase_len_words == 0) return FLASH_ERROR_TOHER;
    return BspFlashEraseSector(FLASH_APP1_ADDR, erase_len_words);
}

static uint8_t copy_app2_to_app1(uint32_t len_bytes)
{
    uint32_t src = FLASH_APP2_ADDR;
    uint32_t dst = FLASH_APP1_ADDR;
    uint32_t remaining = (len_bytes + 3u) / 4u;

    while (remaining > 0u)
    {
        uint32_t chunk = (remaining > IAP_COPY_CHUNK_WORDS)
                             ? IAP_COPY_CHUNK_WORDS
                             : remaining;
        Wdt_Feed();
        g_iap_diag.address = dst;
        /* 源数据位于备份区Flash，DDL编程接口仅读取该指针，可直接作为数据源 */
        if (BspFlashWriteNoErase(dst, (const uint32_t *)src, chunk) != FLASH_OK)
        {
            return FLASH_ERROR_STATUS;
        }
        src += chunk * 4u;
        dst += chunk * 4u;
        remaining -= chunk;
    }
    return FLASH_OK;
}

uint8_t iap_try_upgrade_app(void)
{
    iap_mark_t m;
    iap_get_mark(&m);

    if (m.mark != IAP_MARK_APP_upgrade)
    {
        return FLASH_OK;
    }

    g_iap_diag.attempts++;
    g_iap_diag.stage = 1u;
    g_iap_diag.result = FLASH_OK;
    g_iap_diag.address = FLASH_APP2_ADDR;
    g_iap_diag.length = m.app_len_bytes;
    g_iap_diag.expected_crc = m.app_crc32;
    g_iap_diag.actual_crc = 0u;

    /* 备份区长度必须落在 APP1 可用范围内 */
    const uint32_t app1_max = (FLASH_APP2_ADDR - FLASH_APP1_ADDR);
    if (m.app_len_bytes == 0u)
    {
        /* 兼容：若 APP 侧未写入长度，默认按整个 APP1 分区拷贝 */
        m.app_len_bytes = app1_max;
    }
    if (m.app_len_bytes > app1_max)
    {
        return iap_result(FLASH_ERROR_ADDR);
    }

    /* 校验备份区内容（可选：app_crc32==0 跳过） */
    if (m.app_crc32 != 0u)
    {
        g_iap_diag.stage = 2u;
        uint32_t crc_src = calc_crc32_flash(FLASH_APP2_ADDR, m.app_len_bytes);
        g_iap_diag.actual_crc = crc_src;
        if (crc_src != m.app_crc32)
        {
            return iap_result(FLASH_ERROR_STATUS);
        }
    }

    /* 擦除 APP1 并拷贝 */
    g_iap_diag.stage = 3u;
    g_iap_diag.address = FLASH_APP1_ADDR;
    if (erase_app1(m.app_len_bytes) != FLASH_OK)
    {
        return iap_result(FLASH_ERROR_STATUS);
    }
    g_iap_diag.stage = 4u;
    if (copy_app2_to_app1(m.app_len_bytes) != FLASH_OK)
    {
        return iap_result(FLASH_ERROR_STATUS);
    }

    /* 复核拷贝结果（若有crc则复核） */
    if (m.app_crc32 != 0u)
    {
        g_iap_diag.stage = 5u;
        g_iap_diag.address = FLASH_APP1_ADDR;
        uint32_t crc_dst = calc_crc32_flash(FLASH_APP1_ADDR, m.app_len_bytes);
        g_iap_diag.actual_crc = crc_dst;
        if (crc_dst != m.app_crc32)
        {
            return iap_result(FLASH_ERROR_STATUS);
        }
    }

    /* 更新标记为运行 */
    g_iap_diag.stage = 6u;
    g_iap_diag.address = FLASH_IAP_MARK_ADDR;
    m.mark = IAP_MARK_APP_running;
    if (iap_set_mark(&m) != FLASH_OK)
    {
        return iap_result(FLASH_ERROR_STATUS);
    }
    iap_mark_t verified;
    iap_get_mark(&verified);
    if ((verified.mark != m.mark) || (verified.app_len_bytes != m.app_len_bytes) ||
        (verified.app_crc32 != m.app_crc32) || (verified.reserved != m.reserved))
    {
        return iap_result(FLASH_ERROR_STATUS);
    }
    g_iap_diag.stage = 7u;
    return iap_result(FLASH_OK);
}

__asm void MSR_MSP(uint32_t addr)
{
    MSR MSP, r0
    BX r14
}

/* 跳转成功不返回；返回非 FLASH_OK 表示 APP 镜像校验未通过 */
uint8_t iap_load_app(uint32_t appxaddr)
{
    uint32_t app_sp    = *(volatile uint32_t *)appxaddr;
    uint32_t entry_addr = *(volatile uint32_t *)(appxaddr + 4u);

    /* 1) 栈顶必须落在 16KB SRAM 范围内（空片读出 0xFFFFFFFF 会在此被拦截） */
    if ((app_sp < HC32_RAM_BASE_ADDR) || (app_sp > HC32_RAM_END_ADDR))
    {
        return FLASH_ERROR_ADDR;
    }

    /* 2) 复位向量必须位于 APP1 分区，且 Thumb 位置位 */
    if ((entry_addr & 1u) == 0u)
    {
        return FLASH_ERROR_ADDR;
    }
    entry_addr &= ~1uL;
    if ((entry_addr < FLASH_APP1_ADDR) ||
        (entry_addr >= (FLASH_APP1_ADDR + FLASH_APP_SIZE)))
    {
        return FLASH_ERROR_ADDR;
    }

    /* 3) 跳转前清理 boot 运行上下文：
     *    SysTick 为内核外设，走 APP 的 Reset_Handler 不会被复位，
     *    若不关闭，在 APP 重设 VTOR 前触发中断会取到 boot 向量表而跑飞 */
    IAP_SYSTICK_CTRL = 0u;
    IAP_SYSTICK_LOAD = 0u;
    IAP_SYSTICK_VAL  = 0u;

    __disable_irq();
    IAP_NVIC_ICER0 = 0xFFFFFFFFu; /* 关闭全部外设中断 */
    IAP_NVIC_ICPR0 = 0xFFFFFFFFu; /* 清除全部挂起标志 */
    IAP_SCB_ICSR = IAP_ICSR_PENDSTCLR | IAP_ICSR_PENDSVCLR;

    /* 4) 向量表切换到 APP（APP 启动文件也应把 VTOR 设为同一地址） */
    IAP_SCB_VTOR = appxaddr;

    /* 5) 切换主栈并跳转到 APP 的 Reset_Handler（全局中断由 APP 重新打开） */
    MSR_MSP(app_sp);
    ((iapfun)(entry_addr | 1u))();

    return FLASH_OK; /* 不会执行到此处 */
}

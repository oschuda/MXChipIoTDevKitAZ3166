/* sys_mem_stm32.c - Speichergrenzen aus dem Linkerskript. Nur ARM, siehe sys_mem.h. */
#include "sys_mem.h"

#define FLASH_BASE_ADDR 0x08000000u
#define FLASH_LIMIT     0x08020000u           /* ab hier Herstellerdaten (docs/speicherbudget.md) */
#define RAM_BASE_ADDR   0x20000000u
#define OWN_FRAME       128u                  /* Abstand zum eigenen Stapelrahmen */

extern uint32_t _sidata, _sdata, _edata, _ebss, _estack;

#define ADDR(s) ((uint32_t)&(s))

__attribute__((noinline)) void sys_mem_init(void)
{
    /* Ein Interrupt waehrenddessen ist unschaedlich: Er ist fertig, bevor das Fuellen weiterlaeuft. */
    sys_mem_fill(&_ebss, (volatile uint32_t *)(((uint32_t)__builtin_frame_address(0) - OWN_FRAME) & ~3u));
}

void sys_mem_read(sys_mem_t *m)
{
    m->flash_used = ADDR(_sidata) + (ADDR(_edata) - ADDR(_sdata)) - FLASH_BASE_ADDR;
    m->flash_size = FLASH_LIMIT - FLASH_BASE_ADDR;
    m->ram_fixed = ADDR(_ebss) - RAM_BASE_ADDR;
    m->ram_size = ADDR(_estack) - RAM_BASE_ADDR;
    m->stack_size = ADDR(_estack) - ADDR(_ebss);
    m->stack_max = m->stack_size - sys_mem_untouched(&_ebss, &_estack);
}

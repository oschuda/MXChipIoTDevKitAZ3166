/*
 * mock_hw.h - lenkt die Registerzugriffe der Hardwareschichten (firmware/platform/stm32f412rg/sys_*.c) auf ein
 * Registermodell um. Wird nur beim Host-Test per -include vorangestellt, zusammen mit -DSYS_HW_MOCK.
 */
#ifndef MOCK_HW_H
#define MOCK_HW_H

#include <stdint.h>

volatile uint32_t      *mock_reg(uint32_t addr);
const volatile uint8_t *mock_mem(uint32_t addr);
void                    mock_irq_save(uint32_t *v);
void                    mock_irq_restore(uint32_t v);

#define R(a)           (*mock_reg((uint32_t)(a)))
#define MEM8(a)        mock_mem((uint32_t)(a))
#define IRQ_SAVE(v)    mock_irq_save(&(v))
#define IRQ_RESTORE(v) mock_irq_restore(v)
#define RAMFUNC

#endif

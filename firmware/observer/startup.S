/* Observer startup: vector table and reset entry. */
	.syntax unified
	.thumb

#if defined(STM32F767xx)
#define IRQ_COUNT 110
#elif defined(STM32H743xx)
#define IRQ_COUNT 150
#else
#error "Define STM32F767xx or STM32H743xx"
#endif
#define TIM3_IRQ 29

	.section .isr_vector, "a", %progbits
	.global vectors
	.type vectors, %object
vectors:
	.word _estack
	.word Reset_Handler
	.word NMI_Handler
	.word HardFault_Handler
	.word MemManage_Handler
	.word BusFault_Handler
	.word UsageFault_Handler
	.word 0, 0, 0, 0
	.word SVC_Handler
	.word DebugMon_Handler
	.word 0
	.word PendSV_Handler
	.word SysTick_Handler
	.rept TIM3_IRQ
	.word Default_Handler
	.endr
	.word TIM3_IRQHandler
	.word TIM4_IRQHandler
	.rept IRQ_COUNT - TIM3_IRQ - 2
	.word Default_Handler
	.endr
	.size vectors, . - vectors

	.text
	.global Reset_Handler
	.type Reset_Handler, %function
	.thumb_func
Reset_Handler:
	ldr sp, =_estack	/* also when entered by a jump instead of a reset */
	ldr r0, =0xE000ED08	/* SCB->VTOR */
	ldr r1, =vectors
	str r1, [r0]
	dsb
	isb
	ldr r0, =_sdata		/* copy .data from Flash */
	ldr r1, =_edata
	ldr r2, =_sidata
1:	cmp r0, r1
	bhs 2f
	ldr r3, [r2], #4
	str r3, [r0], #4
	b 1b
2:	ldr r0, =_sbss		/* clear .bss */
	ldr r1, =_ebss
	movs r3, #0
3:	cmp r0, r1
	bhs 4f
	str r3, [r0], #4
	b 3b
4:	bl main
5:	b 5b
	.size Reset_Handler, . - Reset_Handler

	.type Default_Handler, %function
	.thumb_func
Default_Handler:
	b Default_Handler
	.size Default_Handler, . - Default_Handler

	.macro handler name
	.weak \name
	.thumb_set \name, Default_Handler
	.endm

	handler NMI_Handler
	handler HardFault_Handler
	handler MemManage_Handler
	handler BusFault_Handler
	handler UsageFault_Handler
	handler SVC_Handler
	handler DebugMon_Handler
	handler PendSV_Handler
	handler SysTick_Handler
	handler TIM3_IRQHandler
	handler TIM4_IRQHandler

/* Memory of the STM32L496 for ST's start-up code. `results` lies at the start of the
 * RAM, where host/minimal.py reads it. */
ENTRY(Reset_Handler)

MEMORY
{
	FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 512K
	RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 256K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
	.isr_vector : {
		KEEP(*(.isr_vector))
	} > FLASH

	.text : {
		*(.text .text.*)
		*(.rodata .rodata.*)
		. = ALIGN(4);
	} > FLASH

	.bss (NOLOAD) : {
		_sbss = .;
		*(.bss.results)
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(4);
		_ebss = .;
	} > RAM

	.data : {
		. = ALIGN(4);
		_sdata = .;
		*(.data .data.*)
		. = ALIGN(4);
		_edata = .;
	} > RAM AT > FLASH
	_sidata = LOADADDR(.data);
}

ASSERT(results == ORIGIN(RAM), "results must lie at the start of the RAM")

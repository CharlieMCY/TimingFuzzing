/* Observer memory layout. DMA_RAM, the start of the captured values, comes from
 * the command line: -Wl,--defsym=DMA_RAM=0x20020000 (F767 SRAM1) or 0x30000000
 * (H743 D2 SRAM1, which DMA1 can reach, unlike DTCM). */
ENTRY(Reset_Handler)

MEMORY
{
	FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 512K
	RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 128K
	DMA (rw) : ORIGIN = DMA_RAM, LENGTH = 128K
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

	.ARM.exidx : {
		*(.ARM.exidx .ARM.exidx.*)
	} > FLASH

	.data : {
		. = ALIGN(4);
		_sdata = .;
		*(.data .data.*)
		. = ALIGN(4);
		_edata = .;
	} > RAM AT > FLASH
	_sidata = LOADADDR(.data);

	.bss (NOLOAD) : {
		. = ALIGN(4);
		_sbss = .;
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(4);
		_ebss = .;
	} > RAM

	.dma (NOLOAD) : ALIGN(32) {
		*(.dma .dma.*)
		. = ALIGN(32);
	} > DMA

	ASSERT(_estack - _ebss >= 2K, "less than 2 KiB of RAM left for the stack")
}

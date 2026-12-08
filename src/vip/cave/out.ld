/* The radio's audio output thread inside the game: addresses are offsets from the game's base (eboot 01.002.001). */
OB    = 0xE7C6600;   /* the block (struct out_block in ../out_block.h), 0x100 bytes reserved in the tail of the game's data */
SITE8 = 0x1F6B348;   /* the text lookup 0x1F6B340, behind its first 8 bytes */
ENTRY(out_hook)
SECTIONS {
  . = 0x8F6BC60;      /* free text padding up to 0x8F6BF80, behind the text capture's pieces */
  .text : { *(.text.0hook) *(.text*) }
  ASSERT(. <= 0x8F6BF80, "audio output thread too big")
  . = 0xE7C6700;
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "no constants in memory: code pages are execute-only")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}

/* The menu's copy thread inside the game: addresses are offsets from the game's base (eboot 01.002.001). */
RB    = 0xE7C6500;   /* the block (struct rm_block in ../rm_block.h), 0x100 bytes reserved in the tail of the game's data */
BRIDGE = 0xE7C5800;  /* the frame-generation mod's bridge block (struct mvfg_bridge in ../../player/mvfg_bridge.h) */
SITE8 = 0x1F6B348;   /* the text lookup 0x1F6B340, behind its first 8 bytes */
ENTRY(rm_hook)
SECTIONS {
  . = 0x8F6A700;      /* free text padding up to 0x8F6AF80, behind the wheel picture's image hook */
  .text : { *(.text.0hook) *(.text*) }
  ASSERT(. <= 0x8F6AF80, "copy thread too big")
  . = 0xE7C6600;
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "no constants in memory: code pages are execute-only")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}

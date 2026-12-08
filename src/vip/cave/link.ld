/* The radio inject code inside the game: addresses are offsets from the game's base (eboot 01.002.001). */
RIST = 0xE7C6E00;   /* state block in the tail of the game's data segment */
AUDG = 0xE7BB860;
OUTG = 0xDD42B98;
GENF = 0x6049F0;    /* the wave player's own GenerateFrame */
ENTRY(ri_gen)
SECTIONS {
  . = 0x8F6B9A0;    /* free text padding; 0x8F6BC00 is the end of this piece */
  .text : { *(.text*) }
  ASSERT(. <= 0x8F6BC00, "radio inject cave too big")
  . = 0xE7C6E80;
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "no constants in memory: code pages are execute-only")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}

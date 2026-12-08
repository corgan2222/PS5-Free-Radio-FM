/* The icon hook inside the game: addresses are offsets from the game's base (eboot 01.002.001). */
IC      = 0xE7C63C0;   /* request block (struct IC in icon.c), 0x28 bytes in the tail of the game's data */
FACTORY = 0x8EE1900;   /* UI image factory (RawImage::Create) */
GETTEX  = 0x8EF1290;   /* the image's GetTexture */
SITE8   = 0x1F6B348;   /* the text lookup 0x1F6B340, behind its first 8 bytes */
ENTRY(icon_hook)
SECTIONS {
  . = 0x8F6B300;      /* free text padding up to 0x8F6B600; the image hook (cave/icon_cave.py) follows there */
  .text : { *(.text.0hook) *(.text*) }
  ASSERT(. <= 0x8F6B600, "icon hook too big")
  . = 0xE7C6400;
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "no constants in memory: code pages are execute-only")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}

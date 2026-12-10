/* radio_hook.c inside the game: every address is an offset from the game's base (eboot 01.002.001). */
hook_state = 0xE7C6E00;           /* shared state block in the tail of the game's data segment */
audio_globals = 0xE7BB860;        /* pointer to the audio globals (mixer tick at +0x1548) */
mixer_out = 0xDD42B98;            /* pointer to the output object (channel buffers at +0x28) */
game_generate_frame = 0x6049F0;   /* the wave player's own GenerateFrame */
ENTRY(radio_hook_frame)
SECTIONS {
  . = 0x8F6B9A0;                  /* unused padding in the game's code; the vtable slot points here */
  .text : { *(.text.radio_hook_frame) *(.text*) }
  ASSERT(. <= 0x8F6BC00, "radio hook does not fit: the next piece starts at 0x8F6BC00")
  . = 0xE7C6E80;
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "no constants in memory: code pages are execute-only")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}

SECTIONS
{
  .game_data 0x08820000 : { *(.game_data) }
}
INSERT AFTER .rodata;

#pragma once
// A distinct C symbol lets each caller cast the linked Thumb address to its own prototype.
#define LINKED_ROUTINE(name) extern const char link_##name[] __asm__(#name)
#define LINK(name, type) ((type)(unsigned)link_##name)
// Store a routine address in a 32-bit field.
#define LINK_ADDRESS(name) ((unsigned)link_##name)
// Resolve relative Thumb offsets using the relocated tables in scene_methods.s.
unsigned scene_method(const void *table, unsigned slot);

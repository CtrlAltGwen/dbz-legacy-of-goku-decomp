#pragma once
typedef unsigned long long DivResult;
DivResult unsigned_divmod(unsigned divisor, unsigned value);
DivResult signed_divmod(int divisor, int value);
unsigned string_length(const unsigned char *s);
void *allocate_storage(unsigned count);

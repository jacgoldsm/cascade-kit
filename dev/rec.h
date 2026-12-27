#pragma once
#pragma pack(push, 1)
struct Rec { unsigned char b[61]; unsigned char stm, ply; signed char cap; short score; unsigned short move; unsigned char win; unsigned char pad; };
#pragma pack(pop)
static_assert(sizeof(Rec) == 70, "Rec");

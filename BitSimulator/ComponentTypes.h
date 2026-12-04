#pragma once
#include <cstdint>

using u8  = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

enum class RegisterType : u8 { SR, JK, D, T };
enum class GateType : u8 { NOT, AND, OR, XOR, NAND, NOR, XNOR };
enum class PortType : u8 { IN, OUT };
enum class MuxType : u8 { MUX, DEMUX };
enum class IOType : u8 { IN, OUT };

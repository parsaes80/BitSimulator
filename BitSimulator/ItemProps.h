#pragma once
#include "ComponentTypes.h"
#include <QList>
#include <cstdint>
#include <QString>
#include <variant>
#include <vector>

// Also the defaults of the tool that places new components, so one editor serves both

struct GateProps {
    static constexpr int MinInputs = 2;
    static constexpr int DefaultMaxInputs = 8;

    GateType type = GateType::AND;
    int numInputs = 2;                 // always 1 for NOT
    GateProps normalized() const;
    bool operator==(const GateProps&) const = default;
};

struct RegisterProps {
    RegisterType type = RegisterType::D;
    bool edgeTriggered = true;         // false: latch
    bool hasEnable = true;
    // D and T: the second pin resets to resetValue on the clock edge, or at once with asyncReset
    bool asyncReset = false;
    bool resetValue = false;
    bool operator==(const RegisterProps&) const = default;
};

struct MuxProps {
    static constexpr int MinInputs = 2;
    static constexpr int DefaultMaxInputs = 8;

    MuxType type = MuxType::MUX;
    int numInputs = 2;
    int selectLineCount() const;
    MuxProps normalized() const;
    bool operator==(const MuxProps&) const = default;
};

struct DisplayProps {
    static constexpr int MinInputs = 1;
    static constexpr int DefaultMaxInputs = 8;
    static constexpr int MinOutputs = 0;
    static constexpr int DefaultMaxOutputs = 8;

    int numInputs = 2;
    int numOutputs = 2;
    DisplayProps normalized() const;
    bool operator==(const DisplayProps&) const = default;
};

enum class SourceMode : std::uint8_t {
    Counter,      // wraps at the bit width
    GrayCode,     // a counter in Gray code: one pin changes per step
    WalkingOne,   // 0001, 0010, 0100, 1000, 0001, ...
    Random,       // the same sequence on every run
    List,
    Waveforms,    // one 0/1 pattern per pin
    Constant,
};

struct SourceProps {
    static constexpr int MaxBits = 65536;           // a guard only: values are kept 64 bits per word, so any width works
    static constexpr int MaxSteps = 65536;
    static constexpr int MaxTicksPerStep = 1000000;

    SourceMode mode = SourceMode::Counter;
    int bits = 3;                                   // output pins
    int ticksPerStep = 1;                           // a new value every this many ticks (not for Constant)

    // Every mode's settings are kept, so switching modes loses nothing
    bool countDown = false;                         // Counter, Gray code, Walking one
    std::uint64_t start = 0;                        // Counter, Gray code
    std::uint64_t step = 1;                         // Counter
    std::uint32_t seed = 1;                         // Random
    QList<std::uint64_t> values{2, 5};              // List
    QList<QList<bool>> waves{{false, true}};        // Waveforms: one pattern per pin, lowest first
    std::uint64_t constant = 0;                     // Constant
    bool repeat = true;                             // List, Waveforms; false: hold the last value

    static SourceProps waveform(const QList<bool>& pattern);
    static SourceProps list(const QList<std::uint64_t>& numbers, int bits);
    static SourceProps counter(int bits, int ticksPerStep = 1);
    static SourceProps constantOf(std::uint64_t value, int bits);

    // Pins needed to represent the list or constant, independent of the configured width.
    int minimumBits() const;
    SourceProps normalized() const;
    // The value at `tick` (0 = first tick of the run), 64 pins per word: word w holds pins 64w to 64w+63, lowest first
    std::uint64_t wordAt(std::uint64_t tick, int word) const;
    std::uint64_t valueAt(std::uint64_t tick) const { return wordAt(tick, 0); }   // pins 0-63
    std::vector<bool> bitsAt(std::uint64_t tick) const;                            // every pin, lowest first
    int wordCount() const { return (bits > 0 ? bits + 63 : 64) / 64; }

    bool operator==(const SourceProps&) const = default;
};

// Pins are consecutive, lowest bit first
struct BlockPort {
    QString name;
    bool output = false;
    int width = 1;
    bool operator==(const BlockPort&) const = default;
};

// A submodule instance; double-click opens it, nothing to edit
struct BlockProps {
    QString instance;               // e.g. "alu"
    QString module;                 // e.g. "ALU"
    QList<BlockPort> ports;         // by name; inputs left, outputs right
    bool operator==(const BlockProps&) const = default;
};

using ItemProps = std::variant<GateProps, RegisterProps, MuxProps, SourceProps, DisplayProps, BlockProps>;

// Index of T in ItemProps
template <typename T, std::size_t Index = 0>
consteval std::size_t itemKind()
{
    if constexpr (std::is_same_v<T, std::variant_alternative_t<Index, ItemProps>>) return Index;
    else return itemKind<T, Index + 1>();
}
inline constexpr std::size_t itemKindCount = std::variant_size_v<ItemProps>;

QString gateTypeName(GateType type);
QString registerTypeName(RegisterType type);
QString sourceModeName(SourceMode mode);
QString itemTitle(const ItemProps& props);

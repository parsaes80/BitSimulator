#include "ItemProps.h"
#include <QCoreApplication>
#include <algorithm>
#include <bit>

GateProps GateProps::normalized() const
{
    return {type, type == GateType::NOT ? 1 : std::max(numInputs, MinInputs)};
}

MuxProps MuxProps::normalized() const
{
    return {type, std::max(numInputs, MinInputs)};
}

int MuxProps::selectLineCount() const
{
    return static_cast<int>(std::bit_width(static_cast<unsigned>(std::max(numInputs, MinInputs) - 1)));
}

DisplayProps DisplayProps::normalized() const
{
    return {std::max(numInputs, MinInputs), std::max(numOutputs, MinOutputs)};
}

namespace {
// splitmix64: a stateless hash that looks random
std::uint64_t sourceHash(std::uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

// The entry used at step n: wraps around, or without repeat holds the last one
qsizetype stepIndex(std::uint64_t n, qsizetype size, bool repeat)
{
    const auto count = static_cast<std::uint64_t>(size);
    return static_cast<qsizetype>(repeat ? n % count : std::min(n, count - 1));
}
}

SourceProps SourceProps::waveform(const QList<bool>& pattern)
{
    SourceProps p;
    p.mode = SourceMode::Waveforms;
    p.bits = 1;
    p.waves = {pattern};
    return p;
}

SourceProps SourceProps::list(const QList<std::uint64_t>& numbers, int bits)
{
    SourceProps p;
    p.mode = SourceMode::List;
    p.values = numbers;
    p.bits = bits;
    return p;
}

SourceProps SourceProps::counter(int bits, int ticksPerStep)
{
    SourceProps p;
    p.mode = SourceMode::Counter;
    p.bits = bits;
    p.ticksPerStep = ticksPerStep;
    return p;
}

SourceProps SourceProps::constantOf(std::uint64_t value, int bits)
{
    SourceProps p;
    p.mode = SourceMode::Constant;
    p.bits = bits;
    p.constant = value;
    return p;
}

namespace {
// 64 x 64 -> 128 bits, without __int128 (MSVC has none)
void multiply(std::uint64_t a, std::uint64_t b, std::uint64_t& high, std::uint64_t& low)
{
    const std::uint64_t a0 = a & 0xFFFF'FFFF, a1 = a >> 32, b0 = b & 0xFFFF'FFFF, b1 = b >> 32;
    const std::uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    const std::uint64_t middle = (p00 >> 32) + (p01 & 0xFFFF'FFFF) + (p10 & 0xFFFF'FFFF);
    low = (middle << 32) | (p00 & 0xFFFF'FFFF);
    high = p11 + (p01 >> 32) + (p10 >> 32) + (middle >> 32);
}

// Word `word` of start ± n·step in two's complement; it fits in 128 bits, so words 2 and up are 0, or all ones below zero
std::uint64_t countWord(std::uint64_t start, std::uint64_t n, std::uint64_t step, bool down, int word)
{
    std::uint64_t high = 0, low = 0;
    multiply(n, step, high, low);
    if (!down) {
        const std::uint64_t sum = start + low;
        if (word == 0) return sum;
        return word == 1 ? high + (sum < start) : 0;
    }
    const bool borrow = start < low;
    if (word == 0) return start - low;
    if (word == 1) return std::uint64_t{0} - high - borrow;
    return high != 0 || borrow ? ~std::uint64_t{0} : 0;   // below zero: all ones, as it wraps
}
}

std::uint64_t SourceProps::wordAt(std::uint64_t tick, int word) const
{
    const int width = std::clamp(bits, 1, MaxBits);
    if (word < 0 || word >= (width + 63) / 64) return 0;
    const int pinsInWord = std::min(64, width - 64 * word);
    const std::uint64_t mask = pinsInWord == 64 ? ~std::uint64_t{0} : (std::uint64_t{1} << pinsInWord) - 1;
    const std::uint64_t n = tick / static_cast<std::uint64_t>(std::max(ticksPerStep, 1));   // which step

    switch (mode) {
    case SourceMode::Counter:
        // Wraps at the bit width: two's complement, cut to the pins
        return countWord(start, n, step, countDown, word) & mask;
    case SourceMode::GrayCode: {
        // count ^ (count >> 1), where the shift brings in the next word's lowest bit
        const auto count = [&](int w) {
            if (w >= (width + 63) / 64) return std::uint64_t{0};
            const int pins = std::min(64, width - 64 * w);
            return countWord(start, n, 1, countDown, w) & (pins == 64 ? ~std::uint64_t{0} : (std::uint64_t{1} << pins) - 1);
        };
        const std::uint64_t here = count(word);
        return (here ^ (here >> 1) ^ (count(word + 1) << 63)) & mask;
    }
    case SourceMode::WalkingOne: {
        const int pin = static_cast<int>(n % static_cast<std::uint64_t>(width));
        const int lit = countDown ? width - 1 - pin : pin;
        return lit / 64 == word ? std::uint64_t{1} << (lit % 64) : 0;
    }
    case SourceMode::Random: {
        // Word 0 as before 64-bit words, so saved circuits keep their sequence; the others hashed from it
        const std::uint64_t first = sourceHash((std::uint64_t{seed} << 32) ^ sourceHash(n));
        return (word == 0 ? first : sourceHash(first + std::uint64_t(word))) & mask;
    }
    case SourceMode::List:
        if (values.isEmpty() || word > 0) return 0;
        return values[stepIndex(n, values.size(), repeat)] & mask;
    case SourceMode::Waveforms: {
        std::uint64_t value = 0;
        const int end = std::min<int>(64 * word + pinsInWord, static_cast<int>(waves.size()));
        for (int pin = 64 * word; pin < end; pin++) {
            const QList<bool>& wave = waves[pin];
            if (!wave.isEmpty() && wave[stepIndex(n, wave.size(), repeat)]) value |= std::uint64_t{1} << (pin - 64 * word);
        }
        return value;
    }
    case SourceMode::Constant:
        return word == 0 ? constant & mask : 0;
    }
    return 0;
}

std::vector<bool> SourceProps::bitsAt(std::uint64_t tick) const
{
    std::vector<bool> result(static_cast<size_t>(std::clamp(bits, 1, MaxBits)));
    std::uint64_t word = 0;
    for (size_t pin = 0; pin < result.size(); pin++) {
        if (pin % 64 == 0) word = wordAt(tick, static_cast<int>(pin / 64));
        result[pin] = (word >> (pin % 64)) & 1;
    }
    return result;
}

int SourceProps::minimumBits() const
{
    std::uint64_t largest = 0;
    if (mode == SourceMode::List && !values.isEmpty()) largest = *std::ranges::max_element(values);
    if (mode == SourceMode::Constant) largest = constant;
    return std::max(1, static_cast<int>(std::bit_width(largest)));
}

// Clamps the limits; enough pins for a list or constant, one pattern per pin
SourceProps SourceProps::normalized() const
{
    SourceProps p = *this;
    p.ticksPerStep = std::clamp(p.ticksPerStep, 1, MaxTicksPerStep);

    if (p.values.isEmpty()) p.values.append(0);
    if (p.values.size() > MaxSteps) p.values.resize(MaxSteps);

    p.bits = std::clamp(p.bits, p.minimumBits(), MaxBits);

    // Patterns of removed pins are kept for when they come back
    if (p.mode == SourceMode::Waveforms) {
        while (p.waves.size() < p.bits) p.waves.append(QList<bool>{false});
        for (QList<bool>& wave : p.waves) {
            if (wave.isEmpty()) wave.append(false);
            if (wave.size() > MaxSteps) wave.resize(MaxSteps);
        }
    }
    return p;
}

QString gateTypeName(GateType type)
{
    using namespace Qt::StringLiterals;
    switch (type) {
    case GateType::AND:  return u"AND"_s;
    case GateType::OR:   return u"OR"_s;
    case GateType::XOR:  return u"XOR"_s;
    case GateType::NAND: return u"NAND"_s;
    case GateType::NOR:  return u"NOR"_s;
    case GateType::XNOR: return u"XNOR"_s;
    case GateType::NOT:  return u"NOT"_s;
    }
    return {};
}

QString registerTypeName(RegisterType type)
{
    using namespace Qt::StringLiterals;
    switch (type) {
    case RegisterType::SR: return u"SR"_s;
    case RegisterType::JK: return u"JK"_s;
    case RegisterType::D:  return u"D"_s;
    case RegisterType::T:  return u"T"_s;
    }
    return {};
}

QString sourceModeName(SourceMode mode)
{
    switch (mode) {
    case SourceMode::Counter:    return QCoreApplication::translate("ItemProps", "Counter");
    case SourceMode::GrayCode:   return QCoreApplication::translate("ItemProps", "Gray code");
    case SourceMode::WalkingOne: return QCoreApplication::translate("ItemProps", "Walking one");
    case SourceMode::Random:     return QCoreApplication::translate("ItemProps", "Random");
    case SourceMode::List:       return QCoreApplication::translate("ItemProps", "List");
    case SourceMode::Waveforms:  return QCoreApplication::translate("ItemProps", "Waveform");
    case SourceMode::Constant:   return QCoreApplication::translate("ItemProps", "Constant");
    }
    return {};
}

// e.g. "NAND gate", "D flip-flop"
QString itemTitle(const ItemProps& props)
{
    struct Visitor {
        QString operator()(const GateProps& p) const { return QCoreApplication::translate("ItemProps", "%1 gate").arg(gateTypeName(p.type)); }
        QString operator()(const RegisterProps& p) const {
            return (p.edgeTriggered ? QCoreApplication::translate("ItemProps", "%1 flip-flop")
                                    : QCoreApplication::translate("ItemProps", "%1 latch")).arg(registerTypeName(p.type));
        }
        QString operator()(const MuxProps&) const { return QCoreApplication::translate("ItemProps", "Multiplexer"); }
        QString operator()(const SourceProps& p) const {
            return QCoreApplication::translate("ItemProps", "%1 source").arg(sourceModeName(p.mode));
        }
        QString operator()(const DisplayProps&) const { return QCoreApplication::translate("ItemProps", "Display"); }
        QString operator()(const BlockProps& p) const {
            return QCoreApplication::translate("ItemProps", "%1 (%2)").arg(p.instance, p.module);
        }
    };
    return std::visit(Visitor{}, props);
}

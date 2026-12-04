#include "NetDesign.h"
#include "Items.h"
#include <QRegularExpression>

NodePins NetNode::pins() const
{
    using namespace Qt::StringLiterals;
    NodePins pins;
    const auto bitOf = [this](const QString& name) {
        const NetPort* namedPort = port(name);
        return namedPort && !namedPort->bits.isEmpty() ? namedPort->bits.first() : 0;
    };
    const auto allBits = [this](PortType type) {
        QList<int> bits;
        for (const NetPort& port : ports) {
            if (port.type == type) bits += port.bits;
        }
        return bits;
    };

    if (std::holds_alternative<GateType>(type)) {
        pins.inputs = allBits(PortType::IN);
        pins.outputs = {bitOf(u"Y"_s)};
    } else if (std::holds_alternative<MuxType>(type)) {
        pins.inputs = {bitOf(u"A"_s), bitOf(u"B"_s)};   // A when S = 0, B when S = 1
        pins.select = {bitOf(u"S"_s)};
        pins.outputs = {bitOf(u"Y"_s)};
    } else if (std::holds_alternative<FlipFlop>(type)) {
        pins.inputs = {bitOf(u"D"_s)};
        pins.clock = bitOf(u"C"_s);
        pins.enable = bitOf(u"E"_s);
        pins.input2 = bitOf(u"R"_s);
        pins.outputs = {bitOf(u"Q"_s)};
    } else {
        // Ports, blocks and the constant: every bit, ports in name order
        pins.inputs = allBits(PortType::IN);
        pins.outputs = allBits(PortType::OUT);
    }
    return pins;
}

bool NetNode::isModulePort(IOType direction) const
{
    const auto* io = std::get_if<IOType>(&type);
    return io && *io == direction;
}

const QList<int>& NetNode::portBits() const
{
    static const QList<int> none;
    return ports.isEmpty() ? none : ports.first().bits;
}

// The module port's name; empty for other nodes
QString NetNode::portName() const
{
    return std::holds_alternative<IOType>(type) ? id : QString();
}

// "rst"/"reset" as a word of the name, also active-low ("rst_n"); not "first" or "burst"
static bool isResetName(const QString& name)
{
    using namespace Qt::StringLiterals;
    static const QRegularExpression reset(u"(^|_)[as]?(rst|reset)(n|_n|b|_b)?($|_)"_s,
                                          QRegularExpression::CaseInsensitiveOption);
    return reset.match(name).hasMatch();
}

// topLevel: ports become sources and displays; inside a block they are port tags, not components
std::optional<ItemProps> NetNode::schematicProps(const NodePins& pins, bool topLevel) const
{
    if (const auto* gate = std::get_if<GateType>(&type)) return GateProps{*gate, int(pins.inputs.size())}.normalized();
    if (std::holds_alternative<MuxType>(type)) return MuxProps{MuxType::MUX, 2};
    if (const auto* ff = std::get_if<FlipFlop>(&type)) {
        return RegisterProps{RegisterType::D, !ff->latch, true, ff->reset == FlipFlop::Reset::Async, ff->resetValue};
    }
    if (const auto* ref = std::get_if<ModuleRef>(&type)) {
        BlockProps props{id, ref->module, {}};
        for (const NetPort& port : ports) {
            if (!port.bits.isEmpty()) props.ports.append({port.name, port.type == PortType::OUT, int(port.bits.size())});
        }
        return props;
    }
    if (std::holds_alternative<ConstOne>(type)) return SourceProps::constantOf(1, 1);
    if (!topLevel) return std::nullopt;
    const int width = int(portBits().size());
    // 1-bit inputs toggle (a clock) but resets stay 0; wider ones count, 2 ticks per value
    if (isModulePort(IOType::IN)) {
        if (width == 1 && isResetName(id)) return SourceProps::constantOf(0, 1);
        return width == 1 ? SourceProps::waveform({false, true}) : SourceProps::counter(std::clamp(width, 1, SourceProps::MaxBits), 2);
    }
    return DisplayProps{std::max(width, 1), 0};
}

// Its component's size, or its port tag's inside a block
QSizeF NetNode::schematicSize(bool topLevel) const
{
    if (const auto props = schematicProps(pins(), topLevel)) return componentSize(*props, portName());
    return terminalSize(id, int(portBits().size()));
}

QHash<QString, QList<int>> NetModule::portBitsByName() const
{
    QHash<QString, QList<int>> bits;
    for (const NetNode& node : nodes) {
        if (!std::holds_alternative<IOType>(node.type) || node.ports.isEmpty()) continue;
        bits.insert(node.id, node.ports.first().bits);
    }
    return bits;
}

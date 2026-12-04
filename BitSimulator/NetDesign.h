#pragma once
#include "ItemProps.h"
#include <QHash>
#include <QList>
#include <QPointF>
#include <QString>
#include <QSizeF>
#include <optional>
#include <algorithm>
#include <variant>

struct ModuleRef {
    QString module;
    bool operator==(const ModuleRef&) const = default;
};

// After dfflegalize: clock, enable and reset active-high, rising edge, powers up as 0. Ports D Q C E R.
struct FlipFlop {
    enum class Reset : std::uint8_t { None, Sync, Async };
    bool latch = false;             // follows D while E is 1 (no clock)
    Reset reset = Reset::None;      // Sync: R acts on the clock edge, Async: at once
    bool resetValue = false;        // what R sets Q to
    bool operator==(const FlipFlop&) const = default;
};

struct ConstOne {
    bool operator==(const ConstOne&) const = default;
};

struct NetPort {
    QString name;
    PortType type = PortType::IN;   // IN: the node reads these bits
    QList<int> bits;                // lowest bit first: 0 = tied low, 1 = tied high, 2 and up = net IDs
};

// A node's bits per canvas pin, in pin order; unconnected pins are bit 0
struct NodePins {
    QList<int> inputs;              // gate inputs; mux data inputs (A, B); register D; block / output port bits
    QList<int> select;              // mux select (S)
    int clock = 0;                  // register C
    int enable = 0;                 // register E
    int input2 = 0;                 // register R (reset)
    QList<int> outputs;             // gate Y; mux Y; register Q; block / input port bits; constant
};

struct NetNode {
    QString id;                     // a yosys cell, port or instance name
    std::variant<GateType, MuxType, FlipFlop, IOType, ModuleRef, ConstOne> type;
    QList<NetPort> ports;           // by name, so pins keep their order
    QPointF position;

    NodePins pins() const;
    bool isModulePort(IOType direction) const;
    const QList<int>& portBits() const;
    QString portName() const;

    // Inside a block, module ports are drawn as terminal labels.
    std::optional<ItemProps> schematicProps(const NodePins& pins, bool topLevel) const;
    QSizeF schematicSize(bool topLevel) const;

    const NetPort* port(const QString& name) const
    {
        const auto it = std::ranges::find(ports, name, &NetPort::name);
        return it == ports.end() ? nullptr : &*it;
    }
};

struct NetModule {
    QString name;
    QList<NetNode> nodes;

    QHash<QString, QList<int>> portBitsByName() const;
};

struct NetDesign {
    QString top;                    // the module no other module uses
    QHash<QString, NetModule> modules;

    bool isEmpty() const { return modules.isEmpty(); }
    const NetModule* module(const QString& name) const
    {
        const auto it = modules.constFind(name);
        return it == modules.constEnd() ? nullptr : &*it;
    }
};

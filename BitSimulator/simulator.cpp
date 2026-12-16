#include "simulator.h"
#include <QDebug>
#include <QTimer>
#include <chrono>

namespace {
// S (J) sets, R (K) resets, both hold SR and toggle JK, neither holds
bool setOrReset(RegisterType type, bool stored, bool set, bool reset)
{
    if (set != reset) return set;
    return (set && type == RegisterType::JK) ? !stored : stored;
}
}

void Simulator::clearCircuit() {
    m_nets.clear();
    m_gates.clear();
    m_registers.clear();
    m_sources.clear();
    m_muxes.clear();
    m_gateFanout.clear();
    m_MuxFanout.clear();
    m_eventQueue.clear();
    m_inQueue.clear();
}

void Simulator::processGates(u32 changedNetId) {
    const auto& fanout = m_gateFanout[changedNetId];
    for (u32 gateIdx : fanout) {
        Gate& gate = m_gates[gateIdx];

        if (gate.outID == 0) {
            continue;
        }

        const std::vector<u32>& inputs = gate.inIDs;

        bool newOutput;

        // AND/OR families stop at the first controlling input
        switch (gate.gateType) {
        case GateType::AND:
        case GateType::NAND:
            newOutput = true;
            for (u32 netId : inputs) {
                if (!m_nets[netId]) { newOutput = false; break; }
            }
            if (gate.gateType == GateType::NAND) newOutput = !newOutput;
            break;
        case GateType::OR:
        case GateType::NOR:
            newOutput = false;
            for (u32 netId : inputs) {
                if (m_nets[netId]) { newOutput = true; break; }
            }
            if (gate.gateType == GateType::NOR) newOutput = !newOutput;
            break;
        case GateType::XOR:
        case GateType::XNOR:
            newOutput = false;
            for (u32 netId : inputs) {
                newOutput ^= (m_nets[netId] != 0);
            }
            if (gate.gateType == GateType::XNOR) newOutput = !newOutput;
            break;
        case GateType::NOT:
            newOutput = inputs.empty() ? false : !m_nets[inputs[0]];
            break;
        default:
            newOutput = false;
            break;
        }

        u32 outputNetId = gate.outID;

        bool oldValue = m_nets[outputNetId];

        if (oldValue != newOutput) {
            m_nets[outputNetId] = newOutput;
            enqueue(outputNetId);
        }
    }
}

void Simulator::processMuxes(u32 changedNetId) {
    const auto& fanout = m_MuxFanout[changedNetId];
    for (u32 muxIdx : fanout) {
        Mux& mux = m_muxes[muxIdx];

        if (mux.outID == 0) {
            continue;
        }

        u32 selectedIndex = 0;
        for (size_t i = 0; i < mux.inAddress.size(); i++) {
            u32 addrNetId = mux.inAddress[i];
            if (m_nets[addrNetId]) {
                selectedIndex |= (1 << i);
            }
        }

        if (selectedIndex >= mux.inData.size()) {
            selectedIndex = mux.inData.size() - 1;
        }

        u32 selectedDataNetId = mux.inData[selectedIndex];
        bool newOutput = m_nets[selectedDataNetId];

        u32 outputNetId = mux.outID;

        bool oldValue = m_nets[outputNetId];
        if (oldValue != newOutput) {
            m_nets[outputNetId] = newOutput;
            enqueue(outputNetId);
        }
    }
}

void Simulator::processRegisters(bool firstTick) {
    for (auto& reg : m_registers) {
        // Net 0 is "not connected" and always reads 0
        const bool hasClock = reg.clkID != 0;
        const bool hasEnable = reg.enableID != 0;
        const bool clock = m_nets[reg.clkID];
        const bool enable = m_nets[reg.enableID];
        const bool input1 = m_nets[reg.inID];     // D, T, S or J
        const bool input2 = m_nets[reg.InID2];    // reset of D and T, R or K

        const bool hasReset = reg.regType == RegisterType::D || reg.regType == RegisterType::T;

        if (hasClock) {
            // Flip-flop: rising edge when enabled; an asynchronous reset acts at once
            const bool risingEdge = !firstTick && !reg.prevClkState && clock;
            reg.prevClkState = clock;
            if (hasReset && reg.asyncReset && input2) {
                reg.storedValue = reg.resetValue;
                continue;
            }
            if (!risingEdge || (hasEnable && !enable)) continue;
            switch (reg.regType) {
            case RegisterType::D: reg.storedValue = input2 ? reg.resetValue : input1; break;
            case RegisterType::T: reg.storedValue = input2 ? reg.resetValue : (input1 != reg.storedValue); break;   // T = 1 toggles
            case RegisterType::SR:
            case RegisterType::JK: reg.storedValue = setOrReset(reg.regType, reg.storedValue, input1, input2); break;
            }
        } else if (!hasEnable || enable) {
            // Latch: follows its inputs while enabled; JK with J = K = 1 toggles once per tick
            switch (reg.regType) {
            case RegisterType::D:
            case RegisterType::T: reg.storedValue = input1; break;
            case RegisterType::SR: reg.storedValue = setOrReset(reg.regType, reg.storedValue, input1, input2); break;
            case RegisterType::JK:
                if (!(input1 && input2)) {
                    reg.storedValue = setOrReset(reg.regType, reg.storedValue, input1, input2);
                } else if (!reg.toggledThisTick) {
                    reg.storedValue = !reg.storedValue;
                    reg.toggledThisTick = true;
                }
                break;
            }
        }
    }
}

void Simulator::tick() {
    const bool firstTick = m_firstTick;
    if (m_firstTick) {
        // Every net once, net 0 too: a gate with only unwired inputs would never be evaluated
        for (size_t i = 0; i < m_nets.size(); i++) {
            enqueue(i);
        }
        m_firstTick = false;
    }

    const u64 tick = m_tick++;
    for (const auto& source : m_sources) {
        u64 value = 0;
        for (size_t bit = 0; bit < source.outIDs.size(); bit++) {
            if (bit % 64 == 0) value = source.props.wordAt(tick, int(bit / 64));
            const u32 net = source.outIDs[bit];
            if (net == 0) {continue;}
            const u8 level = (value >> (bit % 64)) & 1;
            if (m_nets[net] != level) {
                m_nets[net] = level;
                enqueue(net);
            }
        }
    }

    // Like an HDL clock edge: all registers sample what settled, then their outputs change, until nothing does
    for (auto& reg : m_registers) reg.toggledThisTick = false;
    size_t head = 0;
    int propagationSteps = 0;
    settle(head, propagationSteps);
    for (int round = 0; round < MaxRegisterRounds; round++) {
        processRegisters(firstTick);
        if (!driveRegisterOutputs()) break;
        settle(head, propagationSteps);
    }

    recordWaveChanges(tick);

    // Entries left after the step limit carry over to the next tick
    m_eventQueue.erase(m_eventQueue.begin(), m_eventQueue.begin() + head);

    SimResult result;
    result.runId = m_runId;
    result.sourceTick = tick;
    result.registerValues.reserve(m_registers.size());
    for (const auto& reg : m_registers) {result.registerValues.push_back(reg.storedValue);}

    result.netValues = m_nets;
    // After recording, so whatever the result sets off finds this tick in the waveforms
    sendResult(std::move(result));
}

void Simulator::settle(size_t& head, int& steps)
{
    while (head < m_eventQueue.size() && steps < MaxPropagationSteps) {
        const u32 changedNetId = m_eventQueue[head++];
        m_inQueue[changedNetId] = 0;
        processGates(changedNetId);
        processMuxes(changedNetId);
        steps++;
    }
}

bool Simulator::driveRegisterOutputs()
{
    bool changed = false;
    for (const auto& reg : m_registers) {
        if (!reg.outID) continue;
        if (m_nets[reg.outID] == u8(reg.storedValue)) continue;
        m_nets[reg.outID] = reg.storedValue;
        enqueue(reg.outID);
        changed = true;
    }
    return changed;
}

void Simulator::recordWaveChanges(u64 tick)
{
    // Compared with the last recorded value: a net may be queued twice or change back
    for (const u32 net : m_eventQueue) {
        const u32 slot = m_recordedSlot[net];
        if (!slot) continue;
        const u8 value = m_nets[net];
        if (value == m_recordedValues[slot - 1]) continue;
        m_recordedValues[slot - 1] = value;
        m_waveChanges.changes.push_back({tick, net});
    }
    m_waveChanges.lastTick = tick;
    m_waveChanges.hasTicks = true;
    if (m_sinceWaveReport.elapsed() >= WaveReportMs) reportWaveChanges();
}

void Simulator::reportWaveChanges()
{
    m_sinceWaveReport.restart();
    if (!m_waveChanges.hasTicks) return;
    WaveChanges report;
    report.runId = m_waveChanges.runId;
    report.lastTick = m_waveChanges.lastTick;
    report.hasTicks = true;
    std::swap(report.changes, m_waveChanges.changes);
    m_waveChanges.hasTicks = false;
    sendWaveChanges(std::move(report));
}

void Simulator::receiveCircuit(ExportGraph graph){

    reportWaveChanges();   // a run that was not stopped first
    clearCircuit();

    m_gates = graph.gates;
    m_sources = graph.sources;
    m_registers = graph.registers;
    m_muxes = graph.muxes;

    m_firstTick = true;
    m_tick = 0;
    m_runId = graph.runId;

    // Every recorded net starts at 0; the first tick reports the ones that are not
    m_recordedNets = graph.recordedNets;
    std::erase_if(m_recordedNets, [&graph](u32 net) { return net == 0 || net > graph.numNets; });
    m_recordedValues.assign(m_recordedNets.size(), 0);
    m_recordedSlot.assign(size_t(graph.numNets) + 1, 0);
    for (size_t i = 0; i < m_recordedNets.size(); i++) m_recordedSlot[m_recordedNets[i]] = u32(i + 1);
    m_waveChanges = WaveChanges{};
    m_waveChanges.runId = graph.runId;
    m_sinceWaveReport.start();
    const size_t numNets = graph.numNets;   // the GUI's wire map is not ours to read
    m_nets.assign(numNets + 1, 0);
    m_inQueue.assign(numNets + 1, 0);
    m_eventQueue.reserve(numNets + 1);

    m_gateFanout.assign(numNets + 1, {});
    m_MuxFanout.assign(numNets + 1, {});

    for (size_t gateIdx = 0; gateIdx < m_gates.size(); gateIdx++) {
        Gate& gate = m_gates[gateIdx];
        for (auto inputNetId: gate.inIDs) {
            m_gateFanout[inputNetId].push_back(gateIdx);
        }
    }

    for (size_t muxIdx = 0; muxIdx < m_muxes.size(); muxIdx++) {
        Mux& mux = m_muxes[muxIdx];
        for (auto inputNetId : mux.inData) {
            if (inputNetId != 0) {
                m_MuxFanout[inputNetId].push_back(muxIdx);
            }
        }
        for (auto inputNetId : mux.inAddress) {
            if (inputNetId != 0) {
                m_MuxFanout[inputNetId].push_back(muxIdx);
            }
        }
    }

    m_running = true;

    // The first values at once, not one timer period later
    tick();
    if (m_timer) m_timer->start();
}

void Simulator::setRunning(bool running) {
    m_running = running;
    if (!running) reportWaveChanges();   // a paused run's waveforms reach the newest tick
}

void Simulator::unloadCircuit() {
    m_running = false;
    reportWaveChanges();
    m_recordedNets.clear();
    m_recordedValues.clear();
    m_recordedSlot.clear();
    clearCircuit();
}

void Simulator::setTimerPeriod(int milliseconds) {
    if (m_timer) m_timer->setInterval(milliseconds);
}

void Simulator::printRunDataInfo() {
    if (m_tickCount == 0) {
        qDebug() << "No tick timings recorded.";
        return;
    }

    double average = static_cast<double>(m_tickMicrosTotal) / static_cast<double>(m_tickCount);
    qDebug() << "Average tick execution time:" << average << "microseconds";
}

void Simulator::SimController() {
    m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, [this]() {
        if (m_running) {
            auto startTime = std::chrono::high_resolution_clock::now();

            tick();

            auto endTime = std::chrono::high_resolution_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);

            m_tickMicrosTotal += duration.count();
            m_tickCount++;
        }
        });
    m_timer->start(100);
}

#pragma once
#include "ItemProps.h"
#include <utility>
#include <vector>

struct Register {
    u32 inID;
    u32 InID2; // R of SR, K of JK, reset of D and T
    u32 outID;
    u32 clkID;
    u32 enableID;
    RegisterType regType;
    bool asyncReset = false;    // D and T: InID2 resets without waiting for the clock
    bool resetValue = false;    // D and T: what InID2 sets the register to
    bool storedValue = false;
    bool prevClkState = false;
    bool toggledThisTick = false;   // a JK latch with J = K = 1 toggles at most once per tick
    Register() = default;
    Register(RegisterType t, u32 inId, u32 inId2, u32 outId, u32 clkId, u32 enId, bool asyncReset = false, bool resetValue = false)
        : inID(inId), InID2(inId2), outID(outId), clkID(clkId), enableID(enId), regType(t), asyncReset(asyncReset), resetValue(resetValue) {}
};

struct Gate {
    std::vector<u32> inIDs;
    u32 outID;
    GateType gateType;
    Gate() = default;
    Gate(GateType t, std::vector<u32> inIds, u32 outId) : inIDs(std::move(inIds)), outID(outId), gateType(t) {}
};

// Drives props.wordAt(tick, ...) onto outIDs every tick, 64 pins per word
struct Source {
    std::vector<u32> outIDs;   // lowest bit first; 0 = not connected
    SourceProps props;
    Source() = default;
    Source(std::vector<u32> outIDs, SourceProps props) : outIDs(std::move(outIDs)), props(std::move(props)) {}
};

struct Mux {
    std::vector<u32> inData;
    std::vector<u32> inAddress;
    u32 outID;
    Mux() = default;
    Mux(std::vector<u32> data, std::vector<u32> address, u32 out)
        : inData(std::move(data)), inAddress(std::move(address)), outID(out) {}
};

struct ExportGraph
{
    std::vector<Gate> gates;
    std::vector<Source> sources;
    std::vector<Register> registers;
    std::vector<Mux> muxes;

    u32 numNets = 0;   // highest net id used by the components above
    u32 runId = 0;     // copied into every result

    // The nets the waveforms show; sorted, unique, no 0
    std::vector<u32> recordedNets;
};

struct WaveChange {
    u64 tick = 0;
    u32 net = 0;
};

// Recorded nets start at 0: a net's value is the parity of its changes so far
struct WaveChanges {
    u32 runId = 0;
    u64 lastTick = 0;                  // the newest tick these changes cover
    bool hasTicks = false;             // false: no tick since the last report
    std::vector<WaveChange> changes;   // in tick order
};

struct SimResult
{
    u32 runId = 0;     // the canvas ignores results of older runs
    std::vector<u8> netValues;
    u64 sourceTick = 0;   // the tick the sources drove
    std::vector<bool> registerValues;
};

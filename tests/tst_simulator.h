#pragma once
#include <QObject>

class TestSimulator : public QObject {
    Q_OBJECT
private slots:
    void asynchronousResetDoesNotWaitForTheClock();
    void gateTruthTables_data();
    void gateTruthTables();
    void unconnectedInputReadsAsZero();
    void gateWithoutOutputWireIsHarmless();
    void changesTravelThroughAChainInOneTick();
    void oneOutputFeedsSeveralGates();
    void aLoopOfGatesDoesNotHang();
    void multiplexer_data();
    void multiplexer();
    void registers_data();
    void registers();
    void sourcesStepThroughTheirValuesAndRepeat();
    void aSourceDrivesEachOfItsPins();
    void aWideSourceDrivesPinsPastBit63();
    void emptyCircuitRuns();
    void firstResultComesAtOnce();
    void resultsCarryTheRunId();
    void pauseKeepsEverythingAndContinueCarriesOn();
    void unloadStopsTheSimulation();
    void speedCanChangeBeforeTheTimerExists();
};

#pragma once
#include <QObject>

class TestLifecycle : public QObject {
    Q_OBJECT
private slots:
    void cleanup();
    void oneButtonSaysStartOrPause();
    void pressingItManyTimesNeverGetsStuck();
    void startShowsValuesAtOnce();
    void valuesFlowWhileRunning();
    void theCircuitIsReadOnlyWhileRunning();
    void pauseFreezesAndStartContinues();
    void editingWhilePausedEndsTheRun();
    void aPropertyEditWhilePausedAlsoEndsTheRun();
    void resetEndsTheRunAndKeepsTheCircuit();
    void savingAndOpeningOnTheFilesTab();
    void ctrlZAndCtrlYUndoAndRedo();
    void ctrlCXAndVCopyCutAndPasteAtTheMouse();
    void aDamagedFileIsReportedAndTheCircuitKept();
    void theSearchBarListsMatchesAndJumpsToThem();
    void clearStopsAndEmpties();
    void clearInEveryState();
    void speedSlider();
    void speedChangeTakesEffectWhileRunning();
    void compileStopsTheRunAndReplacesTheCircuit();
    void compileDirListsChecksAndCompilesAFolder();
    void aFailedCompileKeepsTheCircuitAndShowsTheError();
    void startWhileCompilingRunsTheOldCircuitUntilTheNewOneArrives();
    void compilingTwiceGivesTheSameCircuit();
    void randomActionsAtFullSpeed();
    void closingWhileRunning();
    void closingWhilePaused();
};

#pragma once
#include <QObject>

class TestWaveform : public QObject {
    Q_OBJECT
private slots:
    void cleanup();
    void theSignalsAreTheCircuitsInputsAndOutputs();
    void theRecordedHistoryMatchesEveryTick();
    void onlyChangesAreRecorded();
    void pausingReportsUpToTheNewestTick();
    void historyValuesAndChanges();
    void droppingTheOldestKeepsTheRestRight();
    void formatValueInEveryRadix();
    void theCircuitsInputsAndOutputsAreShownAndChoicesKept();
    void theHistoryKeepsOneGigabyte();
    void aBusCanBeSplitIntoWords();
    void theRunExportsAsAVcd();
    void theViewMapsTicksToPixelsAndZooms();
    void clicksSetTheCursorsAndDragsPan();
    void theWheelMovesThroughTimeShiftScrollsCtrlZooms();
    void aHighLevelIsDrawnWhereTheSignalIsOne();
    void drawingAMillionTicksIsQuick();
    void theTabFollowsTheRuns();
    void theExportButtonSavesTheRun();
    void theTabsStartButtonIsTheSameAsTheCircuits();
    void resetClearsTheWaveformsAndKeepsTheSignals();
    void theTreeChecksShowAndHideSignals();
};

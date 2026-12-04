#pragma once
#include <QObject>

class TestTheme : public QObject {
    Q_OBJECT
private slots:
    void cleanup();
    void theStyleSheetNamesOnlyThemeColors_data();
    void theStyleSheetNamesOnlyThemeColors();
    void theSchemesHaveTheirOwnColors();
    void aSourceMovesFromGrayToTealWithItsOnes_data();
    void aSourceMovesFromGrayToTealWithItsOnes();
    void aSourceIsPaintedByHowManyPinsAreOne();
    void theInvertingBubbleIsRed();
    void aComponentBodyIsTintedWithItsOutline();
    void startsInTheSystemSetting();
    void followsTheSystemUntilTheButtonIsUsed();
    void theButtonSwitchesTheWholeWindow();
    void switchingKeepsTheCircuitAndTheSimulation();
    void theDotGridStaysCheapWhenZoomedOut();
    void dotsAreDrawnWhenZoomedIn();
};

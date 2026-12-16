#pragma once
#include <QObject>

class TestItemProps : public QObject {
    Q_OBJECT
private slots:
    void bitsNeeded_data();
    void bitsNeeded();
    void muxSelectLines_data();
    void muxSelectLines();
    void normalizedGate();
    void normalizedMuxAndDisplay();
    void normalizedSource();
    void counterWrapsAtTheBitWidth();
    void wideCountersCountThroughTheirWholeRange();
    void grayCodeChangesOnePinPerStep();
    void walkingOneMovesAcrossThePins();
    void randomIsRepeatableAndUsesEveryBit();
    void countersCarryAcrossWords();
    void grayCodeAndWalkingOnePastBit63();
    void wideRandomUsesEveryBit();
    void widePatternsAndConstants();
    void listRepeatsAndHoldsEachValue();
    void eachPinRepeatsItsOwnWaveform();
    void withoutRepeatTheLastStepStays();
    void constantAlwaysOutputsItsValue();
    void defaults();
    void titles();
    void kindsMatchTheVariantOrder();
};

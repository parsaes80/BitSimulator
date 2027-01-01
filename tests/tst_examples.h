#pragma once
#include <QObject>

class TestExamples : public QObject {
    Q_OBJECT
private slots:
    void theTabListsEveryExample();
    void openingGivesAnUntitledCircuit();
    void theCodeGoesIntoTheEditor();
    void fullAdderAdds();
    void counterCounts();
    void trafficLightTakesTurns();
    void sortingNetworkSorts();
    void riscvCountsFibonacci();
    void riscvSortsTheDigits();
    void riscvClockPassesMidnight();
    void theCodeCompiles_data();
    void theCodeCompiles();
};

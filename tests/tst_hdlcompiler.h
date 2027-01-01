#pragma once
#include <QObject>

class TestHdlCompiler : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void aSingleGate();
    void gateKinds_data();
    void gateKinds();
    void everyWireHasADriver();
    void componentsGetDifferentPositions();
    void inputsBecomeSourcesCoveringTheirWidth();
    void inputsWiderThan64BitsDriveEveryBit();
    void eachCompileStartsWithoutTheOldFiles();
    void aFolderOfFilesWithSubmodulesAndIncludes();
    void packagesAndImportsInAnyFileOrder();
    void aFolderCompileReportsErrors();
    void aSyntaxErrorIsReported();
    void theTopModuleCanHaveAnyName();
    void submodulesBecomeBlocks();
    void portsShowTheirNamesFromTheCode();
    void blocksAreSimulatedLikeTheirContents();
    void waveSignalsCoverEveryBlockPort();
    void blocksOpenOnTheSameCanvas();
    void aSavedDesignKeepsItsBlocks();
    void clearingACompiledDesignCanBeUndone();
    void blocksPasteOnlyIntoTheirOwnDesign();
    void resetInputsStayZero();
    void everyKindOfFlipFlop();
    void aFlipFlopWithAsyncSetAndResetIsReported();
    void twoParameterSetsBecomeTwoModules();
    void interfacesStructsAndPackageFunctions();
    void delaysAndDisplaysAreIgnored();
    void pathsKeepQuotesAndDollarSigns();
    void vhdlIsRecognized();
    void vhdlFromTheEditorBecomesBlocksAndRuns();
    void anEntityWithTwoSetsOfGenericsKeepsBothModules();
    void aTopEntityNamedWithBKeepsItsName();
    void aVerilogTopCanUseAVhdlEntity();
    void vhdlErrorsAreReported();
    void emptyTextFailsCleanly();
    void oneCompilerCanCompileAgainAndAgain();
};

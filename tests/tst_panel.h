#pragma once
#include <QObject>

class TestPanel : public QObject {
    Q_OBJECT
private slots:
    void cleanup();
    void nothingSelectedSaysSoAndOffersTheNextComponent();
    void toolbarButtonsChooseTheNextComponent_data();
    void toolbarButtonsChooseTheNextComponent();
    void settingsOfTheNextComponentAreUsedWhenPlacing();
    void registerToolKeepsItsSettings();
    void multiplexerToolShowsItsSelectLines();
    void selectingAComponentShowsIt();
    void gateEditing();
    void registerEditing();
    void opensOnTheCircuitTab();
    void nameFieldRenamesSourcesAndDisplays();
    void panelFloatsOverTheCanvas();
    void panelCanBeMovedAndMinimized();
    void compileButtonsAreOnTheirTabs();
    void listSourceEditing();
    void counterSettingsAndPreview();
    void eachModeShowsItsSettings();
    void repeatIsOfferedForListsAndWaveforms();
    void waveformPerPin();
    void sourcePinsWithWiresCannotBeRemoved();
    void displayAndMuxEditing();
    void aComponentWiderThanTheLimitsCanStillBeShown();
    void mouseSelectsAndDeselects();
    void draggingEmptyCanvasPansWithoutDeselecting();
    void severalItemsOrAWire();
    void deleteKeyRemovesTheSelection();
    void backspaceInThePanelEditsTextNotTheCircuit();
    void clearingTheCanvasWhileSomethingIsSelected();
};

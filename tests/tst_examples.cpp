// The Examples tab, and that every example does what its description says

#include "tst_examples.h"
#include "TestSupport.h"
#include "CircuitFile.h"
#include "simulator.h"
#include <QTreeWidget>
#include <functional>

using namespace Qt::StringLiterals;
using namespace TestSupport;

namespace {
QByteArray resource(const QString& name)
{
    QFile file(u":/examples/"_s + name);
    return file.open(QIODevice::ReadOnly | QIODevice::Text) ? file.readAll() : QByteArray();
}

QList<QTreeWidgetItem*> entries(const QTreeWidget* list)
{
    QList<QTreeWidgetItem*> found;
    for (int g = 0; g < list->topLevelItemCount(); g++) {
        for (int i = 0; i < list->topLevelItem(g)->childCount(); i++) found.append(list->topLevelItem(g)->child(i));
    }
    return found;
}

void pick(App& app, const QString& title)
{
    auto* list = child<QTreeWidget>(&app.window, "examplesList");
    for (QTreeWidgetItem* item : entries(list)) {
        if (item->text(0) == title) list->setCurrentItem(item);
    }
    QCOMPARE(child<QLabel>(&app.window, "exampleTitle")->text(), title);
}

// The top-level inputs and outputs at one tick, by name; `bit` is the lowest of up to 64 bits
using Value = std::function<u64(const QString& name, int bit, int width)>;

// Runs an example's circuit and shows `check` every tick; stops early once it returns false
void run(const QString& circuit, int ticks, const std::function<bool(int tick, const Value&)>& check)
{
    const auto data = circuitFromJson(resource(circuit));
    QVERIFY2(data, errorText(data).constData());
    CircuitScene scene;
    const auto loaded = scene.loadCircuit(*data);
    QVERIFY2(loaded, errorText(loaded).constData());

    ExportGraph graph;
    QObject::connect(&scene, &CircuitScene::startSimSIG, &scene, [&graph](const ExportGraph& g) { graph = g; });
    scene.startOrResumeSim();
    QHash<QString, std::vector<u32>> nets;
    for (const WaveSignal& signal : scene.waveSignals()) {
        if (signal.scope.isEmpty()) nets.insert(signal.name, signal.nets);
    }

    Simulator sim;
    QEventLoop loop;
    int tick = 0;
    bool done = false;
    QObject::connect(&sim, &Simulator::sendResult, &sim, [&](const SimResult& result) {
        if (done) return;
        const Value value = [&](const QString& name, int bit, int width) {
            const std::vector<u32>& bits = nets[name];
            if (size_t(bit + width) > bits.size()) qFatal("no %d bits in %s", bit + width, qPrintable(name));
            u64 number = 0;
            for (int i = width; i-- > 0;) number = (number << 1) | (result.netValues[bits[size_t(bit + i)]] & 1);
            return number;
        };
        done = !check(tick, value) || ++tick >= ticks;
        if (done) loop.quit();
    });
    sim.SimController();
    sim.setTimerPeriod(0);
    sim.receiveCircuit(graph);
    if (!done) {
        QTimer::singleShot(60000, &loop, &QEventLoop::quit);
        loop.exec();
    }
    sim.unloadCircuit();
    QVERIFY2(done, "the simulation took over a minute");
}
}

void TestExamples::theTabListsEveryExample()
{
    App app;
    auto* tabs = child<QTabWidget>(&app.window, "tabWidget");
    QStringList titles;
    for (int i = 0; i < tabs->count(); i++) titles.append(tabs->tabText(i));
    QCOMPARE(titles, (QStringList{u"Circuit"_s, u"Waveforms"_s, u"Compile file"_s, u"Compile Dir"_s, u"Examples"_s, u"Files"_s}));
    tabs->setCurrentWidget(child<QWidget>(&app.window, "examplesTab"));

    auto* list = child<QTreeWidget>(&app.window, "examplesList");
    QCOMPARE(entries(list).size(), 7);
    for (QTreeWidgetItem* item : entries(list)) {
        list->setCurrentItem(item);
        const QByteArray title = item->text(0).toUtf8();
        QVERIFY2(child<QLabel>(&app.window, "exampleDescription")->text().size() > 40, title);
        QVERIFY2(child<QLabel>(&app.window, "exampleSteps")->text().count(u"<li>"_s) >= 2, title);
        QVERIFY2(!child<QPlainTextEdit>(&app.window, "exampleCode")->toPlainText().isEmpty(), title);
        QVERIFY2(child<QPushButton>(&app.window, "openExampleButton")->isVisible(), title);
    }
    // The CPU is more than one file, so there is nothing to put in the editor
    pick(app, u"Sorting in C"_s);
    QVERIFY(!child<QPushButton>(&app.window, "exampleCodeButton")->isVisible());
    QVERIFY(child<QPlainTextEdit>(&app.window, "exampleCode")->toPlainText().contains(u"int main"_s));
    pick(app, u"Full adder"_s);
    QVERIFY(child<QPushButton>(&app.window, "exampleCodeButton")->isVisible());
}

void TestExamples::openingGivesAnUntitledCircuit()
{
    App app;
    auto* tabs = child<QTabWidget>(&app.window, "tabWidget");
    for (QTreeWidgetItem* item : entries(child<QTreeWidget>(&app.window, "examplesList"))) {
        pick(app, item->text(0));
        child<QPushButton>(&app.window, "openExampleButton")->click();
        QCOMPARE(tabs->currentWidget(), child<QWidget>(&app.window, "CircuitTab"));
        QVERIFY(!itemsOfType<DisplayItem>(app.scene).isEmpty());
        QVERIFY(app.window.currentFile().isEmpty());   // Save asks for a name
        QVERIFY(!app.window.isWindowModified());
        QVERIFY(app.scene->simState() == SimState::Stopped);
        // All of it is on screen, and not under the Properties panel
        const int panelLeft = child<QFrame>(&app.window, "propertiesFrame")->x();
        for (DisplayItem* display : itemsOfType<DisplayItem>(app.scene)) {
            const QRect onScreen = app.canvas->mapFromScene(display->sceneBoundingRect()).boundingRect();
            QVERIFY2(app.canvas->viewport()->rect().contains(onScreen) && onScreen.right() < panelLeft, qPrintable(display->name()));
        }
    }
    QCOMPARE(child<QSlider>(&app.window, "slider")->value(), 7300);   // the clock's: about one second per second

    // Changes to the open circuit are not lost without asking
    app.window.setAskToSave(true);
    SourceItem* source = itemsOfType<SourceItem>(app.scene).first();
    source->setPos(source->pos() + QPointF(40, 0));
    pick(app, u"Full adder"_s);
    whenDialogOpens([](QWidget* dialog) { pressButton(dialog, QMessageBox::Cancel); });
    child<QPushButton>(&app.window, "openExampleButton")->click();
    QVERIFY(app.scene->items().contains(source));
    app.window.setAskToSave(false);
}

void TestExamples::theCodeGoesIntoTheEditor()
{
    App app;
    auto* button = child<QPushButton>(&app.window, "exampleCodeButton");
    pick(app, u"4-bit counter"_s);
    button->click();   // an empty editor: no question
    QCOMPARE(app.editor->toPlainText(), QString::fromUtf8(resource(u"counter.v"_s)));
    QCOMPARE(child<QTabWidget>(&app.window, "tabWidget")->currentWidget(), child<QWidget>(&app.window, "hdlEditorTab"));

    // Going through the examples doesn't ask, but one changed character is the user's work
    bool asked = false;
    whenDialogOpens([&asked](QWidget* dialog) { asked = true; pressButton(dialog, QMessageBox::No); });
    pick(app, u"Traffic light"_s);
    button->click();
    QVERIFY(!asked);
    QCOMPARE(app.editor->toPlainText(), QString::fromUtf8(resource(u"traffic_light.v"_s)));
    const QString changed = app.editor->toPlainText().replace(u"time_left <= 2"_s, u"time_left <= 3"_s);
    app.editor->setPlainText(changed);
    button->click();
    QVERIFY(asked);
    QCOMPARE(app.editor->toPlainText(), changed);

    // The user's own code is only replaced after a yes, and the editor can undo it
    const QString own = u"module mine(input a, output y); assign y = a; endmodule"_s;
    app.editor->setPlainText(own);
    pick(app, u"Full adder"_s);
    whenDialogOpens([](QWidget* dialog) { pressButton(dialog, QMessageBox::No); });
    button->click();
    QCOMPARE(app.editor->toPlainText(), own);
    whenDialogOpens([](QWidget* dialog) { pressButton(dialog, QMessageBox::Yes); });
    button->click();
    QCOMPARE(app.editor->toPlainText(), QString::fromUtf8(resource(u"full_adder.v"_s)));
    app.editor->undo();
    QCOMPARE(app.editor->toPlainText(), own);
}

void TestExamples::fullAdderAdds()
{
    QSet<u64> seen;
    run(u"full_adder.bitsim"_s, 8, [&](int, const Value& value) {
        const u64 a = value(u"a"_s, 0, 1), b = value(u"b"_s, 0, 1), c = value(u"carry_in"_s, 0, 1);
        seen.insert(a | b << 1 | c << 2);
        return QTest::qCompare(value(u"sum"_s, 0, 1) + 2 * value(u"carry_out"_s, 0, 1), a + b + c, "sum", "a+b+c", __FILE__, __LINE__);
    });
    QCOMPARE(seen.size(), 8);   // every combination
}

void TestExamples::counterCounts()
{
    QList<u64> counts;
    run(u"counter.bitsim"_s, 40, [&](int, const Value& value) {
        const u64 count = value(u"count"_s, 0, 4);
        if (counts.isEmpty() || counts.last() != count) counts.append(count);
        return true;
    });
    QVERIFY(counts.size() > 17);
    for (qsizetype i = 1; i < counts.size(); i++) QCOMPARE(counts[i], (counts[i - 1] + 1) % 16);
}

void TestExamples::trafficLightTakesTurns()
{
    QString lights;   // one letter per clock
    run(u"traffic_light.bitsim"_s, 60, [&](int tick, const Value& value) {
        const u64 red = value(u"red"_s, 0, 1), yellow = value(u"yellow"_s, 0, 1), green = value(u"green"_s, 0, 1);
        if (tick % 2 == 1) lights += red ? u'R' : yellow ? u'Y' : u'G';
        return QTest::qCompare(red + yellow + green, u64(1), "lights on", "1", __FILE__, __LINE__);
    });
    QVERIFY2(lights.contains(u"YRRRRRGGGGYYRRRRRG"_s), qPrintable(lights));
}

void TestExamples::sortingNetworkSorts()
{
    QSet<u64> smallest;
    run(u"sort_network.bitsim"_s, 40, [&](int tick, const Value& value) {
        if (tick < 3) return true;
        for (int i = 1; i < 16; i++) {
            if (!QTest::qVerify(value(u"b"_s, 16 * (i - 1), 16) <= value(u"b"_s, 16 * i, 16), "b is in order", "", __FILE__, __LINE__)) return false;
        }
        smallest.insert(value(u"b"_s, 0, 16));
        return true;
    });
    QVERIFY(smallest.size() > 10);   // new numbers on every clock
}

void TestExamples::riscvCountsFibonacci()
{
    QList<u64> numbers;   // at every change of n, until it starts over
    u64 last = 0;
    bool startedOver = false;
    run(u"riscv_fibonacci.bitsim"_s, 6000, [&](int, const Value& value) {
        const u64 n = value(u"n"_s, 0, 6);
        if (n == last) return true;
        last = n;
        startedOver = n == 0;
        if (!startedOver) numbers.append(value(u"fibonacci"_s, 0, 32));
        return !startedOver;
    });
    QVERIFY(startedOver);
    QCOMPARE(numbers.size(), 47);
    QCOMPARE(numbers.mid(0, 8), (QList<u64>{1, 1, 2, 3, 5, 8, 13, 21}));
    for (qsizetype i = 2; i < numbers.size(); i++) QCOMPARE(numbers[i], numbers[i - 1] + numbers[i - 2]);
    QCOMPARE(numbers.last(), u64(2971215073));
}

void TestExamples::riscvSortsTheDigits()
{
    u64 swaps = 0;
    QString last;
    run(u"riscv_sort.bitsim"_s, 6300, [&](int, const Value& value) {
        last.clear();
        for (int i = 1; i <= 8; i++) last += QString::number(value(u"digit%1"_s.arg(i), 0, 4));
        swaps = value(u"swaps"_s, 0, 4);
        return true;
    });
    QCOMPARE(last, u"12345678"_s);
    QCOMPARE(swaps, u64(14));
}

void TestExamples::riscvClockPassesMidnight()
{
    QStringList times;
    u64 days = 0;
    run(u"riscv_clock.bitsim"_s, 2200, [&](int, const Value& value) {
        QString time;
        for (const QString& digit : {u"hours_tens"_s, u"hours"_s, u"minutes_tens"_s, u"minutes"_s, u"seconds_tens"_s, u"seconds"_s})
            time += QString::number(value(digit, 0, 4));
        if (times.isEmpty() || times.last() != time) times.append(time);
        days = value(u"days"_s, 0, 4);
        return true;
    });
    QCOMPARE(times.mid(0, 4), (QStringList{u"000000"_s, u"235950"_s, u"235951"_s, u"235952"_s}));
    QVERIFY2(times.mid(10, 3) == (QStringList{u"235959"_s, u"000000"_s, u"000001"_s}), qPrintable(times.join(u' ')));
    QCOMPARE(days, u64(1));
}

void TestExamples::theCodeCompiles_data()
{
    QTest::addColumn<QString>("code");
    QTest::addColumn<QString>("circuit");
    QTest::newRow("full adder") << u"full_adder.v"_s << u"full_adder.bitsim"_s;
    QTest::newRow("counter") << u"counter.v"_s << u"counter.bitsim"_s;
    QTest::newRow("traffic light") << u"traffic_light.v"_s << u"traffic_light.bitsim"_s;
    QTest::newRow("sorting network") << u"sort_network.sv"_s << u"sort_network.bitsim"_s;
}

void TestExamples::theCodeCompiles()
{
    if (!hdlToolsAvailable()) QSKIP(MissingHdlTools);
    QFETCH(QString, code);
    QFETCH(QString, circuit);
    HDLCompiler compiler;
    NetDesign design;
    QStringList errors;
    QObject::connect(&compiler, &HDLCompiler::sendDesign, &compiler, [&](const NetDesign& d) { design = d; });
    QObject::connect(&compiler, &HDLCompiler::error, &compiler, [&](const QString& message) { errors.append(message); });
    compiler.receiveCode(QString::fromUtf8(resource(code)));   // as from the editor
    QVERIFY2(errors.isEmpty(), qPrintable(errors.join(u'\n')));

    // The ready-made circuit is this code's: run make_examples.sh after changing it
    const auto saved = circuitFromJson(resource(circuit));
    QVERIFY2(saved, errorText(saved).constData());
    QCOMPARE(saved->design.top, design.top);
    QCOMPARE(QSet<QString>(saved->design.modules.keyBegin(), saved->design.modules.keyEnd()),
             QSet<QString>(design.modules.keyBegin(), design.modules.keyEnd()));
    for (const NetModule& module : design.modules) QCOMPARE(saved->design.module(module.name)->nodes.size(), module.nodes.size());
}

QTEST_MAIN(TestExamples)

// Compiling HDL and showing it on the canvas; skipped without yosys and dot

#include "tst_hdlcompiler.h"
#include "TestSupport.h"
#include "hdlcompiler.h"
#include "simulator.h"
#include <QFileInfo>
#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace Qt::StringLiterals;

using namespace TestSupport;

namespace {

struct CompileRun {
    bool finished = false;
    bool ok = false;
    int graphs = 0;
    NetDesign design;
    QStringList errors;

    // The nodes of a module; the top module by default
    QList<NetNode> nodes(const QString& module = {}) const
    {
        const NetModule* found = design.module(module.isEmpty() ? design.top : module);
        return found ? found->nodes : QList<NetNode>{};
    }
    // How many nodes of a module hold `type`, e.g. count(GateType::XOR) or count(ModuleRef{"adder"})
    template <typename T> int count(T type, const QString& module = {}) const
    {
        return countIf([type](const NetNode& n) { const T* t = std::get_if<T>(&n.type); return t && *t == type; }, module);
    }
    template <typename T> int countKind(const QString& module = {}) const
    {
        return countIf([](const NetNode& n) { return std::holds_alternative<T>(n.type); }, module);
    }
    int gates(const QString& module = {}) const { return countKind<GateType>(module); }
    int muxes(const QString& module = {}) const { return countKind<MuxType>(module); }

private:
    template <typename Pred> int countIf(Pred pred, const QString& module) const
    {
        return static_cast<int>(std::ranges::count_if(nodes(module), pred));
    }
};

CompileRun compile(HDLCompiler& compiler, const QString& verilog)
{
    CompileRun run;
    const auto c1 = QObject::connect(&compiler, &HDLCompiler::sendDesign, &compiler, [&run](const NetDesign& design) { run.design = design; run.graphs++; });
    const auto c2 = QObject::connect(&compiler, &HDLCompiler::error, &compiler, [&run](const QString& message) { run.errors << message; });
    const auto c3 = QObject::connect(&compiler, &HDLCompiler::finished, &compiler, [&run](bool ok) { run.finished = true; run.ok = ok; });
    compiler.receiveCode(verilog);          // runs yosys and dot and returns when they are done
    QObject::disconnect(c1); QObject::disconnect(c2); QObject::disconnect(c3);
    return run;
}

CompileRun compile(const QString& verilog)
{
    HDLCompiler compiler;
    return compile(compiler, verilog);
}

// The Compile Dir path: files on disk instead of the editor's text
CompileRun compileFiles(const QStringList& files, const QStringList& includeDirs = {})
{
    HDLCompiler compiler;
    CompileRun run;
    QObject::connect(&compiler, &HDLCompiler::sendDesign, &compiler, [&run](const NetDesign& design) { run.design = design; run.graphs++; });
    QObject::connect(&compiler, &HDLCompiler::error, &compiler, [&run](const QString& message) { run.errors << message; });
    QObject::connect(&compiler, &HDLCompiler::finished, &compiler, [&run](bool ok) { run.finished = true; run.ok = ok; });
    compiler.receiveFiles(files, includeDirs);
    return run;
}

void writeFile(const QString& path, const QString& text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write(text.toUtf8());
}

// Runs a netlist in this thread and returns the first `ticks` results (as tst_simulator does)
QList<SimResult> simulate(const ExportGraph& graph, int ticks)
{
    Simulator sim;
    QList<SimResult> results;
    QEventLoop loop;
    QObject::connect(&sim, &Simulator::sendResult, &sim, [&](SimResult result) {
        results.append(std::move(result));
        if (results.size() >= ticks) loop.quit();
    });
    sim.SimController();
    sim.setTimerPeriod(0);
    sim.receiveCircuit(graph);
    if (results.size() < ticks) {
        QTimer::singleShot(20000, &loop, &QEventLoop::quit);
        loop.exec();
    }
    sim.unloadCircuit();
    if (results.size() > ticks) results.resize(ticks);
    return results;
}

// top uses add2 (half adders, an OR, a pass-through) and dff2 (two flip-flops), plus a constant 1
const QString hierarchicalVerilog = u"module ha(input wire a, input wire b, output wire s, output wire c);\n"
    "  assign s = a ^ b;\n  assign c = a & b;\nendmodule\n"
    "module add2(input wire [1:0] x, input wire [1:0] y, output wire [2:0] z, output wire [1:0] xcopy);\n"
    "  wire c0, s1, c1a, c1b;\n"
    "  ha h0(.a(x[0]), .b(y[0]), .s(z[0]), .c(c0));\n"
    "  ha h1(.a(x[1]), .b(y[1]), .s(s1), .c(c1a));\n"
    "  ha h2(.a(s1), .b(c0), .s(z[1]), .c(c1b));\n"
    "  assign z[2] = c1a | c1b;\n  assign xcopy = x;\nendmodule\n"
    "module dff2(input wire clk, input wire [1:0] d, output reg [1:0] q);\n"
    "  always @(posedge clk) q <= d;\nendmodule\n"
    "module top(input wire clk, input wire [1:0] a, input wire [1:0] b,\n"
    "           output wire [2:0] sum, output wire [1:0] acopy, output wire [1:0] regq, output wire one);\n"
    "  add2 u(.x(a), .y(b), .z(sum), .xcopy(acopy));\n"
    "  dff2 r(.clk(clk), .d(sum[1:0]), .q(regq));\n"
    "  assign one = 1'b1;\nendmodule\n"_s;

template <typename T>
T* findItem(const QGraphicsScene* scene, auto&& pred)
{
    for (T* item : TestSupport::itemsOfType<T>(scene)) {
        if (pred(item)) return item;
    }
    return nullptr;
}

BlockItem* blockNamed(const QGraphicsScene* scene, const QString& instance)
{
    return findItem<BlockItem>(scene, [&](BlockItem* b) { return b->blockProps().instance == instance; });
}

// The component that drives a pin, through the wire on it
QGraphicsObject* driverOf(PortItem* pin)
{
    return pin->getConnections().isEmpty() ? nullptr : pin->getConnections().first()->getStartPort()->getParent();
}

// The value on a terminal's pins, lowest bit first
int terminalValue(const QGraphicsScene* scene, const QString& name)
{
    const TerminalItem* terminal = findItem<TerminalItem>(scene, [&](TerminalItem* t) { return t->name() == name; });
    if (!terminal) return -1;
    int value = 0;
    for (int i = 0; i < terminal->pins().size(); i++) value |= int(terminal->pins()[i]->getValue()) << i;
    return value;
}

// A build without ghdl skips these rather than fail
bool ghdlAvailable()
{
    return QFile::exists(ToolPaths::bundled().ghdl);
}
constexpr const char* MissingGhdl = "ghdl is not bundled for this system yet";

// An entity with a half adder below it, and a 2-bit adder of its own
const QString vhdlCalculator = u"library ieee;\nuse ieee.std_logic_1164.all;\n"
    "entity half_adder is\n  port (a, b : in std_logic; s, c : out std_logic);\nend entity;\n"
    "architecture rtl of half_adder is\nbegin\n  s <= a xor b;\n  c <= a and b;\nend architecture;\n\n"
    "library ieee;\nuse ieee.std_logic_1164.all;\nuse ieee.numeric_std.all;\n"
    "entity Calc is\n"
    "  port (a, b : in std_logic_vector(1 downto 0); sum : out std_logic_vector(2 downto 0); hs, hc : out std_logic);\n"
    "end entity;\n"
    "architecture rtl of Calc is\nbegin\n"
    "  u_ha : entity work.half_adder port map (a => a(0), b => b(0), s => hs, c => hc);\n"
    "  sum <= std_logic_vector(resize(unsigned(a), 3) + resize(unsigned(b), 3));\n"
    "end architecture;\n"_s;

} // namespace

void TestHdlCompiler::initTestCase() { if (!hdlToolsAvailable()) QSKIP(MissingHdlTools); }

void TestHdlCompiler::aSingleGate()
{
    const CompileRun run = compile(u"module top(input wire a, input wire b, output wire y);\nassign y = a & b;\nendmodule\n"_s);
    QVERIFY(run.finished && run.ok);
    QCOMPARE(run.graphs, 1);
    QVERIFY2(run.errors.isEmpty(), qPrintable(run.errors.join('\n')));

    QCOMPARE(run.count(GateType::AND), 1);
    QCOMPARE(run.gates(), 1);
    QCOMPARE(run.count(IOType::IN), 2);
    QCOMPARE(run.count(IOType::OUT), 1);
    QCOMPARE(run.nodes().size(), 4);
}

void TestHdlCompiler::gateKinds_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<int>("type");
    QTest::newRow("or") << "a | b" << static_cast<int>(GateType::OR);
    QTest::newRow("xor") << "a ^ b" << static_cast<int>(GateType::XOR);
    QTest::newRow("nand") << "~(a & b)" << static_cast<int>(GateType::NAND);
    QTest::newRow("nor") << "~(a | b)" << static_cast<int>(GateType::NOR);
    QTest::newRow("xnor") << "~(a ^ b)" << static_cast<int>(GateType::XNOR);
    QTest::newRow("not") << "~a" << static_cast<int>(GateType::NOT);
}
void TestHdlCompiler::gateKinds()
{
    QFETCH(QString, expression);
    QFETCH(int, type);
    const CompileRun run = compile(u"module top(input wire a, input wire b, output wire y);\nassign y = %1;\nendmodule\n"_s.arg(expression));
    QVERIFY(run.ok);
    QCOMPARE(run.gates(), 1);
    QCOMPARE(run.count(static_cast<GateType>(type)), 1);
}

void TestHdlCompiler::everyWireHasADriver()
{
    const CompileRun run = compile(u"module top(input wire clk, input wire [1:0] a, input wire [1:0] b, input wire s, output reg [1:0] r);\n"
        "always @(posedge clk) r <= s ? (a & b) : (a ^ b);\nendmodule\n"_s);
    QVERIFY(run.ok);
    QCOMPARE(run.countKind<FlipFlop>(), 2);                              // one flip-flop per output bit
    QCOMPARE(run.muxes(), 2);
    QCOMPARE(run.count(IOType::IN), 4);                              // clk, a, b, s
    QCOMPARE(run.count(IOType::OUT), 1);

    // Collect which bits are driven and which are read; nothing may be read without being driven
    QSet<int> driven, read;
    for (const NetNode& node : run.nodes()) {
        for (const NetPort& port : node.ports) {
            for (const int bit : port.bits) {
                if (bit != 0) (port.type == PortType::OUT ? driven : read).insert(bit);
            }
        }
    }
    QVERIFY(!read.isEmpty());
    QVERIFY2((read - driven).isEmpty(), "a component input is connected to a bit that nothing drives");
}

void TestHdlCompiler::componentsGetDifferentPositions()
{
    const CompileRun run = compile(u"module top(input wire a, input wire b, input wire c, output wire y);\nassign y = (a & b) | c;\nendmodule\n"_s);
    QVERIFY(run.ok);
    QSet<QPair<int, int>> positions;
    for (const NetNode& node : run.nodes()) positions.insert({qRound(node.position.x()), qRound(node.position.y())});
    QCOMPARE(positions.size(), run.nodes().size());                    // the layout step placed each one somewhere else
}

void TestHdlCompiler::inputsBecomeSourcesCoveringTheirWidth()
{
    // 1-bit inputs toggle; wider ones count, 2 ticks per value (whatever the width)
    const CompileRun run = compile(u"module top(input wire clk, input wire [14:0] a, input wire [31:0] b, output wire [31:0] y);\n"
        "assign y = b ^ {17'b0, a} ^ {31'b0, clk};\nendmodule\n"_s);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));

    CircuitScene scene;
    scene.receiveDesign(run.design);
    QMap<int, SourceProps> byWidth;
    for (SourceItem* source : TestSupport::itemsOfType<SourceItem>(&scene)) byWidth[source->sourceProps().bits] = source->sourceProps();
    QCOMPARE(byWidth.keys(), (QList<int>{1, 15, 32}));

    QCOMPARE(byWidth[1].mode, SourceMode::Waveforms);
    QCOMPARE(byWidth[1].valueAt(0), u64(0));
    QCOMPARE(byWidth[1].valueAt(1), u64(1));
    for (const int width : {15, 32}) {
        const SourceProps& counter = byWidth[width];
        QCOMPARE(counter.mode, SourceMode::Counter);
        QCOMPARE(counter.ticksPerStep, 2);
        const u64 largest = (u64(1) << width) - 1;
        QCOMPARE(counter.valueAt(3), u64(1));
        QCOMPARE(counter.valueAt(2 * largest), largest);          // reaches the top of its range
        QCOMPARE(counter.valueAt(2 * (largest + 1)), u64(0));     // then wraps
    }
}

void TestHdlCompiler::inputsWiderThan64BitsDriveEveryBit()
{
    // An unpacked array arrives as one 128-bit port; its Source used to stop at 64 pins and leave the rest undriven
    const CompileRun run = compile(u"module top(input logic [7:0] a [16], output logic [7:0] y [16]);\n"
        "always_comb for (int i = 0; i < 16; i++) y[i] = ~a[i];\nendmodule\n"_s);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));

    CircuitScene scene;
    scene.receiveDesign(run.design);
    const QList<SourceItem*> sources = TestSupport::itemsOfType<SourceItem>(&scene);
    QCOMPARE(sources.size(), 1);
    QCOMPARE(sources[0]->sourceProps().bits, 128);
    const QList<PortItem*> pins = sources[0]->getOutputPorts();
    QCOMPARE(pins.size(), 128);
    for (qsizetype i = 0; i < pins.size(); i++) QVERIFY2(!pins[i]->getConnections().isEmpty(), qPrintable(u"pin %1"_s.arg(i)));
}

void TestHdlCompiler::eachCompileStartsWithoutTheOldFiles()
{
    const QDir folder(u"Compilation Files"_s);
    const QStringList made{u"code.v"_s, u"code.vhd"_s, u"vhdl.v"_s, u"sources.f"_s, u"compile.ys"_s, u"code_netlist.json"_s, u"module_*.dot"_s, u"module_*.plain"_s};
    writeFile(folder.filePath(u"notes.txt"_s), u"mine"_s);   // not the compiler's

    QVERIFY(compile(hierarchicalVerilog).ok);
    QCOMPARE(folder.entryList({u"module_*.dot"_s}).size(), 4);   // top, add2, ha, dff2
    QCOMPARE(folder.entryList({u"module_*.plain"_s}).size(), 4);
    QVERIFY(QDir::current().entryList(made, QDir::Files).isEmpty());   // nothing next to the app

    QVERIFY(compile(u"module top(input wire a, output wire y);\nassign y = ~a;\nendmodule\n"_s).ok);
    QCOMPARE(folder.entryList(made, QDir::Files, QDir::Name),
             (QStringList{u"code.v"_s, u"code_netlist.json"_s, u"compile.ys"_s, u"module_0.dot"_s, u"module_0.plain"_s, u"sources.f"_s}));

    // A failed compile leaves no netlist or layout of the one before
    QVERIFY(!compile(u"module top(\n"_s).ok);
    QVERIFY(folder.entryList({u"code_netlist.json"_s, u"module_*"_s}).isEmpty());

    // An input in the folder itself is not deleted
    writeFile(folder.filePath(u"code.v"_s), u"module kept(input wire a, output wire y);\nassign y = a;\nendmodule\n"_s);
    const CompileRun kept = compileFiles({folder.absoluteFilePath(u"code.v"_s)});
    QVERIFY2(kept.ok, qPrintable(kept.errors.join(u'\n')));
    QCOMPARE(kept.design.top, u"kept"_s);

    QVERIFY(folder.exists(u"notes.txt"_s));
    QFile::remove(folder.filePath(u"notes.txt"_s));
}

void TestHdlCompiler::aFolderOfFilesWithSubmodulesAndIncludes()
{
    // cpu.sv uses an adder from another folder sized by a header in a third; names have spaces
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    writeFile(root + "/shared headers/widths.vh", "`define W 4\n");
    writeFile(root + "/rtl parts/adder.v",
              "`include \"widths.vh\"\nmodule adder(input wire [`W-1:0] a, b, output wire [`W-1:0] s);\n"
              "  assign s = a ^ b;\nendmodule\n");
    writeFile(root + "/cpu.sv",
              "module cpu(input logic clk, input logic [3:0] x, y, output logic [3:0] r);\n"
              "  logic [3:0] s;\n  adder u0(.a(x), .b(y), .s(s));\n  always_ff @(posedge clk) r <= s;\nendmodule\n");

    const CompileRun run = compileFiles({root + "/rtl parts/adder.v", root + "/cpu.sv"}, {root + "/shared headers"});
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.graphs, 1);
    QCOMPARE(run.design.top, u"cpu"_s);
    QCOMPARE(run.count(ModuleRef{u"adder"_s}), 1);      // the adder is a block in cpu
    QCOMPARE(run.count(GateType::XOR, u"adder"_s), 4);     // with its gates inside
    QCOMPARE(run.gates(), 0);
    QCOMPARE(run.countKind<FlipFlop>(), 4);
    QCOMPARE(run.count(IOType::IN), 3);                              // clk, x, y
    QCOMPARE(run.count(IOType::OUT), 1);                             // r
}

void TestHdlCompiler::packagesAndImportsInAnyFileOrder()
{
    // A package enum imported with "import pkg::*" as a port type; yosys's old read_verilog could not
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    writeFile(root + "/alu_pkg.sv",
              "package alu_pkg;\n  typedef enum logic [1:0] {OP_AND = 2'd0, OP_OR = 2'd1, OP_XOR = 2'd2} op_t;\nendpackage\n");
    writeFile(root + "/ALU.sv",
              "import alu_pkg::*;\n"
              "module ALU(input logic a, b, input op_t op, output logic y);\n"
              "  always_comb case (op)\n    OP_AND: y = a & b;\n    OP_OR: y = a | b;\n    default: y = a ^ b;\n  endcase\n"
              "endmodule\n");

    // The module that uses the package first, the package last: alphabetical, like the file list
    const CompileRun run = compileFiles({root + "/ALU.sv", root + "/alu_pkg.sv"});
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.graphs, 1);
    QCOMPARE(run.count(IOType::IN), 3);                              // a, b and the 2-bit op
    QCOMPARE(run.count(IOType::OUT), 1);
    QVERIFY(run.gates() + run.muxes() > 0);
}

void TestHdlCompiler::aFolderCompileReportsErrors()
{
    QTemporaryDir dir;
    writeFile(dir.path() + "/broken.v", "module broken(input wire a, output wire y);\n assign y = ;\nendmodule\n");
    const CompileRun broken = compileFiles({dir.path() + "/broken.v"});
    QVERIFY(broken.finished && !broken.ok);
    const QString message = broken.errors.join(u' ');
    // The path as chosen, in the system's form (backslashes on Windows), and the line
    QVERIFY2(message.contains(QDir::toNativeSeparators(dir.path() + u"/broken.v"_s) + u":2"_s), qPrintable(message));
    QVERIFY2(message.contains(u"ERROR: expected"_s) && !message.contains(u"full log"_s), qPrintable(message));

    const CompileRun nothing = compileFiles({});
    QVERIFY(nothing.finished && !nothing.ok);
    QVERIFY(nothing.errors.join(u' ').contains(u"No Verilog or VHDL files"_s));
}

void TestHdlCompiler::aSyntaxErrorIsReported()
{
    const CompileRun run = compile(u"module top(input wire a, output wire y);\nassign y = a &&& ;\nendmodule\n"_s);
    QVERIFY(run.finished);
    QVERIFY(!run.ok);
    QCOMPARE(run.graphs, 0);                                         // no half-built circuit is sent
    QCOMPARE(run.errors.size(), 1);
    QVERIFY2(run.errors.first().contains(u"code.v:2"_s) && run.errors.first().contains(u"ERROR: expected"_s),
             qPrintable(run.errors.first()));                        // slang names the line
    QVERIFY2(run.errors.first().contains(u"code.v:2"_s), qPrintable(run.errors.first()));     // with the line number
}

void TestHdlCompiler::theTopModuleCanHaveAnyName()
{
    // The top is the module no other module uses, whatever it is called
    const CompileRun single = compile(u"module adder(input wire a, input wire b, output wire y);\nassign y = a ^ b;\nendmodule\n"_s);
    QVERIFY2(single.ok, qPrintable(single.errors.join(u'\n')));
    QCOMPARE(single.count(GateType::XOR), 1);

    // A submodule written above it doesn't make it stop being the top
    const CompileRun nested = compile(u"module inv(input wire a, output wire y);\nassign y = ~a;\nendmodule\n"
        "module pair(input wire p, q, output wire r, s);\ninv i0(.a(p), .y(r));\ninv i1(.a(q), .y(s));\nendmodule\n"_s);
    QVERIFY2(nested.ok, qPrintable(nested.errors.join(u'\n')));
    QCOMPARE(nested.graphs, 1);
    QCOMPARE(nested.design.top, u"pair"_s);
    QCOMPARE(nested.count(ModuleRef{u"inv"_s}), 2);     // i0 and i1
    QCOMPARE(nested.count(GateType::NOT, u"inv"_s), 1);
    QCOMPARE(nested.count(IOType::IN), 2);                           // p and q: the ports of pair, not of inv
    QCOMPARE(nested.count(IOType::OUT), 2);
}

void TestHdlCompiler::submodulesBecomeBlocks()
{
    const CompileRun run = compile(hierarchicalVerilog);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.design.top, u"top"_s);
    QCOMPARE(run.design.modules.size(), 4);
    QCOMPARE(run.count(ModuleRef{u"add2"_s}), 1);
    QCOMPARE(run.count(ModuleRef{u"dff2"_s}), 1);
    QCOMPARE(run.count(ModuleRef{u"ha"_s}, u"add2"_s), 3);
    QCOMPARE(run.countKind<FlipFlop>(u"dff2"_s), 2);

    CircuitScene scene;
    scene.receiveDesign(run.design);
    QCOMPARE(itemsOfType<BlockItem>(&scene).size(), 2);              // u and r
    BlockItem* u = blockNamed(&scene, u"u"_s);
    QVERIFY(u);
    QCOMPARE(u->blockProps().module, u"add2"_s);
    QCOMPARE(u->getInputPorts().size(), 4);                          // x[2], y[2]
    QCOMPARE(u->getOutputPorts().size(), 5);                         // xcopy[2], z[3]
    QVERIFY(u->flags() & QGraphicsItem::ItemIsMovable);              // the top level can be edited
    QVERIFY(!u->setProps(BlockProps{}));                             // but a block has nothing to change
    QCOMPARE(itemsOfType<TerminalItem>(&scene).size(), 0);           // the top's ports are sources and displays

    // The inside of a block: port terminals instead of sources and displays, nothing editable
    CircuitScene inside;
    inside.setReadOnly(true);
    inside.buildModule(run.design, u"add2"_s, false);
    QCOMPARE(itemsOfType<TerminalItem>(&inside).size(), 4);          // x, y, z, xcopy
    QCOMPARE(itemsOfType<BlockItem>(&inside).size(), 3);             // h0, h1, h2
    QCOMPARE(itemsOfType<SourceItem>(&inside).size(), 0);
    for (ComponentItem* item : itemsOfType<ComponentItem>(&inside)) QVERIFY(!(item->flags() & QGraphicsItem::ItemIsMovable));
    for (WireItem* wire : itemsOfType<WireItem>(&inside)) QVERIFY(wire->isConnected());
    QCOMPARE(inside.addComponent(GateProps{}, QPointF(80000, 50000)), nullptr);
    const int before = inside.items().size();
    for (QGraphicsItem* item : inside.items()) item->setSelected(true);
    inside.deleteSelection();
    QCOMPARE(inside.items().size(), before);
}

void TestHdlCompiler::portsShowTheirNamesFromTheCode()
{
    const CompileRun run = compile(hierarchicalVerilog);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    CircuitScene scene;
    scene.receiveDesign(run.design);

    // Inputs are sources and outputs displays, named as in the code; the constant 1 has no name
    QStringList sources, displays;
    for (SourceItem* source : itemsOfType<SourceItem>(&scene)) sources << source->name();
    for (DisplayItem* display : itemsOfType<DisplayItem>(&scene)) displays << display->name();
    sources.sort();
    displays.sort();
    QCOMPARE(sources, (QStringList{QString(), u"a"_s, u"b"_s, u"clk"_s}));
    QCOMPARE(displays, (QStringList{u"acopy"_s, u"one"_s, u"regq"_s, u"sum"_s}));

    // Each one is wide enough for its name; one placed by hand has no name and keeps its size
    QFont font;
    font.setPointSizeF(8);
    font.setBold(true);
    for (ComponentItem* item : itemsOfType<ComponentItem>(&scene)) {
        QString name;
        if (auto* source = dynamic_cast<SourceItem*>(item)) name = source->name();
        else if (auto* display = dynamic_cast<DisplayItem*>(item)) name = display->name();
        if (!name.isEmpty()) QVERIFY2(item->boundingRect().width() > QFontMetricsF(font).horizontalAdvance(name), qPrintable(name));
    }
    CircuitScene drawn;
    // Placed by hand, they get an automatic name, and are made wide enough for it too
    auto* manual = dynamic_cast<SourceItem*>(drawn.addComponent(SourceProps::counter(2), QPointF(80000, 50000)));
    QVERIFY(manual);
    QCOMPARE(manual->name(), u"Source 1"_s);
    QVERIFY(manual->boundingRect().width() > QFontMetricsF(font).horizontalAdvance(manual->name()));
    auto* display = dynamic_cast<DisplayItem*>(drawn.addComponent(DisplayProps{2, 0}, QPointF(80200, 50000)));
    QVERIFY(display);
    QCOMPARE(display->name(), u"Display 1"_s);

    // Every component is exactly the size dot was told (componentSize), named or not
    const auto sizeOf = [](ComponentItem* item) { return item->shape().boundingRect().adjusted(2, 2, -2, -2).size(); };
    QList<ComponentItem*> all = itemsOfType<ComponentItem>(&scene) + itemsOfType<ComponentItem>(&drawn);
    for (const ItemProps& props : {ItemProps(GateProps{GateType::NOT, 1}), ItemProps(GateProps{GateType::AND, 5}), ItemProps(RegisterProps{}),
                                   ItemProps(MuxProps{MuxType::MUX, 4}), ItemProps(DisplayProps{3, 1})}) {
        all << drawn.addComponent(props, QPointF(81000, 50000 + 200 * all.size()));
    }
    for (ComponentItem* item : all) {
        QString name;
        if (auto* source = dynamic_cast<SourceItem*>(item)) name = source->name();
        else if (auto* display = dynamic_cast<DisplayItem*>(item)) name = display->name();
        QCOMPARE(sizeOf(item), componentSize(item->props(), name));
    }

    // dot is told the sizes, so the wider components do not run into each other
    const QList<ComponentItem*> components = itemsOfType<ComponentItem>(&scene);
    for (qsizetype i = 0; i < components.size(); i++) {
        for (qsizetype j = i + 1; j < components.size(); j++) {
            QVERIFY2(!components[i]->sceneBoundingRect().intersects(components[j]->sceneBoundingRect()),
                     qPrintable(itemTitle(components[i]->props()) + u" and " + itemTitle(components[j]->props())));
        }
    }

    // Inside a block, the port tags fit their names too
    CircuitScene inside;
    inside.buildModule(run.design, u"add2"_s, false);
    QFont tagFont;
    tagFont.setPointSizeF(8);
    for (TerminalItem* terminal : itemsOfType<TerminalItem>(&inside)) {
        const QString label = terminal->pins().size() > 1 ? u"%1[%2]"_s.arg(terminal->name()).arg(terminal->pins().size()) : terminal->name();
        QVERIFY(terminal->boundingRect().width() > QFontMetricsF(tagFont).horizontalAdvance(label) + 10);
        QCOMPARE(terminal->boundingRect().adjusted(2, 2, -2, -2).size(), terminalSize(terminal->name(), int(terminal->pins().size())));
    }
}

void TestHdlCompiler::blocksAreSimulatedLikeTheirContents()
{
    const CompileRun run = compile(hierarchicalVerilog);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    CircuitScene scene;
    scene.receiveDesign(run.design);
    BlockItem* u = blockNamed(&scene, u"u"_s);
    BlockItem* r = blockNamed(&scene, u"r"_s);
    QVERIFY(u && r);

    // Feed every combination: a counts every tick, b every 4 ticks
    auto* a = dynamic_cast<SourceItem*>(driverOf(u->getInputPorts()[0]));
    auto* b = dynamic_cast<SourceItem*>(driverOf(u->getInputPorts()[2]));
    QVERIFY(a && b && a != b);
    QVERIFY(scene.editComponent(a, SourceProps::counter(2, 1)));
    QVERIFY(scene.editComponent(b, SourceProps::counter(2, 4)));

    const auto displayFrom = [&](BlockItem* block, int width) {
        return findItem<DisplayItem>(&scene, [&](DisplayItem* d) {
            return d->getInputPorts().size() == width && driverOf(d->getInputPorts()[0]) == block;
        });
    };
    DisplayItem* sum = displayFrom(u, 3);
    DisplayItem* acopy = displayFrom(u, 2);
    DisplayItem* regq = displayFrom(r, 2);
    DisplayItem* one = findItem<DisplayItem>(&scene, [](DisplayItem* d) { return d->getInputPorts().size() == 1; });
    QVERIFY(sum && acopy && regq && one);

    ExportGraph graph;
    connect(&scene, &CircuitScene::startSimSIG, this, [&graph](const ExportGraph& g) { graph = g; });
    scene.startOrResumeSim();
    QCOMPARE(graph.registers.size(), std::size_t(2));                // dff2's flip-flops, inside block r
    QCOMPARE(graph.gates.size(), std::size_t(7));                    // 3 half adders and the OR, inside block u

    // The view of the inside of u and of one of its half adders, following the run
    CircuitScene insideU, insideH0;
    insideU.buildModule(run.design, u"add2"_s, false);
    insideH0.buildModule(run.design, u"ha"_s, false);

    // dff2 takes sum[1:0] on the clock's rising edge, and shows it in that same tick
    auto* clk = findItem<SourceItem>(&scene, [](SourceItem* s) { return s->name() == u"clk"_s; });
    QVERIFY(clk);
    bool previousClock = false;
    int held = 0;
    const QList<SimResult> results = simulate(graph, 64);
    QCOMPARE(results.size(), 64);
    for (SimResult result : results) {
        result.runId = graph.runId;
        scene.receiveResult(result);
        const int tick = int(result.sourceTick);
        const int expected = int(a->value() + b->value());
        QVERIFY2(sum->getValue() == expected, qPrintable(u"tick %1: %2 + %3 gave %4"_s.arg(tick).arg(a->value()).arg(b->value()).arg(sum->getValue())));
        QCOMPARE(acopy->getValue(), int(a->value()));                // passed straight through the block
        QCOMPARE(one->getValue(), 1);
        const bool clock = clk->value() != 0;
        if (clock && !previousClock && tick > 0) held = expected & 3;   // the first tick only notes the clock's level
        previousClock = clock;
        QVERIFY2(regq->getValue() == held, qPrintable(u"tick %1: the register holds %2, not %3"_s.arg(tick).arg(regq->getValue()).arg(held)));

        scene.showInstanceValues(u"u"_s, &insideU);
        scene.showInstanceValues(u"u/h0"_s, &insideH0);
        QCOMPARE(terminalValue(&insideU, u"x"_s), int(a->value()));
        QCOMPARE(terminalValue(&insideU, u"y"_s), int(b->value()));
        QCOMPARE(terminalValue(&insideU, u"z"_s), expected);
        QCOMPARE(terminalValue(&insideH0, u"s"_s), expected & 1);
        QCOMPARE(terminalValue(&insideH0, u"c"_s), int(a->value() & b->value() & 1));
    }
    scene.stopSim();
}

void TestHdlCompiler::waveSignalsCoverEveryBlockPort()
{
    const CompileRun run = compile(hierarchicalVerilog);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    CircuitScene scene;
    scene.receiveDesign(run.design);
    ExportGraph graph;
    connect(&scene, &CircuitScene::startSimSIG, this, [&graph](const ExportGraph& g) { graph = g; });
    scene.startOrResumeSim();

    // The top's ports (sources and displays), then every port of every instance, nested too
    QHash<QString, QStringList> portsOf;
    QHash<QString, QString> moduleOf;
    for (const WaveSignal& signal : scene.waveSignals()) {
        portsOf[signal.scope] << signal.name;
        moduleOf[signal.scope] = signal.module;
    }
    QCOMPARE(QSet<QString>(portsOf.keyBegin(), portsOf.keyEnd()),
             (QSet<QString>{QString(), u"u"_s, u"r"_s, u"u/h0"_s, u"u/h1"_s, u"u/h2"_s}));
    QCOMPARE(moduleOf.value(u"u/h1"_s), u"ha"_s);
    QCOMPARE(moduleOf.value(u"r"_s), u"dff2"_s);
    QStringList inside = portsOf.value(u"u"_s);
    inside.sort();
    QCOMPARE(inside, (QStringList{u"x"_s, u"xcopy"_s, u"y"_s, u"z"_s}));
    const auto signalNamed = [&](const QString& scope, const QString& name) {
        return *std::ranges::find_if(scene.waveSignals(), [&](const WaveSignal& w) { return w.scope == scope && w.name == name; });
    };
    QCOMPARE(signalNamed(u"u"_s, u"z"_s).width(), 3);
    QVERIFY(signalNamed(u"r"_s, u"q"_s).output);
    // A block port is the same net as its wire outside
    QCOMPARE(signalNamed(u"u"_s, u"z"_s).nets, signalNamed(QString(), u"sum"_s).nets);

    // What the simulator records for them matches every tick
    Simulator sim;
    QList<SimResult> results;
    QList<WaveChanges> reports;
    QEventLoop loop;
    connect(&sim, &Simulator::sendResult, &sim, [&](SimResult result) {
        results.append(std::move(result));
        if (results.size() >= 48) { sim.setRunning(false); loop.quit(); }
    });
    connect(&sim, &Simulator::sendWaveChanges, &sim, [&](WaveChanges changes) { reports.append(std::move(changes)); });
    sim.SimController();
    sim.setTimerPeriod(0);
    sim.receiveCircuit(graph);
    if (results.size() < 48) { QTimer::singleShot(20000, &loop, &QEventLoop::quit); loop.exec(); }
    sim.unloadCircuit();
    scene.stopSim();
    QCOMPARE(results.size(), 48);

    std::unordered_map<u32, std::vector<u64>> changesOf;
    for (const WaveChanges& report : reports) {
        for (const WaveChange& change : report.changes) changesOf[change.net].push_back(change.tick);
    }
    for (const SimResult& result : results) {
        for (u32 net : graph.recordedNets) {
            const auto& ticks = changesOf[net];
            const bool recorded = std::ranges::count_if(ticks, [&](u64 t) { return t <= result.sourceTick; }) % 2 == 1;
            QVERIFY2(recorded == (result.netValues[net] != 0), qPrintable(u"net %1 at tick %2"_s.arg(net).arg(result.sourceTick)));
        }
    }
}

void TestHdlCompiler::blocksOpenOnTheSameCanvas()
{
    const CompileRun run = compile(hierarchicalVerilog);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));

    CircuitCanvas canvas;
    canvas.resize(900, 600);
    canvas.show();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    CircuitScene* top = canvas.getScene();
    top->receiveDesign(run.design);
    QSignalSpy depth(&canvas, &CircuitCanvas::depthChanged);

    // Double-click the block
    BlockItem* u = blockNamed(top, u"u"_s);
    QVERIFY(u);
    canvas.centerOn(u);
    QTest::mouseDClick(canvas.viewport(), Qt::LeftButton, {}, canvas.mapFromScene(u->sceneBoundingRect().center()));
    QCOMPARE(canvas.depth(), 1);
    QCOMPARE(canvas.currentPath(), u"u"_s);
    QVERIFY(canvas.scene() == canvas.currentScene() && canvas.currentScene() != top);
    QVERIFY(canvas.currentScene()->isReadOnly());
    QCOMPARE(itemsOfType<BlockItem>(canvas.currentScene()).size(), 3);
    auto* breadcrumb = canvas.findChild<QFrame*>(u"blockBreadcrumb"_s);
    QVERIFY(breadcrumb && breadcrumb->isVisible());
    QStringList path;
    for (QToolButton* button : breadcrumb->findChildren<QToolButton*>()) path << button->text();
    QCOMPARE(path, (QStringList{u"top"_s, u"u (add2)"_s}));

    // A block inside a block
    canvas.openBlock(blockNamed(canvas.currentScene(), u"h1"_s));
    QCOMPARE(canvas.depth(), 2);
    QCOMPARE(canvas.currentPath(), u"u/h1"_s);
    QCOMPARE(itemsOfType<GateItem>(canvas.currentScene()).size(), 2);
    QCOMPARE(breadcrumb->findChildren<QToolButton*>().size(), 3);
    QVERIFY2(breadcrumb->width() > 100, "the path bar was measured before its buttons appeared");

    // Esc goes up one level, the path's first entry back to the top
    QTest::keyClick(&canvas, Qt::Key_Escape);
    QCOMPARE(canvas.depth(), 1);
    QCOMPARE(canvas.currentPath(), u"u"_s);
    breadcrumb->findChildren<QToolButton*>().first()->click();
    QCOMPARE(canvas.depth(), 0);
    QVERIFY(canvas.scene() == top);
    QVERIFY(!breadcrumb->isVisible());
    QCOMPARE(depth.size(), 4);

    // A search jump from inside a block goes back to the top first
    canvas.openBlock(blockNamed(top, u"u"_s));
    const QList<ComponentItem*> found = top->findInputsAndOutputs(u"."_s);
    QVERIFY(!found.isEmpty());
    canvas.focusOn(found.first());
    QCOMPARE(canvas.depth(), 0);
    QVERIFY(canvas.scene() == top && found.first()->isSelected());

    // A new design or Clear always returns to the top
    canvas.openBlock(blockNamed(top, u"r"_s));
    QCOMPARE(canvas.depth(), 1);
    top->receiveDesign(run.design);
    QCOMPARE(canvas.depth(), 0);
    canvas.openBlock(blockNamed(top, u"u"_s));
    top->resetCircuit();
    QCOMPARE(canvas.depth(), 0);
    QVERIFY(canvas.scene() == top);
}

void TestHdlCompiler::aSavedDesignKeepsItsBlocks()
{
    const CompileRun run = compile(hierarchicalVerilog);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    CircuitScene scene;
    scene.receiveDesign(run.design);
    const QByteArray json = circuitToJson(scene.circuitData());

    CircuitCanvas canvas;
    const auto data = circuitFromJson(json);
    QVERIFY2(data, errorText(data).constData());
    const auto loaded = canvas.getScene()->loadCircuit(*data);
    QVERIFY2(loaded, errorText(loaded).constData());
    QCOMPARE(circuitToJson(canvas.getScene()->circuitData()), json);
    QCOMPARE(canvas.getScene()->design().modules.keys().size(), run.design.modules.keys().size());

    // Its blocks still open, down to the innermost one
    canvas.openBlock(blockNamed(canvas.getScene(), u"u"_s));
    QCOMPARE(canvas.depth(), 1);
    canvas.openBlock(blockNamed(canvas.currentScene(), u"h1"_s));
    QCOMPARE(itemsOfType<GateItem>(canvas.currentScene()).size(), 2);
}

void TestHdlCompiler::clearingACompiledDesignCanBeUndone()
{
    const CompileRun run = compile(hierarchicalVerilog);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    CircuitCanvas canvas;
    CircuitScene* scene = canvas.getScene();
    scene->receiveDesign(run.design);
    scene->clearHistory();
    const QByteArray compiled = circuitToJson(scene->circuitData());
    scene->resetCircuit();
    QVERIFY(scene->design().isEmpty());
    scene->undo();
    QCOMPARE(circuitToJson(scene->circuitData()), compiled);
    canvas.openBlock(blockNamed(scene, u"u"_s));                    // the design came back with it
    QCOMPARE(canvas.depth(), 1);
    canvas.showLevel(0);
    scene->redo();
    QVERIFY(scene->design().isEmpty() && itemsOfType<ComponentItem>(scene).isEmpty());
}

void TestHdlCompiler::blocksPasteOnlyIntoTheirOwnDesign()
{
    const CompileRun run = compile(hierarchicalVerilog);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    CircuitCanvas canvas;
    CircuitScene* scene = canvas.getScene();
    scene->receiveDesign(run.design);

    BlockItem* u = blockNamed(scene, u"u"_s);
    u->setSelected(true);
    QCOMPARE(scene->copySelection(), 1);
    const CircuitScene::PasteResult same = scene->paste(u->pos() + QPointF(0, 2000));
    QCOMPARE(same.blocksLeftOut, 0);
    QCOMPARE(same.pasted.size(), 1);
    auto* copy = dynamic_cast<BlockItem*>(same.pasted.first());
    QVERIFY(copy);
    QCOMPARE(copy->blockProps().module, u->blockProps().module);
    QCOMPARE(copy->blockProps().ports, u->blockProps().ports);
    QCOMPARE(copy->blockProps().instance, u"u_2"_s);                // instance names stay unique
    canvas.openBlock(copy);                                          // opens like the original
    QCOMPARE(canvas.currentPath(), u"u_2"_s);

    QVERIFY(canvas.currentScene()->paste(QPointF(0, 0)).pasted.isEmpty());   // read-only in there
    canvas.showLevel(0);

    // A new compile is another design, even from the same code
    scene->clearSelection();
    blockNamed(scene, u"u"_s)->setSelected(true);
    scene->copySelection();
    scene->receiveDesign(run.design);
    const CircuitScene::PasteResult other = scene->paste(QPointF(80000, 50000));
    QCOMPARE(other.blocksLeftOut, 1);
    QVERIFY(other.pasted.isEmpty());
}

void TestHdlCompiler::resetInputsStayZero()
{
    // A reset toggling with the clock would reset the circuit on every clock edge
    const CompileRun run = compile(u"module top(input clk, input rst, input rst_n, input sys_reset, input resetn, input first, input burst, input [1:0] rst_bus,\n"
        "           output y);\n"
        "  assign y = clk ^ rst ^ rst_n ^ sys_reset ^ resetn ^ first ^ burst ^ rst_bus[0] ^ rst_bus[1];\n"
        "endmodule\n"_s);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    CircuitScene scene;
    scene.receiveDesign(run.design);
    QHash<QString, SourceProps> sources;
    for (SourceItem* source : itemsOfType<SourceItem>(&scene)) sources.insert(source->name(), source->sourceProps());
    for (const char* reset : {"rst", "rst_n", "sys_reset", "resetn"}) {
        QVERIFY2(sources.value(QLatin1String(reset)) == SourceProps::constantOf(0, 1), reset);
    }
    for (const char* other : {"clk", "first", "burst"}) {                 // "rst" inside a word is not a reset
        QVERIFY2(sources.value(QLatin1String(other)).mode == SourceMode::Waveforms, other);
    }
    QCOMPARE(sources.value(u"rst_bus"_s).mode, SourceMode::Counter);   // only 1-bit inputs
}

void TestHdlCompiler::everyKindOfFlipFlop()
{
    // Every flip-flop kind yosys makes, compared with the Verilog on every tick
    const CompileRun run = compile(u"module kinds(input clk, input rst, input rst_n, input en, input en_n, input [7:0] d,\n"
        "             output reg [7:0] q1, q2, q3, q4, q5, output reg q7, output reg [7:0] q8);\n"
        "  always @(posedge clk or posedge rst) if (rst) q1 <= 8'hA5; else q1 <= d;              // asynchronous reset to 0s and 1s\n"
        "  always @(posedge clk or negedge rst_n) if (!rst_n) q2 <= 0; else if (!en_n) q2 <= d;  // active-low reset and enable\n"
        "  always @(posedge clk) if (rst) q3 <= 8'h3C; else if (en) q3 <= d;                      // synchronous reset before enable\n"
        "  always @(posedge clk) if (en) begin if (rst) q4 <= 8'h0F; else q4 <= d; end             // enable before reset\n"
        "  always @(negedge clk) q5 <= d;                                                          // falling edge\n"
        "  always @* if (en) q7 = d[1];                                                            // latch\n"
        "  initial q8 = 8'h81;\n"
        "  always @(posedge clk) q8 <= d;                                                          // power-up value\n"
        "endmodule\n"_s);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));

    CircuitScene scene;
    scene.receiveDesign(run.design);
    const auto source = [&](const char* name) { return findItem<SourceItem>(&scene, [&](SourceItem* s) { return s->name() == QLatin1String(name); }); };
    const auto display = [&](const char* name) { return findItem<DisplayItem>(&scene, [&](DisplayItem* d) { return d->name() == QLatin1String(name); }); };
    const QList<bool> rst{0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0};
    const QList<bool> rstN{1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1};
    const QList<bool> en{1, 1, 0, 1, 0, 0, 1, 1, 1, 0, 1};
    const QList<bool> enN{0, 1, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, 0};
    SourceProps data = SourceProps::counter(8);
    data.step = 37;
    QVERIFY(scene.editComponent(source("rst"), SourceProps::waveform(rst)));
    QVERIFY(scene.editComponent(source("rst_n"), SourceProps::waveform(rstN)));
    QVERIFY(scene.editComponent(source("en"), SourceProps::waveform(en)));
    QVERIFY(scene.editComponent(source("en_n"), SourceProps::waveform(enN)));
    QVERIFY(scene.editComponent(source("d"), data));
    QCOMPARE(source("clk")->sourceProps().mode, SourceMode::Waveforms);                // 0, 1, 0, 1, ...

    // The asynchronous reset to A5 is a register that resets to 1 without waiting for the clock
    const QList<RegisterItem*> registers = itemsOfType<RegisterItem>(&scene);
    QVERIFY(std::ranges::any_of(registers, [](RegisterItem* r) { const auto p = std::get<RegisterProps>(r->props()); return p.asyncReset && p.resetValue; }));

    ExportGraph graph;
    connect(&scene, &CircuitScene::startSimSIG, this, [&graph](const ExportGraph& g) { graph = g; });
    scene.startOrResumeSim();

    // The Verilog, tick by tick; a flip-flop's new value shows in the edge's tick
    struct State { int q1 = 0, q2 = 0, q3 = 0, q4 = 0, q5 = 0, q7 = 0, q8 = 0x81; } state;
    bool previousClock = false;
    for (SimResult result : simulate(graph, 120)) {
        result.runId = graph.runId;
        scene.receiveResult(result);
        const int tick = int(result.sourceTick);
        const QString at = u"tick %1"_s.arg(tick);

        const bool clock = tick & 1;
        const bool rising = tick > 0 && !previousClock && clock;     // no edge at power-up
        const bool falling = tick > 0 && previousClock && !clock;
        previousClock = clock;
        const int d = int(data.valueAt(u64(tick)));
        const bool r = rst[tick % rst.size()], rn = rstN[tick % rstN.size()];
        const bool e = en[tick % en.size()], en_ = enN[tick % enN.size()];
        if (r) state.q1 = 0xA5; else if (rising) state.q1 = d;
        if (!rn) state.q2 = 0; else if (rising && !en_) state.q2 = d;
        if (rising) state.q3 = r ? 0x3C : (e ? d : state.q3);
        if (rising && e) state.q4 = r ? 0x0F : d;
        if (falling) state.q5 = d;
        if (e) state.q7 = (d >> 1) & 1;
        if (rising) state.q8 = d;

        QVERIFY2(display("q1")->getValue() == state.q1, qPrintable(at + " q1"));
        QVERIFY2(display("q2")->getValue() == state.q2, qPrintable(at + " q2"));
        QVERIFY2(display("q3")->getValue() == state.q3, qPrintable(at + " q3"));
        QVERIFY2(display("q4")->getValue() == state.q4, qPrintable(at + " q4"));
        QVERIFY2(display("q5")->getValue() == state.q5, qPrintable(at + " q5"));
        QVERIFY2(display("q7")->getValue() == state.q7, qPrintable(at + " q7"));
        QVERIFY2(display("q8")->getValue() == state.q8, qPrintable(at + " q8"));
    }
    scene.stopSim();
}

void TestHdlCompiler::aFlipFlopWithAsyncSetAndResetIsReported()
{
    // The simulator's flip-flops have one reset; yosys cannot make this one from them, and says so
    const CompileRun run = compile(u"module sr(input clk, input rst_n, input set_n, input d, output reg q);\n"
        "  always @(posedge clk or negedge rst_n or negedge set_n) if (!rst_n) q <= 0; else if (!set_n) q <= 1; else q <= d;\n"
        "endmodule\n"_s);
    QVERIFY(run.finished && !run.ok);
    QVERIFY2(run.errors.join(u' ').contains(u"multiple asynchronous loads"_s), qPrintable(run.errors.join(u'\n')));
}

void TestHdlCompiler::twoParameterSetsBecomeTwoModules()
{
    // One module per version, named after the instance that uses it; a module with one version keeps its name
    const CompileRun run = compile(u"module adder #(parameter W = 4) (input [W-1:0] a, b, output [W-1:0] s);\n"
        "  assign s = a + b;\nendmodule\n"
        "module inv(input a, output y);\n  assign y = ~a;\nendmodule\n"
        "module top(input [3:0] a, b, input [7:0] c, d, output [3:0] s, output [7:0] t, output n0, n1);\n"
        "  adder u0(.a(a), .b(b), .s(s));\n  adder #(.W(8)) u1(.a(c), .b(d), .s(t));\n"
        "  inv i0(.a(a[0]), .y(n0));\n  inv i1(.a(a[1]), .y(n1));\nendmodule\n"_s);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.design.modules.size(), 4);
    QCOMPARE(run.count(ModuleRef{u"adder [u0]"_s}), 1);
    QCOMPARE(run.count(ModuleRef{u"adder [u1]"_s}), 1);
    QCOMPARE(run.count(ModuleRef{u"inv"_s}), 2);
    const auto widthOf = [&run](const QString& module, const QString& port) {
        for (const NetNode& node : run.nodes(module)) {
            if (node.id == port && std::holds_alternative<IOType>(node.type)) return static_cast<int>(node.ports.first().bits.size());
        }
        return -1;
    };
    QCOMPARE(widthOf(u"adder [u0]"_s, u"s"_s), 4);
    QCOMPARE(widthOf(u"adder [u1]"_s, u"s"_s), 8);
}

void TestHdlCompiler::interfacesStructsAndPackageFunctions()
{
    // Two instances of one interface, connected to the same modules: sv-elab's sharing once crashed on this
    const CompileRun run = compile(u"package p;\n"
        "  typedef struct packed { logic [3:0] hi; logic [3:0] lo; } pair_t;\n"
        "  function automatic logic [3:0] swap(input logic [3:0] x);\n    return {x[1:0], x[3:2]};\n  endfunction\n"
        "endpackage\n"
        "interface bus_if;\n  logic [3:0] data;\n  logic valid;\n  modport src(output data, valid);\n  modport dst(input data, valid);\n"
        "endinterface\n"
        "module producer(bus_if.src b, input logic [3:0] x);\n  assign b.data = p::swap(x);\n  assign b.valid = 1'b1;\nendmodule\n"
        "module consumer(bus_if.dst b, output p::pair_t y);\n  assign y = '{hi: {4{b.valid}}, lo: b.data};\nendmodule\n"
        "module top(input logic [3:0] x, output p::pair_t y, z);\n  bus_if b0();\n  bus_if b1();\n"
        "  producer pr0(.b(b0), .x(x));\n  consumer co0(.b(b0), .y(y));\n"
        "  producer pr1(.b(b1), .x(~x));\n  consumer co1(.b(b1), .y(z));\nendmodule\n"_s);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.count(ModuleRef{u"producer"_s}), 2);
    QCOMPARE(run.count(ModuleRef{u"consumer"_s}), 2);
    QCOMPARE(run.count(IOType::OUT), 2);                             // y and z, each one 8-bit struct
}

void TestHdlCompiler::delaysAndDisplaysAreIgnored()
{
    // Simulation-only code in a design compiles, as it did with yosys's old read_verilog
    const CompileRun run = compile(u"module top(input clk, input d, output reg q, output y);\n"
        "  assign #2 y = ~d;\n"
        "  always @(posedge clk) begin\n    q <= #1 d;\n    $display(\"q=%b\", q);\n  end\nendmodule\n"_s);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.countKind<FlipFlop>(), 1);
    QCOMPARE(run.count(GateType::NOT), 1);
}

void TestHdlCompiler::pathsKeepQuotesAndDollarSigns()
{
    // yosys gets the paths through a slang command file, where quotes and $NAME mean something
    QTemporaryDir dir;
    const QString folder = dir.path() + u"/it's $HOME"_s;
    writeFile(folder + u"/inc/w.vh"_s, u"`define W 3\n"_s);
    writeFile(folder + u"/top.v"_s, u"`include \"w.vh\"\nmodule top(input [`W-1:0] a, output [`W-1:0] y);\n  assign y = ~a;\nendmodule\n"_s);
    const CompileRun run = compileFiles({folder + u"/top.v"_s}, {folder + u"/inc"_s});
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.count(GateType::NOT), 3);
}

//===================== VHDL ========================

void TestHdlCompiler::vhdlIsRecognized()
{
    QVERIFY(HDLCompiler::isVhdlFile(u"/a/alu.vhd"_s));
    QVERIFY(HDLCompiler::isVhdlFile(u"/a/ALU.VHDL"_s));
    QVERIFY(!HDLCompiler::isVhdlFile(u"/a/alu.v"_s));
    QVERIFY(!HDLCompiler::isVhdlFile(u"/a/alu.vh"_s));

    QVERIFY(HDLCompiler::looksLikeVhdl(vhdlCalculator));
    QVERIFY(HDLCompiler::looksLikeVhdl(u"ENTITY x IS\nEND;"_s));                          // VHDL ignores case
    QVERIFY(!HDLCompiler::looksLikeVhdl(hierarchicalVerilog));
    QVERIFY(!HDLCompiler::looksLikeVhdl(u"// the entity is a counter\nmodule m; endmodule\n"_s));

    QCOMPARE(HDLCompiler::vhdlEntityOfModule(u"half_adder_Brtl"_s), u"half_adder"_s);
    QCOMPARE(HDLCompiler::vhdlEntityOfModule(u"add_n_Bbehav_4"_s), u"add_n"_s);         // with a generic's value
    QCOMPARE(HDLCompiler::vhdlEntityOfModule(u"calc"_s), u"calc"_s);                     // the top keeps its name
}

void TestHdlCompiler::vhdlFromTheEditorBecomesBlocksAndRuns()
{
    if (!ghdlAvailable()) QSKIP(MissingGhdl);
    const CompileRun run = compile(vhdlCalculator);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.design.top, u"Calc"_s);                                    // the top keeps its case
    QCOMPARE(run.design.modules.size(), 2);
    QCOMPARE(run.count(ModuleRef{u"half_adder"_s}), 1);                     // the entity's name, not ghdl's
    QCOMPARE(run.count(GateType::XOR, u"half_adder"_s), 1);
    QCOMPARE(run.count(GateType::AND, u"half_adder"_s), 1);
    QCOMPARE(run.count(IOType::IN), 2);                                      // a, b
    QCOMPARE(run.count(IOType::OUT), 3);                                     // sum, hs, hc

    CircuitScene scene;
    scene.receiveDesign(run.design);
    BlockItem* ha = blockNamed(&scene, u"u_ha"_s);
    QVERIFY(ha);
    QCOMPARE(ha->blockProps().module, u"half_adder"_s);

    auto* a = findItem<SourceItem>(&scene, [](SourceItem* item) { return item->name() == u"a"_s; });
    auto* b = findItem<SourceItem>(&scene, [](SourceItem* item) { return item->name() == u"b"_s; });
    const auto display = [&](const QString& name) { return findItem<DisplayItem>(&scene, [&](DisplayItem* d) { return d->name() == name; }); };
    DisplayItem* sum = display(u"sum"_s);
    DisplayItem* hs = display(u"hs"_s);
    DisplayItem* hc = display(u"hc"_s);
    QVERIFY(a && b && sum && hs && hc);
    QVERIFY(scene.editComponent(a, SourceProps::counter(2, 1)));
    QVERIFY(scene.editComponent(b, SourceProps::counter(2, 4)));

    ExportGraph graph;
    connect(&scene, &CircuitScene::startSimSIG, this, [&graph](const ExportGraph& g) { graph = g; });
    scene.startOrResumeSim();
    const QList<SimResult> results = simulate(graph, 32);
    QCOMPARE(results.size(), 32);
    for (SimResult result : results) {                                       // every combination of a and b
        result.runId = graph.runId;
        scene.receiveResult(result);
        const int x = int(a->value()), y = int(b->value());
        QVERIFY2(sum->getValue() == x + y, qPrintable(u"%1 + %2 gave %3"_s.arg(x).arg(y).arg(sum->getValue())));
        QCOMPARE(hs->getValue(), (x ^ y) & 1);
        QCOMPARE(hc->getValue(), x & y & 1);
    }
    scene.stopSim();
}

void TestHdlCompiler::anEntityWithTwoSetsOfGenericsKeepsBothModules()
{
    if (!ghdlAvailable()) QSKIP(MissingGhdl);
    const CompileRun run = compile(u"library ieee;\nuse ieee.std_logic_1164.all;\nuse ieee.std_logic_unsigned.all;\n"
        "entity add_n is\n  generic (N : integer := 4);\n"
        "  port (a, b : in std_logic_vector(N-1 downto 0); s : out std_logic_vector(N-1 downto 0));\nend entity;\n"
        "architecture behav of add_n is\nbegin\n  s <= a + b;\nend architecture;\n"
        "library ieee;\nuse ieee.std_logic_1164.all;\n"
        "entity two is\n  port (a4, b4 : in std_logic_vector(3 downto 0); a8, b8 : in std_logic_vector(7 downto 0);\n"
        "        s4 : out std_logic_vector(3 downto 0); s8 : out std_logic_vector(7 downto 0));\nend entity;\n"
        "architecture rtl of two is\nbegin\n"
        "  u4 : entity work.add_n generic map (N => 4) port map (a4, b4, s4);\n"
        "  u8 : entity work.add_n generic map (N => 8) port map (a8, b8, s8);\nend architecture;\n"_s);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));                  // std_logic_unsigned needs -fsynopsys
    QCOMPARE(run.design.top, u"two"_s);
    QCOMPARE(run.design.modules.size(), 3);                                  // one module per set of generics
    QStringList blocks;
    for (const NetNode& node : run.nodes()) {
        if (const auto* ref = std::get_if<ModuleRef>(&node.type)) blocks << ref->module;
    }
    QCOMPARE(blocks.size(), 2);
    QVERIFY(blocks[0] != blocks[1]);
    for (const QString& block : blocks) QVERIFY2(block.startsWith(u"add_n_B"_s), qPrintable(block));
}

void TestHdlCompiler::aTopEntityNamedWithBKeepsItsName()
{
    // "_B" is also ghdl's mark for a used entity's module; the top's name must not be cut there
    if (!ghdlAvailable()) QSKIP(MissingGhdl);
    const CompileRun run = compile(u"library ieee;\nuse ieee.std_logic_1164.all;\n"
        "entity inv_Block is\n  port (a : in std_logic; y : out std_logic);\nend entity;\n"
        "architecture rtl of inv_Block is\nbegin\n  y <= not a;\nend architecture;\n"
        "library ieee;\nuse ieee.std_logic_1164.all;\n"
        "entity reg_Bank is\n  port (a : in std_logic; y : out std_logic);\nend entity;\n"
        "architecture rtl of reg_Bank is\nbegin\n  u : entity work.inv_Block port map (a, y);\nend architecture;\n"_s);
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.design.top, u"reg_Bank"_s);
    QCOMPARE(run.design.modules.size(), 2);
    // A used entity comes out of ghdl in lower case ("inv_block_Brtl"), so its first "_B" is ghdl's
    QCOMPARE(run.count(ModuleRef{u"inv_block"_s}), 1);
}

void TestHdlCompiler::aVerilogTopCanUseAVhdlEntity()
{
    if (!ghdlAvailable()) QSKIP(MissingGhdl);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    writeFile(root + "/vhdl/half_adder.vhd", u"library ieee;\nuse ieee.std_logic_1164.all;\n"
        "entity half_adder is\n  port (a, b : in std_logic; s, c : out std_logic);\nend entity;\n"
        "architecture rtl of half_adder is\nbegin\n  s <= a xor b;\n  c <= a and b;\nend architecture;\n"_s);
    writeFile(root + "/cpu.v", u"module cpu(input wire x, input wire y, output wire s, output wire c);\n"
        "  half_adder u0(.a(x), .b(y), .s(s), .c(c));\nendmodule\n"_s);

    const CompileRun run = compileFiles({root + "/vhdl/half_adder.vhd", root + "/cpu.v"});
    QVERIFY2(run.ok, qPrintable(run.errors.join(u'\n')));
    QCOMPARE(run.design.top, u"cpu"_s);
    QCOMPARE(run.count(ModuleRef{u"half_adder"_s}), 1);
    QCOMPARE(run.count(GateType::XOR, u"half_adder"_s), 1);
}

void TestHdlCompiler::vhdlErrorsAreReported()
{
    if (!ghdlAvailable()) QSKIP(MissingGhdl);
    const CompileRun syntax = compile(u"entity bad is\n  port (a : in bit)\nend;\n"_s);
    QVERIFY(syntax.finished && !syntax.ok);
    QCOMPARE(syntax.graphs, 0);
    QVERIFY2(syntax.errors.join(u'\n').contains(u"code.vhd:2:"_s), qPrintable(syntax.errors.join(u'\n')));   // file and line

    // Two separate designs: ghdl cannot tell which is the top
    const CompileRun twoTops = compile(u"entity one is\n  port (a : in bit; y : out bit);\nend;\n"
        "architecture rtl of one is begin y <= a; end;\n"
        "entity other is\n  port (a : in bit; y : out bit);\nend;\n"
        "architecture rtl of other is begin y <= not a; end;\n"_s);
    QVERIFY(twoTops.finished && !twoTops.ok);
    QVERIFY2(twoTops.errors.join(u'\n').contains(u"exactly one top entity"_s), qPrintable(twoTops.errors.join(u'\n')));
}

void TestHdlCompiler::emptyTextFailsCleanly()
{
    const CompileRun run = compile(QString());
    QVERIFY(run.finished && !run.ok);
    QCOMPARE(run.graphs, 0);
}

void TestHdlCompiler::oneCompilerCanCompileAgainAndAgain()
{
    const QString andGate = u"module top(input wire a, input wire b, output wire y);\nassign y = a & b;\nendmodule\n"_s;
    const QString twoGates = u"module top(input wire a, input wire b, input wire c, output wire y);\nassign y = (a ^ b) | c;\nendmodule\n"_s;

    HDLCompiler compiler;
    const CompileRun first = compile(compiler, twoGates);
    const CompileRun second = compile(compiler, andGate);
    const CompileRun failed = compile(compiler, u"module top(;\n"_s);
    const CompileRun third = compile(compiler, andGate);
    QVERIFY(first.ok && second.ok && !failed.ok && third.ok);

    QCOMPARE(first.gates(), 2);
    // Nothing of an earlier compile may leak into a later one
    QCOMPARE(second.nodes().size(), 4);
    QCOMPARE(second.gates(), 1);
    QCOMPARE(second.design.modules.size(), 1);
    QCOMPARE(third.nodes().size(), second.nodes().size());
    QSet<QString> thirdIds, secondIds;
    for (const NetNode& node : third.nodes()) thirdIds.insert(node.id);
    for (const NetNode& node : second.nodes()) secondIds.insert(node.id);
    QCOMPARE(thirdIds, secondIds);
}

QTEST_MAIN(TestHdlCompiler)

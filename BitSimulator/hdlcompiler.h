#pragma once
#include "NetDesign.h"
#include <QObject>
#include <QStringList>

class QProcess;

struct ToolPaths {
    static ToolPaths bundled();

    QString yosys;   // Windows: OSS CAD Suite; Linux: yosys_bundle
    QString sv2v;
    QString dot;
    QString ghdl;    // Windows: third_party/ghdl (the OSS CAD Suite has none); Linux: yosys_bundle
};

class HDLCompiler : public QObject {
    Q_OBJECT
public:
    explicit HDLCompiler(QObject* parent = nullptr) : QObject(parent) {}

    static bool isVhdlFile(const QString& path);
    static bool looksLikeVhdl(const QString& code);
    static QString vhdlEntityOfModule(const QString& module);

    // Both find the top module themselves; editor text is VHDL if it declares an entity
    void receiveCode(const QString& code);
    // Absolute paths, Verilog/SystemVerilog/VHDL mixed; includeDirs are for `include
    void receiveFiles(const QStringList& files, const QStringList& includeDirs);
#ifdef Q_OS_WASM
    static void preloadTools();   // starts fetching yosys, so the first compile waits less
#endif

signals:
    void error(const QString& err);
    void finished(bool ok);   // once per receive call, after any error() or sendDesign()
    void sendDesign(const NetDesign& design);   // every module, laid out
    void progress(const QString& message);      // what the browser version is doing, for the status bar

private:
    // ghdl, sv2v, yosys, read the netlist, layout, sendDesign(); false after error()
    bool compile(const QStringList& files, const QStringList& includeDirs);
    // VHDL to one Verilog file; modules take the entity's name unless a Verilog module has it
    bool convertVhdl(const QStringList& vhdlFiles, const QStringList& verilogFiles, const QString& output);
    // One dot per module, all at once: as slow as the slowest module, not their sum
    bool layoutDesign(NetDesign& design);

    // Stdout to outputFile if given; on failure the tool's message goes to error() or failure
    bool runTool(const QString& name, const QString& program, const QStringList& arguments, int timeoutMs,
                 const QString& outputFile = {}, QString* failure = nullptr);
    bool checkFinished(QProcess& process, const QString& name, QString* failure = nullptr);
    bool writeTextFile(const QString& fileName, const QString& text);

    // From this many cells a module gets fast dot (RISC-V core: 1,215 cells, 57 s with full dot)
    static constexpr int FastDotCells = 2000;
    // Then dot is stopped and the next faster layout used; all modules share this time
    static constexpr int DotTimeoutMs = 120000;
    static constexpr int YosysTimeoutMs = 100000;
    const ToolPaths tools = ToolPaths::bundled();
};

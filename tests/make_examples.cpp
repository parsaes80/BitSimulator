// Compiles HDL into a ready-made circuit for the Examples tab; BitSimulator/examples/make_examples.sh runs it
// Usage: make_examples <out.bitsim> [input=mode/ticks[/pattern]]... <HDL files>...   e.g. a=random/2  rst=once/1/10

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTextStream>
#include "CircuitCanvas.h"
#include "CircuitFile.h"
#include "hdlcompiler.h"

using namespace Qt::StringLiterals;

namespace {
bool applyInput(CircuitScene& scene, const QString& name, const QStringList& spec)
{
    for (QGraphicsItem* item : scene.items()) {
        auto* source = dynamic_cast<SourceItem*>(item);
        if (!source || source->name() != name) continue;
        SourceProps props = source->sourceProps();
        const QString mode = spec.value(0);
        if (mode == u"random") props.mode = SourceMode::Random;
        else if (mode == u"counter") props.mode = SourceMode::Counter;
        else if (mode == u"wave" || mode == u"once") {
            props.mode = SourceMode::Waveforms;
            props.repeat = mode == u"wave";
            QList<bool> pattern;
            for (const QChar c : spec.value(2)) pattern.append(c == u'1');
            props.waves = {pattern};
        } else return false;
        props.ticksPerStep = spec.value(1).toInt();
        return source->setProps(props).has_value();
    }
    return false;
}
}

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QTextStream err(stderr);
    const QStringList args = app.arguments().mid(1);
    if (args.size() < 2) { err << "usage: make_examples <out.bitsim> [input=mode/ticks[/pattern]]... <HDL files>...\n"; return 2; }

    QStringList files;
    QList<std::pair<QString, QStringList>> inputs;
    for (const QString& arg : args.mid(1)) {
        if (const qsizetype eq = arg.indexOf(u'='); eq > 0) inputs.append({arg.left(eq), arg.mid(eq + 1).split(u'/')});
        else files.append(QFileInfo(arg).absoluteFilePath());
    }
    const QString out = QFileInfo(args.first()).absoluteFilePath();
    QDir::setCurrent(QCoreApplication::applicationDirPath() + u"/../BitSimulator"_s);   // where yosys and dot are

    CircuitScene scene;
    HDLCompiler compiler;
    bool ok = false;
    QObject::connect(&compiler, &HDLCompiler::sendDesign, &scene, &CircuitScene::receiveDesign);
    QObject::connect(&compiler, &HDLCompiler::error, &scene, [&err](const QString& message) { err << message << '\n'; });
    QObject::connect(&compiler, &HDLCompiler::finished, &scene, [&ok](bool done) { ok = done; });
    compiler.receiveFiles(files, {});
    if (!ok) return 1;
    for (const auto& [name, spec] : inputs) {
        if (!applyInput(scene, name, spec)) { err << "no such input or mode: " << name << '\n'; return 1; }
    }

    QFile file(out);
    if (!file.open(QIODevice::WriteOnly)) { err << file.errorString() << '\n'; return 1; }
    file.write(QJsonDocument::fromJson(circuitToJson(scene.circuitData())).toJson(QJsonDocument::Compact));
    return 0;
}

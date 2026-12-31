#include "../src/supportknowledge.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QResource>
#include <cassert>

// Run tests/test_support_knowledge.py to compile against QZ's actual documentation resources.
int main(int argc, char **argv) {
    QTemporaryDir tmp;
    assert(tmp.isValid());
    qputenv("XDG_CACHE_HOME", tmp.path().toUtf8());
    QCoreApplication app(argc, argv);
    assert(argc == 2 && QResource::registerResource(QString::fromLocal8Bit(argv[1])));
    const auto hr = SupportKnowledge::find("Come faccio ad aggiungere una fascia cardio?");
    assert(hr.path == "faq/heart-rate.md");
    assert(hr.passage.contains("Heart Rate Belt Name"));
    assert(hr.source().endsWith("/master/docs/faq/heart-rate.md"));
    assert(SupportKnowledge::find("Come collegare il sensore cardio?").title == hr.title);
    assert(SupportKnowledge::find("How do I connect a Bluetooth heart rate belt to QZ?").title == hr.title);
    assert(SupportKnowledge::find("Come si prepara la pizza?").source().isEmpty());
    assert(SupportKnowledge::find("Bluetooth").source().isEmpty());
    assert(SupportKnowledge::find("Heart rate cryptocurrency transaction upload insurance").source().isEmpty());
    assert(SupportKnowledge::find("Machine connects but QZ metrics remain zero").path ==
           "support-diagnostics/connection-and-discovery.md");
    const auto unknown = SupportKnowledge::answer("Where can I buy moon rocks?", [](const QString &) -> QString {
        assert(false); // no evidence: do not call the model
        return {};
    });
    assert(unknown.guide.path.isEmpty());
    const QString question = "Come aggiungere una fascia cardio?";
    auto translated = SupportKnowledge::answer(question, [](const QString &prompt) {
        assert(prompt.contains("Heart Rate Belt Name"));
        return QStringLiteral(R"({"answer":"Indossa la fascia.","quote":"Wear the belt to wake it up before opening QZ."})");
    });
    assert(translated.text == "Indossa la fascia.");
    auto invalid = SupportKnowledge::answer(question, [](const QString &) {
        return QStringLiteral(R"({"answer":"Wrong","quote":"Unsupported instructions that are not in the guide."})");
    });
    assert(invalid.text.isEmpty() && invalid.guide.path == hr.path);
    auto refused = SupportKnowledge::answer(question, [](const QString &) { return QStringLiteral("UNKNOWN"); });
    assert(refused.guide.path.isEmpty());
    assert(!SupportKnowledge::cache("../private", "# test\n## Anything\nreply"));
    assert(!SupportKnowledge::cache(hr.path, "<html>Error</html>"));
    assert(SupportKnowledge::cache(hr.path, "# Test\n## How do I connect a Bluetooth heart rate belt?\nNew content"));
    assert(SupportKnowledge::find("Come collegare il sensore cardio?").passage == "New content");
    assert(!SupportKnowledge::cache(hr.path, "malformed update"));
    assert(SupportKnowledge::find("Come collegare il sensore cardio?").passage == "New content");
}

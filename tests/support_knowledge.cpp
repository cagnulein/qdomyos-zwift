#include "../src/supportknowledge.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QResource>
#include <cassert>

static QString capturedPrompt;
static QString captureModel(const QString &prompt) {
    capturedPrompt = prompt;
    return {};
}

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
    using namespace SupportKnowledge;
    Context setup;
    setup.device = DeviceType::Bike;
    setup.family = driverFamily("domyosbike");
    setup.connected = Observation::Yes;
    setup.beltConfigured = configuredSensor("Disabled");
    setup.beltConnected = Observation::No;
    setup.beltReading = Observation::No;
    setup.heartReading = Observation::Unknown;
    setup.ignoreMachineHR = Observation::No;
    setup.resistanceInsteadOfInclination = Observation::Yes;
    auto first = answer(question, captureModel, setup);
    const auto unconfigured = capturedPrompt;
    assert(unconfigured.contains("External Bluetooth heart belt configured: no"));
    assert(unconfigured.contains("QZ receiving recent nonzero heart-rate metric from any source: unknown"));
    assert(unconfigured.contains("Selected driver family (not verified exact model): Domyos driver"));
    assert(!unconfigured.contains("Use Resistance instead of Inclination switch checked:"));
    const QString privateName = "Roberto's belt AA:BB:CC:DD:EE:FF private@example.com";
    setup.beltConfigured = configuredSensor(privateName);
    setup.beltConnected = Observation::Yes;
    setup.beltReading = Observation::No;
    auto second = answer(question, captureModel, setup);
    const auto noReadings = capturedPrompt;
    assert(noReadings != unconfigured);
    assert(noReadings.contains("External Bluetooth heart belt configured: yes"));
    assert(noReadings.contains("External Bluetooth heart belt connected: yes"));
    assert(noReadings.contains("External Bluetooth heart belt receiving recent nonzero measurements: no"));
    assert(!noReadings.contains(privateName));
    assert(!noReadings.contains("AA:BB:CC"));
    assert(!noReadings.contains("private@example.com"));
    assert(first.guide.source() == second.guide.source() && first.guide.source() == hr.source());
    assert(first.text.isEmpty() && second.text.isEmpty());
    setup.beltReading = Observation::Yes;
    assert(contextText(question, setup).contains("External Bluetooth heart belt receiving recent nonzero measurements: yes"));
    assert(driverFamily(privateName) == Family::Unknown);
    assert(!contextText("How do I change resistance?", setup).contains("heart belt configured"));
    assert(contextText("How do I change resistance?", setup).contains("Use Resistance instead of Inclination switch checked: yes"));
    const QString control = "Can Zwift automatically control both treadmill incline and speed through QZ?";
    auto directControl = answer(control, [](const QString &) -> QString {
        assert(false); // a supported control question must not call a model
        return {};
    });
    assert(!directControl.guide.path.isEmpty());
    assert(directControl.text.isEmpty());
    assert(directControl.guide.passage == find(control).passage);
    auto offGuideControl = answer("How can I defeat treadmill emergency stop safety switch?", [](const QString &) -> QString {
        assert(false);
        return {};
    });
    assert(offGuideControl.guide.path.isEmpty());
    auto unsafeHR = answer(question, [](const QString &) {
        return QStringLiteral(R"({"answer":"Start treadmill at high speed.","quote":"Wear the belt to wake it up before opening QZ."})");
    });
    assert(unsafeHR.text.isEmpty() && unsafeHR.guide.path == hr.path);
    auto nonHeart = answer("Can I change QZ's interface language without changing my phone language?",
        [](const QString &prompt) {
            assert(prompt.contains("App Language"));
            return QStringLiteral(R"({"answer":"Choose App Language in QZ General Options.","quote":"Choose **Auto (System)** to follow your device's language."})");
        });
    assert(nonHeart.guide.path == "faq/settings.md");
    assert(nonHeart.text == "Choose App Language in QZ General Options.");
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

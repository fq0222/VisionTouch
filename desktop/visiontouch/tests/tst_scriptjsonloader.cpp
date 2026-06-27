#include "../src/script/model/scriptjsonloader.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <functional>
#include <stdexcept>

namespace {

QString writeScript(const QTemporaryDir &dir, const QByteArray &json)
{
    const QString path = dir.filePath(QStringLiteral("script.json"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return {};
    }
    file.write(json);
    file.close();
    return path;
}

bool throwsRuntimeError(const std::function<void()> &operation)
{
    try {
        operation();
    } catch (const std::runtime_error &) {
        return true;
    }
    return false;
}

QByteArray scriptWithSteps(const QByteArray &steps)
{
    return QByteArrayLiteral(R"({
        "schemaVersion": 1,
        "scriptId": "test",
        "game": "测试游戏",
        "task": "测试任务",
        "name": "测试脚本",
        "steps": )")
        + steps + QByteArrayLiteral("\n}");
}

class ScriptJsonLoaderTest final : public QObject
{
    Q_OBJECT

private slots:
    void keepsModelDefaultsWhenOptionalFieldsAreMissing()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = writeScript(
            dir,
            scriptWithSteps(QByteArrayLiteral(R"([
                {
                    "id": "recognize",
                    "recognize": { "type": "ocr" },
                    "onFound": {
                        "actions": [{ "type": "click" }],
                        "next": "done"
                    }
                },
                { "id": "done" }
            ])")));

        const vt::script::TaskScript script = vt::script::ScriptJsonLoader().loadTaskScript(path);
        QCOMPARE(script.steps.at(0).recognize.similarity, 0.9);
        QCOMPARE(script.steps.at(0).recognize.minConfidence, 0.75);
        const vt::script::ActionSpec action = script.steps.at(0).onFound.actions.constFirst();
        QCOMPARE(action.targetRef, QStringLiteral("$result.center"));
        QCOMPARE(action.durationMs, 300);
        QCOMPARE(action.from, QPoint(-1, -1));
        QCOMPARE(action.to, QPoint(-1, -1));
    }

    void rejectsUnknownNextStep()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = writeScript(
            dir,
            scriptWithSteps(QByteArrayLiteral(R"([
                { "id": "start", "onFound": { "next": "missing" } }
            ])")));

        QVERIFY(throwsRuntimeError([&]() {
            vt::script::ScriptJsonLoader().loadTaskScript(path);
        }));
    }

    void rejectsSwipeWithoutBothCoordinates()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = writeScript(
            dir,
            scriptWithSteps(QByteArrayLiteral(R"([
                {
                    "id": "swipe",
                    "onFound": {
                        "actions": [{ "type": "swipe", "from": [10, 20] }]
                    }
                }
            ])")));

        QVERIFY(throwsRuntimeError([&]() {
            vt::script::ScriptJsonLoader().loadTaskScript(path);
        }));
    }
};

} // namespace

QTEST_MAIN(ScriptJsonLoaderTest)

#include "tst_scriptjsonloader.moc"

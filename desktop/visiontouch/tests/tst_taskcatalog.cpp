#include "../src/script/catalog/taskcatalog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using namespace vt::script;

namespace {

void writeUtf8File(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate),
             qPrintable(QStringLiteral("无法写入测试文件：%1").arg(path)));
    QCOMPARE(file.write(content), content.size());
}

QByteArray teamJson(const QByteArray &teamId,
                    const QByteArray &name,
                    const QByteArray &game,
                    const QByteArray &role,
                    const QByteArray &script)
{
    return QByteArrayLiteral(R"({
        "teamId": ")") + teamId + QByteArrayLiteral(R"(",
        "name": ")") + name + QByteArrayLiteral(R"(",
        "game": ")") + game + QByteArrayLiteral(R"(",
        "mode": "leaderFollower",
        "members": [
          { "deviceSlot": 1, "teamRole": ")") + role
        + QByteArrayLiteral(R"(", "script": ")") + script + QByteArrayLiteral(R"(" }
        ]
    })");
}

QByteArray scriptJson(const QByteArray &scriptId)
{
    return QByteArrayLiteral(R"({
        "schemaVersion": 1,
        "scriptId": ")") + scriptId + QByteArrayLiteral(R"(",
        "game": "测试游戏",
        "task": "测试任务",
        "name": "测试脚本",
        "steps": []
    })");
}

class TaskCatalogTest final : public QObject
{
    Q_OBJECT

private slots:
    void discoversNestedTeamsAndSkipsInvalidFiles();
    void sortsEqualDisplayNamesByAbsoluteTeamPath();
    void reportsMissingTeamsDirectory();
    void loadDeduplicatesScriptsByFileName();
    void loadRejectsMissingMemberScriptAtomically();
    void loadRejectsOptionWithoutScripts();
    void loadRejectsParentPathTraversal();
    void loadRejectsAbsoluteMemberScript();
};

void TaskCatalogTest::discoversNestedTeamsAndSkipsInvalidFiles()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeUtf8File(project.filePath(QStringLiteral("teams/梦幻西游/日常/抓鬼.json")),
                  teamJson("ghost", "五开抓鬼", "梦幻西游", "队长", "抓鬼_队长.json"));
    writeUtf8File(project.filePath(QStringLiteral("teams/原神/每日.json")),
                  teamJson("daily", "每日委托", "原神", "主控", "每日委托.json"));
    const QString invalidPath = project.filePath(QStringLiteral("teams/坏配置.json"));
    writeUtf8File(invalidPath, QByteArrayLiteral("{ invalid json"));

    TaskCatalog catalog(project.path());
    QStringList errors;
    const QList<TaskOption> options = catalog.discover(&errors);

    QCOMPARE(catalog.projectRoot(), QDir(project.path()).absolutePath());
    QCOMPARE(options.size(), 2);
    QCOMPARE(options.at(0).displayName, QStringLiteral("原神 / 每日委托"));
    QCOMPARE(options.at(1).displayName, QStringLiteral("梦幻西游 / 五开抓鬼"));
    QVERIFY(options.at(1).summary.contains(QStringLiteral("游戏：梦幻西游")));
    QVERIFY(options.at(1).summary.contains(QStringLiteral("任务：五开抓鬼")));
    QVERIFY(options.at(1).summary.contains(QStringLiteral("手机 1：队长 → 抓鬼_队长.json")));
    QCOMPARE(errors.size(), 1);
    QVERIFY(errors.constFirst().contains(QFileInfo(invalidPath).absoluteFilePath()));
    QVERIFY(errors.constFirst().contains(QStringLiteral("JSON 文件")));
    QVERIFY(errors.constFirst().contains(QStringLiteral("解析失败")));
}

void TaskCatalogTest::sortsEqualDisplayNamesByAbsoluteTeamPath()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    const QString laterPath = project.filePath(QStringLiteral("teams/z/team.json"));
    const QString earlierPath = project.filePath(QStringLiteral("teams/A/team.json"));
    writeUtf8File(laterPath, teamJson("z", "同名任务", "同名游戏", "成员", "z.json"));
    writeUtf8File(earlierPath, teamJson("a", "同名任务", "同名游戏", "成员", "a.json"));

    const QList<TaskOption> options = TaskCatalog(project.path()).discover();

    QCOMPARE(options.size(), 2);
    QCOMPARE(options.at(0).teamPath, QFileInfo(earlierPath).absoluteFilePath());
    QCOMPARE(options.at(1).teamPath, QFileInfo(laterPath).absoluteFilePath());
}

void TaskCatalogTest::reportsMissingTeamsDirectory()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    QStringList errors;

    const QList<TaskOption> options = TaskCatalog(project.path()).discover(&errors);

    QVERIFY(options.isEmpty());
    QCOMPARE(errors.size(), 1);
    QVERIFY(errors.constFirst().contains(
        QDir(project.path()).filePath(QStringLiteral("teams"))));
    QVERIFY(errors.constFirst().contains(QStringLiteral("不存在")));
}

void TaskCatalogTest::loadDeduplicatesScriptsByFileName()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    const QString scriptName = QStringLiteral("共享脚本.json");
    writeUtf8File(project.filePath(QStringLiteral("scripts/测试游戏/") + scriptName),
                  scriptJson("shared-script"));

    TaskOption option;
    option.displayName = QStringLiteral("测试游戏 / 测试任务");
    option.teamPath = project.filePath(QStringLiteral("teams/测试方案.json"));
    option.team.game = QStringLiteral("测试游戏");
    option.team.members = {
        TeamMemberSpec {1, QStringLiteral("队长"), scriptName},
        TeamMemberSpec {2, QStringLiteral("队员"), scriptName},
    };

    const LoadedTaskPlan plan = TaskCatalog(project.path()).load(option);

    QCOMPARE(plan.option.displayName, option.displayName);
    QCOMPARE(plan.option.teamPath, option.teamPath);
    QCOMPARE(plan.scriptsByName.size(), 1);
    QVERIFY(plan.scriptsByName.contains(scriptName));
    QCOMPARE(plan.scriptsByName.value(scriptName).scriptId, QStringLiteral("shared-script"));
}

void TaskCatalogTest::loadRejectsMissingMemberScriptAtomically()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    writeUtf8File(project.filePath(QStringLiteral("scripts/测试游戏/有效脚本.json")),
                  scriptJson("valid-script"));
    const QString missingScript = QStringLiteral("缺失脚本.json");
    const QString missingPath = QFileInfo(
                                    project.filePath(QStringLiteral("scripts/测试游戏/")
                                                     + missingScript))
                                    .absoluteFilePath();

    TaskOption option;
    option.teamPath = project.filePath(QStringLiteral("teams/测试方案.json"));
    option.team.game = QStringLiteral("测试游戏");
    option.team.members = {
        TeamMemberSpec {1, QStringLiteral("队长"), QStringLiteral("有效脚本.json")},
        TeamMemberSpec {2, QStringLiteral("队员"), missingScript},
    };

    try {
        (void)TaskCatalog(project.path()).load(option);
        QFAIL("成员脚本缺失时必须抛出异常");
    } catch (const std::runtime_error &error) {
        const QString message = QString::fromUtf8(error.what());
        QVERIFY2(message.contains(missingScript), qPrintable(message));
        QVERIFY2(message.contains(QStringLiteral("手机槽位 2")), qPrintable(message));
        QVERIFY2(message.contains(missingPath), qPrintable(message));
    }
}

void TaskCatalogTest::loadRejectsOptionWithoutScripts()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());

    TaskOption option;
    option.teamPath = project.filePath(QStringLiteral("teams/空方案.json"));
    option.team.game = QStringLiteral("测试游戏");

    try {
        (void)TaskCatalog(project.path()).load(option);
        QFAIL("没有成员脚本的方案必须抛出异常");
    } catch (const std::runtime_error &error) {
        const QString message = QString::fromUtf8(error.what());
        QVERIFY2(message.contains(option.teamPath), qPrintable(message));
    }
}

void TaskCatalogTest::loadRejectsParentPathTraversal()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    const QString unsafeScript = QStringLiteral("../边界外脚本.json");
    writeUtf8File(project.filePath(QStringLiteral("scripts/边界外脚本.json")),
                  scriptJson("outside-script"));

    TaskOption option;
    option.teamPath = project.filePath(QStringLiteral("teams/测试方案.json"));
    option.team.game = QStringLiteral("测试游戏");
    option.team.members = {
        TeamMemberSpec {1, QStringLiteral("队长"), unsafeScript},
    };

    try {
        (void)TaskCatalog(project.path()).load(option);
        QFAIL("成员脚本不得逃出游戏脚本目录");
    } catch (const std::runtime_error &error) {
        const QString message = QString::fromUtf8(error.what());
        QVERIFY2(message.contains(unsafeScript), qPrintable(message));
    }
}

void TaskCatalogTest::loadRejectsAbsoluteMemberScript()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());
    const QString absoluteScript =
        QFileInfo(project.filePath(QStringLiteral("边界外脚本.json"))).absoluteFilePath();
    writeUtf8File(absoluteScript, scriptJson("absolute-script"));

    TaskOption option;
    option.teamPath = project.filePath(QStringLiteral("teams/测试方案.json"));
    option.team.game = QStringLiteral("测试游戏");
    option.team.members = {
        TeamMemberSpec {1, QStringLiteral("队长"), absoluteScript},
    };

    try {
        (void)TaskCatalog(project.path()).load(option);
        QFAIL("成员脚本不得使用绝对路径绕过游戏脚本目录");
    } catch (const std::runtime_error &error) {
        const QString message = QString::fromUtf8(error.what());
        QVERIFY2(message.contains(absoluteScript), qPrintable(message));
    }
}

} // namespace

QTEST_GUILESS_MAIN(TaskCatalogTest)

#include "tst_taskcatalog.moc"

#pragma once

#include "catalog/taskcatalog.h"
#include "runtime/teamruntime.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

/**
 * @brief 暴露给 QML 的脚本队伍控制门面。
 *
 * 该类负责发现、预览和加载任务方案，并把 TeamRuntime 的启动、暂停、停止和设备绑定能力
 * 收敛为 QML 可直接调用的方法。日志保留最近 200 行，避免脚本运行时长时间写入导致界面文本过大。
 */
class GameScriptController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logTextChanged)
    Q_PROPERTY(QString deviceStatusText READ deviceStatusText NOTIFY deviceStatusTextChanged)
    Q_PROPERTY(QVariantList taskOptions READ taskOptions NOTIFY taskOptionsChanged)
    Q_PROPERTY(int selectedTaskIndex READ selectedTaskIndex WRITE setSelectedTaskIndex NOTIFY selectedTaskIndexChanged)
    Q_PROPERTY(QString selectedTaskSummary READ selectedTaskSummary NOTIFY selectedTaskSummaryChanged)
    Q_PROPERTY(QString currentTaskName READ currentTaskName NOTIFY currentTaskNameChanged)
    Q_PROPERTY(bool taskLoaded READ taskLoaded NOTIFY taskLoadedChanged)

public:
    explicit GameScriptController(QObject *parent = nullptr);
    /**
     * @brief 使用指定项目根目录创建脚本控制器。
     * @param projectRoot 同时包含 teams 和 scripts 的目录。
     * @param parent Qt 父对象。
     *
     * 该入口用于测试和嵌入式宿主；QML 默认构造会自动定位项目根目录。
     */
    GameScriptController(const QString &projectRoot, QObject *parent);

    QString statusText() const;
    QString logText() const;
    QString deviceStatusText() const;
    QVariantList taskOptions() const;
    int selectedTaskIndex() const;
    void setSelectedTaskIndex(int index);
    QString selectedTaskSummary() const;
    QString currentTaskName() const;
    bool taskLoaded() const;

    Q_INVOKABLE void refreshTaskOptions();
    Q_INVOKABLE void loadSelectedTask();
    Q_INVOKABLE void start();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setDeviceSerial(int deviceSlot, const QString &serial);

signals:
    void statusTextChanged();
    void logTextChanged();
    void deviceStatusTextChanged();
    void taskOptionsChanged();
    void selectedTaskIndexChanged();
    void selectedTaskSummaryChanged();
    void currentTaskNameChanged();
    void taskLoadedChanged();

private:
    void clearLoadedTask(const QString &statusText);
    void setStatusText(const QString &statusText);
    void appendLog(const QString &message);
    void updateStatusFromRuntime();

    QString m_statusText;
    QStringList m_logs;
    vt::script::TeamRuntime m_teamRuntime;
    vt::script::TaskCatalog m_taskCatalog;
    QList<vt::script::TaskOption> m_taskOptionModels;
    QVariantList m_taskOptions;
    int m_selectedTaskIndex = -1;
    QString m_currentTaskName;
    bool m_teamLoaded = false;
};

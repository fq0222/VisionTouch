#pragma once

#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QSize>
#include <QString>

namespace vt::script {

/**
 * @brief 单个设备最近一帧投屏图像快照。
 *
 * 快照面向脚本识别、OCR 和动作运行时等后续模块提供只读帧入口。image 始终保存为
 * RGB888 副本，避免调用方依赖投屏组件内部线程和图像生命周期。
 */
struct FrameSnapshot {
    QString serial;
    QImage image;
    QSize frameSize;
    QDateTime updatedAt;

    /**
     * @brief 判断快照是否可用于识别流程。
     * @return true 表示设备序列号、图像和尺寸均有效。
     */
    bool isValid() const
    {
        return !serial.isEmpty() && !image.isNull() && frameSize.isValid();
    }
};

/**
 * @brief 投屏帧快照仓库。
 *
 * 该对象按设备序列号保存最近一帧 RGB 图像，供脚本框架跨模块读取。写入来自投屏帧回调，
 * 读取可能来自脚本运行线程，因此所有快照访问都通过互斥锁保护。
 */
class FrameSnapshotStore : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 获取进程内唯一帧快照仓库。
     * @return 全局 FrameSnapshotStore 实例。
     */
    static FrameSnapshotStore &instance();

    /**
     * @brief 更新指定设备的最近投屏帧。
     * @param serial 设备序列号；为空时忽略。
     * @param image 已转换的投屏图像；空图像时忽略。
     *
     * 函数会复制并转换为 RGB888，调用方可以在返回后安全释放原始图像。
     */
    void updateFrame(const QString &serial, const QImage &image);
    /**
     * @brief 删除指定设备的缓存帧。
     * @param serial 已断开或不再采集的设备序列号。
     *
     * 设备断开后必须移除快照，避免脚本继续使用陈旧画面执行识别或动作。
     */
    void removeFrame(const QString &serial);
    /**
     * @brief 获取指定设备的最近一帧快照。
     * @param serial 设备序列号。
     * @return 找到时返回快照副本，否则返回无效快照。
     */
    FrameSnapshot snapshot(const QString &serial) const;

signals:
    /**
     * @brief 指定设备投屏帧已更新。
     * @param serial 设备序列号。
     * @param frameSize 最新帧尺寸。
     */
    void frameUpdated(const QString &serial, const QSize &frameSize);
    /**
     * @brief 指定设备的缓存帧已移除。
     * @param serial 设备序列号。
     */
    void frameRemoved(const QString &serial);

private:
    explicit FrameSnapshotStore(QObject *parent = nullptr);

    mutable QMutex m_mutex;
    QHash<QString, FrameSnapshot> m_snapshots;
};

} // namespace vt::script

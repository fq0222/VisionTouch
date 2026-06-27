#include "framesnapshotstore.h"

#include <QMutexLocker>

namespace vt::script {

FrameSnapshotStore &FrameSnapshotStore::instance()
{
    static FrameSnapshotStore store;
    return store;
}

FrameSnapshotStore::FrameSnapshotStore(QObject *parent)
    : QObject(parent)
{
}

void FrameSnapshotStore::updateFrame(const QString &serial, const QImage &image)
{
    if (serial.trimmed().isEmpty() || image.isNull()) {
        return;
    }

    const QImage copy = image.convertToFormat(QImage::Format_RGB888);
    const QSize size = copy.size();
    {
        QMutexLocker locker(&m_mutex);
        FrameSnapshot snapshot;
        snapshot.serial = serial;
        snapshot.image = copy;
        snapshot.frameSize = size;
        snapshot.updatedAt = QDateTime::currentDateTime();
        m_snapshots.insert(serial, snapshot);
    }
    emit frameUpdated(serial, size);
}

void FrameSnapshotStore::removeFrame(const QString &serial)
{
    if (serial.trimmed().isEmpty()) {
        return;
    }

    bool removed = false;
    {
        QMutexLocker locker(&m_mutex);
        removed = m_snapshots.remove(serial) > 0;
    }
    if (removed) {
        emit frameRemoved(serial);
    }
}

FrameSnapshot FrameSnapshotStore::snapshot(const QString &serial) const
{
    QMutexLocker locker(&m_mutex);
    return m_snapshots.value(serial);
}

} // namespace vt::script

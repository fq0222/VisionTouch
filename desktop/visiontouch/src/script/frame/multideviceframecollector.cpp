#include "multideviceframecollector.h"

#include "framesnapshotstore.h"

#include <QDebug>
#include <QPointer>

namespace vt::script {
namespace {

int clampColor(int value)
{
    return qBound(0, value, 255);
}

QImage convertYuv420ToRgb(int width,
                          int height,
                          const uint8_t *dataY,
                          const uint8_t *dataU,
                          const uint8_t *dataV,
                          int linesizeY,
                          int linesizeU,
                          int linesizeV)
{
    if (width <= 0 || height <= 0 || dataY == nullptr || dataU == nullptr || dataV == nullptr
        || linesizeY < width || linesizeU < (width + 1) / 2 || linesizeV < (width + 1) / 2) {
        return {};
    }

    QImage image(width, height, QImage::Format_RGB888);
    for (int y = 0; y < height; ++y) {
        uchar *scanLine = image.scanLine(y);
        const uint8_t *lineY = dataY + y * linesizeY;
        const uint8_t *lineU = dataU + (y / 2) * linesizeU;
        const uint8_t *lineV = dataV + (y / 2) * linesizeV;
        for (int x = 0; x < width; ++x) {
            const int yy = static_cast<int>(lineY[x]);
            const int uu = static_cast<int>(lineU[x / 2]) - 128;
            const int vv = static_cast<int>(lineV[x / 2]) - 128;
            scanLine[x * 3] = static_cast<uchar>(clampColor(yy + ((359 * vv) >> 8)));
            scanLine[x * 3 + 1] =
                static_cast<uchar>(clampColor(yy - ((88 * uu + 183 * vv) >> 8)));
            scanLine[x * 3 + 2] = static_cast<uchar>(clampColor(yy + ((454 * uu) >> 8)));
        }
    }
    return image;
}

} // namespace

class MultiDeviceFrameCollector::FrameObserver final : public qsc::DeviceObserver
{
public:
    FrameObserver(QString serial, QPointer<qsc::IDevice> device)
        : m_serial(std::move(serial))
        , m_device(device)
    {
    }

    ~FrameObserver() override
    {
        if (!m_device.isNull()) {
            m_device->deRegisterDeviceObserver(this);
        }
    }

    void onFrame(int width,
                 int height,
                 uint8_t *dataY,
                 uint8_t *dataU,
                 uint8_t *dataV,
                 int linesizeY,
                 int linesizeU,
                 int linesizeV) override
    {
        const QImage image = convertYuv420ToRgb(
            width, height, dataY, dataU, dataV, linesizeY, linesizeU, linesizeV);
        if (!image.isNull()) {
            FrameSnapshotStore::instance().updateFrame(m_serial, image);
        }
    }

private:
    QString m_serial;
    QPointer<qsc::IDevice> m_device;
};

MultiDeviceFrameCollector::MultiDeviceFrameCollector(QObject *parent)
    : MultiDeviceFrameCollector(&qsc::IDeviceManage::getInstance(), parent)
{
}

MultiDeviceFrameCollector::MultiDeviceFrameCollector(qsc::IDeviceManage *deviceManage,
                                                     QObject *parent)
    : QObject(parent)
    , m_deviceManage(deviceManage != nullptr ? deviceManage : &qsc::IDeviceManage::getInstance())
{
    connect(m_deviceManage,
            &qsc::IDeviceManage::deviceConnected,
            this,
            &MultiDeviceFrameCollector::handleDeviceConnected);
    connect(m_deviceManage,
            &qsc::IDeviceManage::deviceDisconnected,
            this,
            &MultiDeviceFrameCollector::handleDeviceDisconnected);
}

MultiDeviceFrameCollector::~MultiDeviceFrameCollector()
{
    const QStringList serials = m_observers.keys();
    for (const QString &serial : serials) {
        detachDevice(serial);
    }
}

void MultiDeviceFrameCollector::handleDeviceConnected(bool success,
                                                      const QString &serial,
                                                      const QString &deviceName,
                                                      const QSize &size)
{
    Q_UNUSED(deviceName)
    Q_UNUSED(size)
    if (!success) {
        qWarning().noquote() << QStringLiteral("脚本帧采集未绑定失败设备，设备：%1。").arg(serial);
        return;
    }
    attachDevice(serial);
}

void MultiDeviceFrameCollector::handleDeviceDisconnected(const QString &serial)
{
    detachDevice(serial);
}

void MultiDeviceFrameCollector::attachDevice(const QString &serial)
{
    if (serial.trimmed().isEmpty() || m_observers.contains(serial)) {
        return;
    }

    const QPointer<qsc::IDevice> device = m_deviceManage->getDevice(serial);
    if (device.isNull()) {
        qWarning().noquote() << QStringLiteral("脚本帧采集绑定失败：找不到设备对象，设备：%1。").arg(serial);
        return;
    }

    auto observer = std::make_shared<FrameObserver>(serial, device);
    device->registerDeviceObserver(observer.get());
    m_observers.insert(serial, std::move(observer));
    qInfo().noquote() << QStringLiteral("脚本帧采集已绑定设备：%1。").arg(serial);
}

void MultiDeviceFrameCollector::detachDevice(const QString &serial)
{
    m_observers.remove(serial);
    FrameSnapshotStore::instance().removeFrame(serial);
    qInfo().noquote() << QStringLiteral("脚本帧采集已解绑设备并清理快照：%1。").arg(serial);
}

} // namespace vt::script

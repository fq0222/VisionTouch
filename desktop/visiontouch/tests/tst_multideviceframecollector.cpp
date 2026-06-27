#include "../src/script/frame/framesnapshotstore.h"
#include "../src/script/frame/multideviceframecollector.h"

#include "QtScrcpyCore.h"

#include <QHash>
#include <QPointer>
#include <QtTest>

#include <set>

namespace {

class FakeDevice final : public qsc::IDevice
{
    Q_OBJECT

public:
    explicit FakeDevice(QString serial, QObject *parent = nullptr)
        : qsc::IDevice(parent)
        , m_serial(std::move(serial))
    {
    }

    void publishGrayFrame(uint8_t luminance)
    {
        uint8_t y[] = {luminance, luminance, luminance, luminance};
        uint8_t u[] = {128};
        uint8_t v[] = {128};
        for (qsc::DeviceObserver *observer : m_observers) {
            observer->onFrame(2, 2, y, u, v, 2, 1, 1);
        }
    }

    void setUserData(void *data) override { m_userData = data; }
    void *getUserData() override { return m_userData; }
    void registerDeviceObserver(qsc::DeviceObserver *observer) override { m_observers.insert(observer); }
    void deRegisterDeviceObserver(qsc::DeviceObserver *observer) override { m_observers.erase(observer); }
    bool connectDevice() override { return true; }
    void disconnectDevice() override {}
    void mouseEvent(const QMouseEvent *, const QSize &, const QSize &) override {}
    void wheelEvent(const QWheelEvent *, const QSize &, const QSize &) override {}
    void keyEvent(const QKeyEvent *, const QSize &, const QSize &) override {}
    void postGoBack() override {}
    void postGoHome() override {}
    void postGoMenu() override {}
    void postAppSwitch() override {}
    void postPower() override {}
    void postVolumeUp() override {}
    void postVolumeDown() override {}
    void postCopy() override {}
    void postCut() override {}
    void setDisplayPower(bool) override {}
    void expandNotificationPanel() override {}
    void collapsePanel() override {}
    void postBackOrScreenOn(bool) override {}
    void postTextInput(QString &) override {}
    void requestDeviceClipboard() override {}
    void setDeviceClipboard(bool) override {}
    void clipboardPaste() override {}
    void pushFileRequest(const QString &, const QString &) override {}
    void installApkRequest(const QString &) override {}
    void screenshot() override {}
    void showTouch(bool) override {}
    bool isReversePort(quint16) override { return false; }
    const QString &getSerial() override { return m_serial; }
    void updateScript(QString) override {}
    bool isCurrentCustomKeymap() override { return false; }

private:
    QString m_serial;
    void *m_userData = nullptr;
    std::set<qsc::DeviceObserver *> m_observers;
};

class FakeDeviceManage final : public qsc::IDeviceManage
{
    Q_OBJECT

public:
    void addConnected(FakeDevice *device)
    {
        m_devices.insert(device->getSerial(), device);
        emit deviceConnected(true, device->getSerial(), QStringLiteral("测试设备"), QSize(2, 2));
    }

    void removeConnected(const QString &serial)
    {
        emit deviceDisconnected(serial);
        m_devices.remove(serial);
    }

    bool connectDevice(qsc::DeviceParams) override { return false; }
    bool disconnectDevice(const QString &) override { return false; }
    void disconnectAllDevice() override {}
    QPointer<qsc::IDevice> getDevice(const QString &serial) override { return m_devices.value(serial); }

private:
    QHash<QString, QPointer<qsc::IDevice>> m_devices;
};

class MultiDeviceFrameCollectorTest final : public QObject
{
    Q_OBJECT

private slots:
    void collectsIndependentFramesAndClearsDisconnectedDevice()
    {
        FakeDeviceManage manager;
        vt::script::MultiDeviceFrameCollector collector(&manager);
        FakeDevice first(QStringLiteral("device-1"));
        FakeDevice second(QStringLiteral("device-2"));

        manager.addConnected(&first);
        manager.addConnected(&second);
        first.publishGrayFrame(32);
        second.publishGrayFrame(224);

        const vt::script::FrameSnapshot firstSnapshot =
            vt::script::FrameSnapshotStore::instance().snapshot(QStringLiteral("device-1"));
        const vt::script::FrameSnapshot secondSnapshot =
            vt::script::FrameSnapshotStore::instance().snapshot(QStringLiteral("device-2"));
        QVERIFY(firstSnapshot.isValid());
        QVERIFY(secondSnapshot.isValid());
        QVERIFY(firstSnapshot.image.pixelColor(0, 0).red() < secondSnapshot.image.pixelColor(0, 0).red());

        manager.removeConnected(QStringLiteral("device-1"));
        QVERIFY(!vt::script::FrameSnapshotStore::instance().snapshot(QStringLiteral("device-1")).isValid());
        QVERIFY(vt::script::FrameSnapshotStore::instance().snapshot(QStringLiteral("device-2")).isValid());
    }
};

} // namespace

QTEST_MAIN(MultiDeviceFrameCollectorTest)

#include "tst_multideviceframecollector.moc"

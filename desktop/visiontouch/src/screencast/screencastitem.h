#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickPaintedItem>
#include <QString>

#include "QtScrcpyCore.h"

/**
 * @brief QML 投屏画面项。
 *
 * 该组件订阅 QtScrcpyCore 的帧回调，把设备 YUV420 画面转换成 QImage 绘制到 QML。
 * 鼠标事件会按当前显示尺寸交给 QtScrcpyCore 的输入转换链路，从而保持点击坐标和
 * 设备原始帧尺寸一致。组件只处理一个当前设备，后续多设备投屏应新增独立实例。
 */
class ScreenCastItem : public QQuickPaintedItem, public qsc::DeviceObserver
{
    Q_OBJECT
    Q_PROPERTY(QString serial READ serial WRITE setSerial NOTIFY serialChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)

public:
    explicit ScreenCastItem(QQuickItem *parent = nullptr);
    ~ScreenCastItem() override;

    QString serial() const;
    void setSerial(const QString &serial);

    bool connected() const;

    /**
     * @brief 从 QML MouseArea 转发指针事件到 Android 设备。
     * @param eventType 0 表示按下，1 表示移动，2 表示释放。
     * @param x 指针在投屏组件本地坐标系中的 X 坐标。
     * @param y 指针在投屏组件本地坐标系中的 Y 坐标。
     * @param button 当前触发事件的 Qt 鼠标按钮值。
     * @param buttons 当前按下按钮集合的 Qt 位掩码。
     * @param modifiers 当前键盘修饰键位掩码。
     *
     * QML 场景中的鼠标事件不经过 QWidget 事件链。这里显式接收 MouseArea 的坐标，
     * 扣除等比绘制产生的黑边后再构造 QtScrcpyCore 需要的 QMouseEvent，保证点击坐标
     * 与设备原始帧尺寸一致。无设备、无画面或落在黑边上的按下事件会被丢弃并产生日志。
     */
    Q_INVOKABLE void handlePointerEvent(int eventType, qreal x, qreal y, int button, int buttons, int modifiers);

    void paint(QPainter *painter) override;
    void onFrame(int width,
                 int height,
                 uint8_t *dataY,
                 uint8_t *dataU,
                 uint8_t *dataV,
                 int linesizeY,
                 int linesizeU,
                 int linesizeV) override;

signals:
    void serialChanged();
    void connectedChanged();
    void controlLogRequested(const QString &message);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void attachToSerial(const QString &serial);
    void detachCurrentDevice();
    void forwardMouseEvent(QMouseEvent *event);
    void forwardPointerEvent(QEvent::Type eventType,
                             const QPointF &position,
                             Qt::MouseButton button,
                             Qt::MouseButtons buttons,
                             Qt::KeyboardModifiers modifiers);
    QRectF currentFrameRect(const QSize &frameSize) const;
    static int clampColor(int value);

    QString m_serial;
    bool m_connected = false;
    bool m_pointerDownInFrame = false;
    bool m_pointerMoved = false;
    QPointF m_pressPosition;
    Qt::MouseButton m_activeButton = Qt::NoButton;
    Qt::MouseButtons m_activeButtons = Qt::NoButton;
    QSize m_frameSize;
    QImage m_frame;
    mutable QMutex m_frameMutex;
};

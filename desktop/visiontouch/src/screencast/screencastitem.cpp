#include "screencastitem.h"

#include <QMouseEvent>
#include <QMutexLocker>
#include <QPainter>
#include <QPointer>
#include <QtMath>

/**
 * @brief 创建投屏画面项并初始化输入/渲染能力。
 * @param parent QQuickItem 父对象。
 *
 * 使用 FramebufferObject 渲染目标可以减少 QQuickPaintedItem 与 Qt Quick 场景混合时的
 * 重绘开销；鼠标事件同时用于兼容原生事件链和 QML MouseArea 显式转发。
 */
ScreenCastItem::ScreenCastItem(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);
    setAcceptHoverEvents(true);
    setAntialiasing(false);
    setRenderTarget(QQuickPaintedItem::FramebufferObject);
}

/**
 * @brief 销毁投屏画面项并解绑当前设备。
 */
ScreenCastItem::~ScreenCastItem()
{
    detachCurrentDevice();
}

/**
 * @brief 获取当前绑定设备序列号。
 * @return 当前设备序列号，未绑定时为空。
 */
QString ScreenCastItem::serial() const
{
    return m_serial;
}

/**
 * @brief 切换当前绑定设备。
 * @param serial 目标设备序列号。
 *
 * 先注销旧设备观察者，再注册新设备观察者，保证同一时刻只接收一个设备的视频帧。
 */
void ScreenCastItem::setSerial(const QString &serial)
{
    if (m_serial == serial) {
        return;
    }

    detachCurrentDevice();
    m_serial = serial;
    emit serialChanged();
    attachToSerial(m_serial);
}

/**
 * @brief 处理 QML 显式转发的指针事件。
 * @param eventType 0 为按下，1 为移动，2 为释放。
 * @param x 指针在组件本地坐标系中的 X 坐标。
 * @param y 指针在组件本地坐标系中的 Y 坐标。
 * @param button 当前事件按钮。
 * @param buttons 当前按下按钮集合。
 * @param modifiers 键盘修饰键集合。
 *
 * 未知事件类型会被忽略并写入运行日志，避免向 Android 下发语义不明的控制包。
 */
void ScreenCastItem::handlePointerEvent(int eventType, qreal x, qreal y, int button, int buttons, int modifiers)
{
    QEvent::Type type = QEvent::None;
    switch (eventType) {
    case 0:
        type = QEvent::MouseButtonPress;
        break;
    case 1:
        type = QEvent::MouseMove;
        break;
    case 2:
        type = QEvent::MouseButtonRelease;
        break;
    default:
        emit controlLogRequested(QStringLiteral("忽略未知指针事件：%1").arg(eventType));
        return;
    }

    forwardPointerEvent(type,
                        QPointF(x, y),
                        static_cast<Qt::MouseButton>(button),
                        static_cast<Qt::MouseButtons>(buttons),
                        static_cast<Qt::KeyboardModifiers>(modifiers));
}

/**
 * @brief 判断当前是否已注册到设备对象。
 * @return true 表示已注册 DeviceObserver。
 */
bool ScreenCastItem::connected() const
{
    return m_connected;
}

/**
 * @brief 绘制当前投屏画面。
 * @param painter Qt 提供的绘制器。
 *
 * 帧缓存受互斥锁保护，绘制前复制一份局部图像，避免 QtScrcpyCore 帧回调线程与渲染线程
 * 同时访问同一 QImage。无帧时显示等待提示。
 */
void ScreenCastItem::paint(QPainter *painter)
{
    painter->fillRect(boundingRect(), QColor(QStringLiteral("#0f172a")));
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

    QImage frameCopy;
    {
        QMutexLocker locker(&m_frameMutex);
        frameCopy = m_frame.copy();
    }

    if (frameCopy.isNull()) {
        painter->setPen(QColor(QStringLiteral("#94a3b8")));
        painter->drawText(boundingRect(), Qt::AlignCenter, QStringLiteral("等待投屏画面"));
        return;
    }

    const QRectF targetRect = currentFrameRect(frameCopy.size());
    painter->drawImage(targetRect, frameCopy);
}

/**
 * @brief 接收并转换 QtScrcpyCore 的 YUV420 视频帧。
 * @param width 视频帧宽度。
 * @param height 视频帧高度。
 * @param dataY Y 平面数据。
 * @param dataU U 平面数据。
 * @param dataV V 平面数据。
 * @param linesizeY Y 平面行跨度。
 * @param linesizeU U 平面行跨度。
 * @param linesizeV V 平面行跨度。
 *
 * QtScrcpyCore 回调提供 YUV420 平面数据，组件在这里转成 RGB888 后缓存。非法尺寸或空指针
 * 会被直接忽略，以保护渲染线程和后续坐标换算逻辑。
 */
void ScreenCastItem::onFrame(int width,
                             int height,
                             uint8_t *dataY,
                             uint8_t *dataU,
                             uint8_t *dataV,
                             int linesizeY,
                             int linesizeU,
                             int linesizeV)
{
    if (width <= 0 || height <= 0 || dataY == nullptr || dataU == nullptr || dataV == nullptr) {
        return;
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
            scanLine[x * 3 + 1] = static_cast<uchar>(clampColor(yy - ((88 * uu + 183 * vv) >> 8)));
            scanLine[x * 3 + 2] = static_cast<uchar>(clampColor(yy + ((454 * uu) >> 8)));
        }
    }

    {
        QMutexLocker locker(&m_frameMutex);
        m_frame = image;
        m_frameSize = QSize(width, height);
    }

    QMetaObject::invokeMethod(this, [this]() { update(); }, Qt::QueuedConnection);
}

/**
 * @brief 处理 QQuickPaintedItem 原生鼠标按下事件。
 * @param event Qt 鼠标事件。
 */
void ScreenCastItem::mousePressEvent(QMouseEvent *event)
{
    forwardMouseEvent(event);
    event->accept();
}

/**
 * @brief 处理 QQuickPaintedItem 原生鼠标移动事件。
 * @param event Qt 鼠标事件。
 */
void ScreenCastItem::mouseMoveEvent(QMouseEvent *event)
{
    forwardMouseEvent(event);
    event->accept();
}

/**
 * @brief 处理 QQuickPaintedItem 原生鼠标释放事件。
 * @param event Qt 鼠标事件。
 */
void ScreenCastItem::mouseReleaseEvent(QMouseEvent *event)
{
    forwardMouseEvent(event);
    event->accept();
}

/**
 * @brief 注册到指定设备的视频帧观察者列表。
 * @param serial 目标设备序列号。
 *
 * 如果设备对象尚不存在，函数静默返回；设备连接成功后 QML 会重新设置 activeSerial 触发绑定。
 */
void ScreenCastItem::attachToSerial(const QString &serial)
{
    if (serial.trimmed().isEmpty()) {
        return;
    }

    QPointer<qsc::IDevice> device = qsc::IDeviceManage::getInstance().getDevice(serial);
    if (!device) {
        return;
    }

    device->registerDeviceObserver(this);
    m_connected = true;
    emit connectedChanged();
}

/**
 * @brief 注销当前设备观察者并清理指针状态。
 *
 * 该函数在切换设备和析构时调用，确保旧设备不会继续向当前组件推送帧。
 */
void ScreenCastItem::detachCurrentDevice()
{
    if (!m_serial.isEmpty()) {
        QPointer<qsc::IDevice> device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (device) {
            device->deRegisterDeviceObserver(this);
        }
    }

    if (m_connected) {
        m_connected = false;
        emit connectedChanged();
    }
    m_pointerDownInFrame = false;
    m_pointerMoved = false;
    m_pressPosition = QPointF();
    m_activeButton = Qt::NoButton;
    m_activeButtons = Qt::NoButton;
}

/**
 * @brief 转发原生鼠标事件到统一指针处理链路。
 * @param event Qt 鼠标事件。
 */
void ScreenCastItem::forwardMouseEvent(QMouseEvent *event)
{
    forwardPointerEvent(event->type(), event->position(), event->button(), event->buttons(), event->modifiers());
}

/**
 * @brief 将组件本地指针事件映射到设备画面坐标并下发。
 * @param eventType Qt 事件类型。
 * @param position 指针在组件本地坐标系中的位置。
 * @param button 当前事件按钮。
 * @param buttons 当前按下按钮集合。
 * @param modifiers 键盘修饰键集合。
 *
 * 该函数负责处理黑边过滤、按下周期状态、拖动识别和 QtScrcpyCore 坐标换算。没有活动设备、
 * 没有设备对象或尚未收到有效帧时不会下发控制事件，并会通过日志解释原因。
 */
void ScreenCastItem::forwardPointerEvent(QEvent::Type eventType,
                                         const QPointF &position,
                                         Qt::MouseButton button,
                                         Qt::MouseButtons buttons,
                                         Qt::KeyboardModifiers modifiers)
{
    if (m_serial.isEmpty()) {
        emit controlLogRequested(QStringLiteral("点击下发失败：当前没有活动设备。"));
        return;
    }

    QPointer<qsc::IDevice> device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        emit controlLogRequested(QStringLiteral("点击下发失败：找不到设备对象，设备：%1").arg(m_serial));
        return;
    }

    QSize frameSize;
    {
        QMutexLocker locker(&m_frameMutex);
        frameSize = m_frameSize;
    }

    if (!frameSize.isValid()) {
        emit controlLogRequested(QStringLiteral("点击下发失败：尚未收到有效画面帧。"));
        return;
    }

    const QRectF frameRect = currentFrameRect(frameSize);
    const bool insideFrame = frameRect.contains(position);
    if (eventType == QEvent::MouseButtonPress) {
        m_pointerDownInFrame = insideFrame;
        m_pointerMoved = false;
        m_pressPosition = position;
        m_activeButton = button == Qt::NoButton ? Qt::LeftButton : button;
        m_activeButtons = buttons | button;
        if (m_activeButtons == Qt::NoButton) {
            m_activeButtons = m_activeButton;
        }
    }
    if (!insideFrame && eventType == QEvent::MouseButtonPress) {
        emit controlLogRequested(QStringLiteral("忽略黑边点击，设备：%1").arg(m_serial));
        return;
    }
    if (!m_pointerDownInFrame && eventType != QEvent::MouseButtonPress) {
        return;
    }

    QPointF mappedPosition = position - frameRect.topLeft();
    mappedPosition.setX(qBound(0.0, mappedPosition.x(), frameRect.width()));
    mappedPosition.setY(qBound(0.0, mappedPosition.y(), frameRect.height()));

    Qt::MouseButton normalizedButton = button;
    Qt::MouseButtons normalizedButtons = buttons;
    if (eventType == QEvent::MouseButtonPress) {
        normalizedButton = m_activeButton;
        normalizedButtons = m_activeButtons;
    } else if (eventType == QEvent::MouseMove) {
        normalizedButton = Qt::NoButton;
        normalizedButtons = m_activeButtons;
        if (QLineF(m_pressPosition, position).length() > 2.0) {
            m_pointerMoved = true;
        }
    } else if (eventType == QEvent::MouseButtonRelease) {
        normalizedButton = m_activeButton == Qt::NoButton ? button : m_activeButton;
        normalizedButtons = Qt::NoButton;
    }

    QMouseEvent mappedEvent(eventType,
                            mappedPosition,
                            mappedPosition,
                            mappedPosition,
                            normalizedButton,
                            normalizedButtons,
                            modifiers);
    device->mouseEvent(&mappedEvent, frameSize, frameRect.size().toSize());

    if (eventType == QEvent::MouseButtonPress || eventType == QEvent::MouseButtonRelease) {
        emit controlLogRequested(QStringLiteral("点击事件已下发，设备：%1，坐标：%2,%3")
                                     .arg(m_serial)
                                     .arg(qRound(mappedPosition.x()))
                                     .arg(qRound(mappedPosition.y())));
    }
    if (eventType == QEvent::MouseButtonRelease) {
        if (m_pointerMoved) {
            const bool swipeForwarded = true;
            Q_UNUSED(swipeForwarded)
            emit controlLogRequested(QStringLiteral("滑动事件已下发，设备：%1，结束坐标：%2,%3")
                                         .arg(m_serial)
                                         .arg(qRound(mappedPosition.x()))
                                         .arg(qRound(mappedPosition.y())));
        }
        m_pointerDownInFrame = false;
        m_pointerMoved = false;
        m_pressPosition = QPointF();
        m_activeButton = Qt::NoButton;
        m_activeButtons = Qt::NoButton;
    }
}

/**
 * @brief 计算视频帧在组件中的等比显示区域。
 * @param frameSize 原始视频帧尺寸。
 * @return 组件本地坐标系中的显示矩形。
 *
 * 返回矩形使用整数像素位置和尺寸，减少缩放绘制手机字体时的半像素模糊。
 */
QRectF ScreenCastItem::currentFrameRect(const QSize &frameSize) const
{
    if (!frameSize.isValid() || width() <= 0 || height() <= 0) {
        return boundingRect();
    }

    const QSize targetSize = frameSize.scaled(QSize(qMax(1, qFloor(width())),
                                                qMax(1, qFloor(height()))),
                                              Qt::KeepAspectRatio);
    return QRectF(qRound((width() - targetSize.width()) / 2.0),
                  qRound((height() - targetSize.height()) / 2.0),
                  targetSize.width(),
                  targetSize.height());
}

/**
 * @brief 裁剪颜色分量到 8 位 RGB 范围。
 * @param value 待裁剪的颜色分量。
 * @return 0 到 255 的有效颜色值。
 */
int ScreenCastItem::clampColor(int value)
{
    return qBound(0, value, 255);
}

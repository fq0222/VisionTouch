#include "screencastitem.h"

#include <QMouseEvent>
#include <QMutexLocker>
#include <QPainter>
#include <QPointer>
#include <QtMath>

ScreenCastItem::ScreenCastItem(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);
    setAcceptHoverEvents(true);
    setAntialiasing(false);
    setRenderTarget(QQuickPaintedItem::FramebufferObject);
}

ScreenCastItem::~ScreenCastItem()
{
    detachCurrentDevice();
}

QString ScreenCastItem::serial() const
{
    return m_serial;
}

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

bool ScreenCastItem::connected() const
{
    return m_connected;
}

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

void ScreenCastItem::mousePressEvent(QMouseEvent *event)
{
    forwardMouseEvent(event);
    event->accept();
}

void ScreenCastItem::mouseMoveEvent(QMouseEvent *event)
{
    forwardMouseEvent(event);
    event->accept();
}

void ScreenCastItem::mouseReleaseEvent(QMouseEvent *event)
{
    forwardMouseEvent(event);
    event->accept();
}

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

void ScreenCastItem::forwardMouseEvent(QMouseEvent *event)
{
    forwardPointerEvent(event->type(), event->position(), event->button(), event->buttons(), event->modifiers());
}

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

int ScreenCastItem::clampColor(int value)
{
    return qBound(0, value, 255);
}

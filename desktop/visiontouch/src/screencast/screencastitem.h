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
    /**
     * @property serial
     * @brief 当前绑定的 QtScrcpyCore 设备序列号。
     *
     * 修改该属性会自动注销旧设备观察者，并尝试注册到新设备。
     */
    Q_PROPERTY(QString serial READ serial WRITE setSerial NOTIFY serialChanged)
    /**
     * @property connected
     * @brief 当前组件是否已注册到设备帧回调。
     *
     * true 仅表示已绑定 QtScrcpyCore 设备观察者，不代表设备画面一定已经收到首帧。
     */
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)

public:
    /**
     * @brief 创建 QML 投屏画面项。
     * @param parent QQuickItem 父对象。
     *
     * 构造时启用鼠标接收和 FBO 渲染目标，以便在 QML 场景中显示实时帧并转发点击。
     */
    explicit ScreenCastItem(QQuickItem *parent = nullptr);
    /**
     * @brief 销毁投屏画面项并注销设备观察者。
     */
    ~ScreenCastItem() override;

    /**
     * @brief 获取当前绑定设备序列号。
     * @return USB 序列号、WiFi ADB 地址或空字符串。
     */
    QString serial() const;
    /**
     * @brief 切换当前绑定设备。
     * @param serial 目标设备序列号。
     *
     * 切换时会先解绑旧设备，再向 QtScrcpyCore 查询并注册新设备观察者。
     */
    void setSerial(const QString &serial);

    /**
     * @brief 判断是否已绑定到设备对象。
     * @return true 表示已注册设备观察者。
     */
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

    /**
     * @brief 绘制当前缓存的设备画面帧。
     * @param painter Qt Quick 提供的绘制器。
     *
     * 无有效帧时绘制等待提示；有帧时按等比缩放后的整数像素区域绘制，减少模糊。
     */
    void paint(QPainter *painter) override;
    /**
     * @brief 接收 QtScrcpyCore 解码后的 YUV420 视频帧。
     * @param width 帧宽度。
     * @param height 帧高度。
     * @param dataY Y 平面数据指针。
     * @param dataU U 平面数据指针。
     * @param dataV V 平面数据指针。
     * @param linesizeY Y 平面行跨度。
     * @param linesizeU U 平面行跨度。
     * @param linesizeV V 平面行跨度。
     *
     * 该回调可能来自 QtScrcpyCore 内部线程，转换结果写入受互斥锁保护的帧缓存，
     * 再通过 queued invocation 回到 QML 渲染线程触发更新。
     */
    void onFrame(int width,
                 int height,
                 uint8_t *dataY,
                 uint8_t *dataU,
                 uint8_t *dataV,
                 int linesizeY,
                 int linesizeU,
                 int linesizeV) override;

signals:
    /**
     * @brief 绑定设备序列号变化信号。
     */
    void serialChanged();
    /**
     * @brief 设备观察者绑定状态变化信号。
     */
    void connectedChanged();
    /**
     * @brief 控制事件或投屏画面项诊断日志。
     * @param message 日志正文。
     */
    void controlLogRequested(const QString &message);

protected:
    /**
     * @brief QWidget 风格鼠标按下事件入口。
     * @param event Qt 鼠标事件。
     *
     * 主要用于兼容 QQuickPaintedItem 自身事件链；当前 QML 页面也会显式调用
     * handlePointerEvent()。
     */
    void mousePressEvent(QMouseEvent *event) override;
    /**
     * @brief QWidget 风格鼠标移动事件入口。
     * @param event Qt 鼠标事件。
     */
    void mouseMoveEvent(QMouseEvent *event) override;
    /**
     * @brief QWidget 风格鼠标释放事件入口。
     * @param event Qt 鼠标事件。
     */
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    /**
     * @brief 向指定设备注册帧观察者。
     * @param serial 目标设备序列号。
     *
     * 如果序列号为空或 QtScrcpyCore 尚未创建设备对象，则静默返回。
     */
    void attachToSerial(const QString &serial);
    /**
     * @brief 从当前设备注销帧观察者并清理指针状态。
     */
    void detachCurrentDevice();
    /**
     * @brief 转发 QQuickPaintedItem 原生鼠标事件。
     * @param event Qt 鼠标事件。
     */
    void forwardMouseEvent(QMouseEvent *event);
    /**
     * @brief 将本地指针事件换算为设备画面坐标并下发。
     * @param eventType Qt 事件类型。
     * @param position 指针在组件本地坐标系中的位置。
     * @param button 当前事件按钮。
     * @param buttons 当前按下按钮集合。
     * @param modifiers 键盘修饰键集合。
     *
     * 该函数负责过滤黑边点击、维护拖动状态，并调用 QtScrcpyCore 的输入注入接口。
     */
    void forwardPointerEvent(QEvent::Type eventType,
                             const QPointF &position,
                             Qt::MouseButton button,
                             Qt::MouseButtons buttons,
                             Qt::KeyboardModifiers modifiers);
    /**
     * @brief 计算设备帧在组件内的等比显示区域。
     * @param frameSize 原始视频帧尺寸。
     * @return 组件本地坐标系中的显示矩形。
     *
     * 返回值会对齐到整数像素，降低缩放绘制导致的文字发虚。
     */
    QRectF currentFrameRect(const QSize &frameSize) const;
    /**
     * @brief 限制 RGB 分量到 8 位颜色范围。
     * @param value 待裁剪颜色分量。
     * @return 0 到 255 范围内的颜色分量。
     */
    static int clampColor(int value);

    ///< 当前绑定的设备序列号。
    QString m_serial;
    ///< 是否已向当前设备注册 DeviceObserver。
    bool m_connected = false;
    ///< 最近一次按下是否发生在有效画面区域内。
    bool m_pointerDownInFrame = false;
    ///< 当前按下周期内指针是否移动超过阈值。
    bool m_pointerMoved = false;
    ///< 最近一次按下位置，用于区分点击和滑动。
    QPointF m_pressPosition;
    ///< 当前按下周期内归一化后的活动按钮。
    Qt::MouseButton m_activeButton = Qt::NoButton;
    ///< 当前按下周期内归一化后的按钮集合。
    Qt::MouseButtons m_activeButtons = Qt::NoButton;
    ///< 最近一帧原始视频尺寸。
    QSize m_frameSize;
    ///< 最近一帧转换后的 RGB 图像。
    QImage m_frame;
    ///< 保护 m_frame 和 m_frameSize 的互斥锁。
    mutable QMutex m_frameMutex;
};

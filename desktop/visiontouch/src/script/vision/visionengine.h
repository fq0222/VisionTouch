#pragma once

#include "../frame/framesnapshotstore.h"
#include "../model/scriptmodels.h"

#include <QColor>
#include <QImage>
#include <QObject>

namespace vt::script {

class OcrWorkerClient;

/**
 * @brief 脚本识别引擎。
 *
 * 当前版本负责 FindPic 模板匹配和 FindMultiColor 多点找色。OCR 客户端先以依赖占位接入，
 * 后续 Task 5 会通过同一入口补全 OCR 识别流程。
 */
class VisionEngine : public QObject
{
    Q_OBJECT

public:
    explicit VisionEngine(OcrWorkerClient *ocrClient, QObject *parent = nullptr);

    /**
     * @brief 根据识别配置分发到具体识别算法。
     * @param snapshot 设备最近一帧图像快照。
     * @param spec 识别步骤配置。
     * @return 识别结果；无效帧或未支持类型返回 found=false。
     *
     * 该入口允许从线程池调用。实现只读取按值快照和识别配置，OCR 客户端内部配置受互斥锁保护。
     */
    virtual RecognitionResult recognize(const FrameSnapshot &snapshot, const RecognitionSpec &spec);
    /**
     * @brief 在图像帧内按模板左上角扫描 FindPic。
     * @param frame 待识别帧。
     * @param spec 包含模板路径、区域、方向和相似度的配置。
     * @return 匹配成功时返回模板左上角和中心点。
     */
    RecognitionResult matchFindPic(const QImage &frame, const RecognitionSpec &spec);
    /**
     * @brief 在图像帧内按锚点和偏移颜色扫描 FindMultiColor。
     * @param frame 待识别帧。
     * @param spec 包含首点颜色、偏移颜色、区域、方向和相似度的配置。
     * @return 匹配成功时返回锚点坐标。
     */
    RecognitionResult matchFindMultiColor(const QImage &frame, const RecognitionSpec &spec);

private:
    static QColor parseColor(const QString &hexColor);
    static bool colorSimilar(const QColor &actual, const QColor &expected, double similarity);
    static QList<QPoint> orderedScanPoints(const QRect &region, int direction);

    OcrWorkerClient *m_ocrClient = nullptr;
};

} // namespace vt::script

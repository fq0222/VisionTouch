#pragma once

#include "../model/scriptmodels.h"

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QString>

namespace vt::script {

/**
 * @brief 通过独立 worker 进程执行 OCR 的线程安全客户端。
 *
 * 每次识别创建独立 QProcess，不在线程间共享进程对象；worker 配置通过互斥锁复制后使用。
 * 启动失败、超时、崩溃、非零退出和 JSON 错误均写入不包含图像内容的中文诊断日志。
 */
class OcrWorkerClient : public QObject
{
    Q_OBJECT

public:
    explicit OcrWorkerClient(QObject *parent = nullptr);

    void setWorkerProgram(const QString &program);
    void setTimeoutMs(int timeoutMs);
    RecognitionResult recognize(const QImage &image, const RecognitionSpec &spec);

private:
    mutable QMutex m_configMutex;
    QString m_workerProgram;
    int m_timeoutMs = 5000;
};

} // namespace vt::script

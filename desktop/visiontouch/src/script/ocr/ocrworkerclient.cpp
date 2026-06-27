#include "ocrworkerclient.h"

#include "../vision/visiondiagnostic.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMutexLocker>
#include <QProcess>
#include <QTemporaryFile>
#include <QDebug>

#include <utility>

namespace vt::script {
namespace {

QString defaultWorkerPath()
{
    const QString relativePath = QStringLiteral("tools/ocr_worker/mock_paddleocr_worker.py");
    if (QFileInfo::exists(relativePath)) {
        return relativePath;
    }

    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 8; ++i) {
        const QString candidate = dir.filePath(relativePath);
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
        if (!dir.cdUp()) {
            break;
        }
    }

    return relativePath;
}

bool isPythonWorker(const QString &program)
{
    return QFileInfo(program).suffix().compare(QStringLiteral("py"), Qt::CaseInsensitive) == 0;
}

RecognitionResult failureResult(RecognitionResult result, const QString &message)
{
    setVisionDiagnostic(result, message);
    qWarning().noquote() << message;
    return result;
}

} // namespace

OcrWorkerClient::OcrWorkerClient(QObject *parent)
    : QObject(parent)
{
}

void OcrWorkerClient::setWorkerProgram(const QString &program)
{
    QMutexLocker locker(&m_configMutex);
    m_workerProgram = program;
}

void OcrWorkerClient::setTimeoutMs(int timeoutMs)
{
    QMutexLocker locker(&m_configMutex);
    m_timeoutMs = qMax(1, timeoutMs);
}

RecognitionResult OcrWorkerClient::recognize(const QImage &image, const RecognitionSpec &spec)
{
    RecognitionResult result;
    result.type = RecognitionType::Ocr;

    if (image.isNull()) {
        return failureResult(std::move(result), QStringLiteral("OCR 输入图像无效，未启动 worker。"));
    }

    QTemporaryFile imageFile(QDir::tempPath() + QStringLiteral("/visiontouch_ocr_XXXXXX.png"));
    if (!imageFile.open()) {
        return failureResult(std::move(result),
                             QStringLiteral("OCR 临时图像创建失败：%1。").arg(imageFile.errorString()));
    }

    if (!image.save(&imageFile, "PNG")) {
        return failureResult(std::move(result),
                             QStringLiteral("OCR 临时图像写入失败：%1。").arg(imageFile.fileName()));
    }

    const QString imagePath = imageFile.fileName();
    imageFile.close();

    QString configuredProgram;
    int timeoutMs = 0;
    {
        QMutexLocker locker(&m_configMutex);
        configuredProgram = m_workerProgram;
        timeoutMs = m_timeoutMs;
    }
    const QString workerProgram = configuredProgram.isEmpty() ? defaultWorkerPath() : configuredProgram;
    QString program = workerProgram;
    QStringList arguments;
    if (isPythonWorker(workerProgram)) {
        program = QStringLiteral("python");
        arguments << workerProgram << imagePath;
    } else {
        arguments << imagePath;
    }

    QProcess process;
    process.start(program, arguments);
    if (!process.waitForStarted(qMin(timeoutMs, 3000))) {
        return failureResult(
            std::move(result),
            QStringLiteral("OCR worker 启动失败，worker：%1，程序：%2，错误：%3。")
                .arg(workerProgram, program, process.errorString()));
    }

    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished();
        return failureResult(
            std::move(result),
            QStringLiteral("OCR worker 执行超时，worker：%1，超时：%2ms，退出状态：%3。")
                .arg(workerProgram)
                .arg(timeoutMs)
                .arg(static_cast<int>(process.exitStatus())));
    }

    if (process.exitStatus() == QProcess::CrashExit) {
        return failureResult(
            std::move(result),
            QStringLiteral("OCR worker 异常崩溃，worker：%1，退出码：%2，进程错误：%3。")
                .arg(workerProgram)
                .arg(process.exitCode())
                .arg(process.errorString()));
    }
    if (process.exitCode() != 0) {
        return failureResult(
            std::move(result),
            QStringLiteral("OCR worker 非零退出，worker：%1，退出码：%2，退出状态：%3。")
                .arg(workerProgram)
                .arg(process.exitCode())
                .arg(static_cast<int>(process.exitStatus())));
    }

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(process.readAllStandardOutput(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return failureResult(
            std::move(result),
            QStringLiteral("OCR worker JSON 解析失败，worker：%1，错误：%2，偏移：%3。")
                .arg(workerProgram)
                .arg(error.errorString())
                .arg(error.offset));
    }

    const QJsonObject object = document.object();
    result.text = object.value(QStringLiteral("text")).toString();
    result.score = object.value(QStringLiteral("score")).toDouble();
    result.raw = object;
    result.found = result.score >= spec.minConfidence
        && (spec.contains.isEmpty() || result.text.contains(spec.contains));

    return result;
}

} // namespace vt::script

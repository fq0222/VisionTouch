#pragma once

#include "../model/scriptmodels.h"

namespace vt::script {

inline constexpr auto VisionDiagnosticKey = "_visionRuntimeError";

/**
 * @brief 将识别环境故障写入识别结果的内部诊断字段。
 * @param result 待补充诊断的识别结果。
 * @param message 可展示给用户且不含敏感数据的中文故障说明。
 *
 * 诊断字段不改变 found 语义；上层可据此区分“画面中未识别到目标”和
 * “OCR worker 无法正常执行”。
 */
inline void setVisionDiagnostic(RecognitionResult &result, const QString &message)
{
    result.raw.insert(QString::fromLatin1(VisionDiagnosticKey), message);
}

/**
 * @brief 读取识别结果中的环境故障说明。
 * @param result 识别引擎返回的结果。
 * @return 无环境故障时返回空字符串。
 */
inline QString visionDiagnostic(const RecognitionResult &result)
{
    return result.raw.value(QString::fromLatin1(VisionDiagnosticKey)).toString();
}

} // namespace vt::script

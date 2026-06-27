#include "scriptmodels.h"

namespace vt::script {

QString recognitionTypeName(RecognitionType type)
{
    switch (type) {
    case RecognitionType::FindPic:
        return QStringLiteral("findPic");
    case RecognitionType::FindMultiColor:
        return QStringLiteral("findMultiColor");
    case RecognitionType::Ocr:
        return QStringLiteral("ocr");
    case RecognitionType::None:
        return QStringLiteral("none");
    }
    return QStringLiteral("none");
}

QString taskStateName(TaskState state)
{
    switch (state) {
    case TaskState::Idle:
        return QStringLiteral("idle");
    case TaskState::Running:
        return QStringLiteral("running");
    case TaskState::Paused:
        return QStringLiteral("paused");
    case TaskState::WaitingManual:
        return QStringLiteral("waitingManual");
    case TaskState::Completed:
        return QStringLiteral("completed");
    case TaskState::Failed:
        return QStringLiteral("failed");
    }
    return QStringLiteral("failed");
}

} // namespace vt::script

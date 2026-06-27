param(
    [string]$ProjectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
)

$ErrorActionPreference = 'Stop'

function Read-Utf8File {
    param([Parameter(Mandatory = $true)][string]$Path)
    return Get-Content -LiteralPath (Join-Path $ProjectRoot $Path) -Raw -Encoding UTF8
}

function Assert-Contains {
    param(
        [Parameter(Mandatory = $true)][string]$Text,
        [Parameter(Mandatory = $true)][string]$Pattern,
        [Parameter(Mandatory = $true)][string]$Message
    )
    if ($Text -notmatch $Pattern) {
        throw $Message
    }
}

function Assert-PathExists {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Message
    )
    if (-not (Test-Path -LiteralPath (Join-Path $ProjectRoot $Path))) {
        throw $Message
    }
}

$desktopCmake = Read-Utf8File 'desktop\visiontouch\CMakeLists.txt'
$mainCpp = Read-Utf8File 'desktop\visiontouch\src\main.cpp'
$mainQml = Read-Utf8File 'desktop\visiontouch\qml\Main.qml'

Assert-PathExists 'desktop\visiontouch\src\script\model\scriptmodels.h' 'Missing script model header.'
Assert-PathExists 'desktop\visiontouch\src\script\model\scriptjsonloader.h' 'Missing script JSON loader.'
Assert-PathExists 'desktop\visiontouch\src\script\frame\framesnapshotstore.h' 'Missing frame snapshot store.'
Assert-PathExists 'desktop\visiontouch\src\script\frame\multideviceframecollector.h' 'Missing multi-device frame collector.'
Assert-PathExists 'desktop\visiontouch\src\script\vision\visionengine.h' 'Missing vision engine.'
Assert-PathExists 'desktop\visiontouch\src\script\ocr\ocrworkerclient.h' 'Missing OCR worker client.'
Assert-PathExists 'desktop\visiontouch\src\script\action\actionrouter.h' 'Missing action router.'
Assert-PathExists 'desktop\visiontouch\src\script\runtime\deviceruntime.h' 'Missing device runtime.'
Assert-PathExists 'desktop\visiontouch\src\script\runtime\teameventbus.h' 'Missing team event bus.'
Assert-PathExists 'desktop\visiontouch\src\script\runtime\teamruntime.h' 'Missing team runtime.'
Assert-PathExists 'desktop\visiontouch\src\script\catalog\taskcatalog.h' 'Missing task catalog.'
Assert-PathExists 'desktop\visiontouch\src\script\gamescriptcontroller.h' 'Missing game script controller.'
Assert-PathExists 'tools\ocr_worker\mock_paddleocr_worker.py' 'Missing OCR mock worker.'
Assert-PathExists 'scripts\梦幻西游\抓鬼_队长.json' 'Missing leader script sample.'
Assert-PathExists 'scripts\梦幻西游\战斗辅助_队员.json' 'Missing member script sample.'
Assert-PathExists 'teams\梦幻西游\五开抓鬼.json' 'Missing team configuration sample.'

Assert-Contains $desktopCmake 'script/model/scriptmodels\.cpp' 'CMake must compile script models.'
Assert-Contains $desktopCmake 'script/model/scriptjsonloader\.cpp' 'CMake must compile JSON loader.'
Assert-Contains $desktopCmake 'script/frame/framesnapshotstore\.cpp' 'CMake must compile frame snapshot store.'
Assert-Contains $desktopCmake 'script/frame/multideviceframecollector\.cpp' 'CMake must compile multi-device frame collector.'
Assert-Contains $desktopCmake 'script/vision/visionengine\.cpp' 'CMake must compile vision engine.'
Assert-Contains $desktopCmake 'script/ocr/ocrworkerclient\.cpp' 'CMake must compile OCR client.'
Assert-Contains $desktopCmake 'script/action/actionrouter\.cpp' 'CMake must compile action router.'
Assert-Contains $desktopCmake 'script/runtime/deviceruntime\.cpp' 'CMake must compile device runtime.'
Assert-Contains $desktopCmake 'script/runtime/teameventbus\.cpp' 'CMake must compile team event bus.'
Assert-Contains $desktopCmake 'script/runtime/teamruntime\.cpp' 'CMake must compile team runtime.'
Assert-Contains $desktopCmake 'script/catalog/taskcatalog\.cpp' 'CMake must compile task catalog.'
Assert-Contains $desktopCmake 'script/gamescriptcontroller\.cpp' 'CMake must compile game script controller.'
Assert-Contains $mainCpp 'qmlRegisterType<GameScriptController>' 'main.cpp must register GameScriptController.'
Assert-Contains $mainQml 'GameScriptController' 'QML must instantiate GameScriptController.'
Assert-Contains $mainQml '脚本控制' 'QML must expose a script control panel.'
Assert-Contains $mainQml '角色状态' 'QML must expose role state text.'
Assert-Contains $mainQml 'deviceStatusText' 'QML must expose per-device runtime status.'
Assert-Contains $mainQml 'connectedSerials' 'QML must synchronize all connected device serials.'
Assert-Contains $mainQml 'taskOptions' 'QML must expose discovered task plans.'
Assert-Contains $mainQml 'selectedTaskIndex' 'QML must synchronize the selected task plan.'
Assert-Contains $mainQml 'selectedTaskSummary' 'QML must preview the selected task members.'
Assert-Contains $mainQml 'currentTaskName' 'QML must show the loaded task name.'
Assert-Contains $mainQml 'loadSelectedTask' 'QML must load the selected task plan.'
Assert-Contains $mainQml 'refreshTaskOptions' 'QML must refresh discovered task plans.'
Assert-Contains $mainQml 'taskLoaded' 'QML must guard runtime actions until a task is loaded.'

$models = Read-Utf8File 'desktop\visiontouch\src\script\model\scriptmodels.h'
$loader = Read-Utf8File 'desktop\visiontouch\src\script\model\scriptjsonloader.cpp'
$vision = Read-Utf8File 'desktop\visiontouch\src\script\vision\visionengine.cpp'
$runtime = Read-Utf8File 'desktop\visiontouch\src\script\runtime\deviceruntime.cpp'
$events = Read-Utf8File 'desktop\visiontouch\src\script\runtime\teameventbus.cpp'
$screenCastController = Read-Utf8File 'desktop\visiontouch\src\screencast\screencastcontroller.h'
$gameScriptController = Read-Utf8File 'desktop\visiontouch\src\script\gamescriptcontroller.h'

Assert-Contains $models 'FindPic' 'Models must include FindPic recognition type.'
Assert-Contains $models 'FindMultiColor' 'Models must include FindMultiColor recognition type.'
Assert-Contains $models 'Ocr' 'Models must include OCR recognition type.'
Assert-Contains $models 'manualIntervention' 'Models must include manual intervention failure behavior.'
Assert-Contains $loader 'offsetColorText' 'Loader must accept key-wizard compatible multi-color text.'
Assert-Contains $loader 'normalizeSimilarity' 'Loader must normalize similarity values.'
Assert-Contains $vision 'matchFindPic' 'VisionEngine must implement FindPic.'
Assert-Contains $vision 'matchFindMultiColor' 'VisionEngine must implement FindMultiColor.'
Assert-Contains $runtime 'retryAttempt' 'DeviceRuntime must retry a failed step once.'
Assert-Contains $runtime 'waitingManual' 'DeviceRuntime must enter waitingManual after repeated failure.'
Assert-Contains $events 'leaderEnteredBattle' 'TeamEventBus must include leaderEnteredBattle event.'
Assert-Contains $events 'waitingManual' 'TeamEventBus must include waitingManual event.'
Assert-Contains $screenCastController 'connectedSerials' 'ScreenCastController must expose every connected mirror.'
Assert-Contains $gameScriptController 'deviceStatusText' 'GameScriptController must expose per-device runtime status.'

Write-Host 'Game script framework structure check passed.'

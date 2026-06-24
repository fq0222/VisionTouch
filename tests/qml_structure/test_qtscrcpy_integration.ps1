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

function Assert-NotContains {
    param(
        [Parameter(Mandatory = $true)][string]$Text,
        [Parameter(Mandatory = $true)][string]$Pattern,
        [Parameter(Mandatory = $true)][string]$Message
    )

    if ($Text -match $Pattern) {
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

$rootCmake = Read-Utf8File 'CMakeLists.txt'
$desktopCmake = Read-Utf8File 'desktop\visiontouch\CMakeLists.txt'
$mainCpp = Read-Utf8File 'desktop\visiontouch\src\main.cpp'
$mainQml = Read-Utf8File 'desktop\visiontouch\qml\Main.qml'
$screenCastControllerCpp = Read-Utf8File 'desktop\visiontouch\src\screencast\screencastcontroller.cpp'
$screenCastControllerH = Read-Utf8File 'desktop\visiontouch\src\screencast\screencastcontroller.h'
$screenCastItemH = Read-Utf8File 'desktop\visiontouch\src\screencast\screencastitem.h'
$screenCastItemCpp = Read-Utf8File 'desktop\visiontouch\src\screencast\screencastitem.cpp'
$inputConvertNormalCpp = Read-Utf8File 'third_party\QtScrcpy\QtScrcpy\QtScrcpyCore\src\device\controller\inputconvert\inputconvertnormal.cpp'
$qtScrcpyControllerCpp = Read-Utf8File 'third_party\QtScrcpy\QtScrcpy\QtScrcpyCore\src\device\controller\controller.cpp'

Assert-PathExists 'third_party\QtScrcpy\VISIONTOUCH_VENDOR.md' 'Missing QtScrcpy vendor record.'
Assert-PathExists 'third_party\QtScrcpy\QtScrcpy\QtScrcpyCore\include\QtScrcpyCore.h' 'Missing QtScrcpyCore source.'
Assert-PathExists 'desktop\visiontouch\CMakeLists.txt' 'Desktop application directory must be named after the repository.'
Assert-Contains $rootCmake 'third_party' 'Root CMake has not integrated third_party.'
Assert-Contains $rootCmake 'desktop/visiontouch' 'Root CMake must include the VisionTouch desktop application directory.'
Assert-NotContains $rootCmake 'desktop/qt-demo' 'Root CMake must not include the old qt-demo directory.'
Assert-Contains $desktopCmake 'qt_add_executable\(VisionTouch' 'Desktop executable target must use the repository name.'
Assert-Contains $desktopCmake 'URI VisionTouch' 'QML module URI must use the repository name.'
Assert-NotContains $desktopCmake 'VisionTouchQtDemo' 'Desktop CMake must not use the old demo target name.'
Assert-NotContains $desktopCmake 'VisionTouchDemo' 'Desktop CMake must not use the old demo module name.'
Assert-Contains $desktopCmake 'QtScrcpyCore' 'Desktop target does not link QtScrcpyCore.'
Assert-Contains $desktopCmake 'screencastcontroller\.cpp' 'Desktop target does not compile ScreenCastController.'
Assert-Contains $desktopCmake 'screencastitem\.cpp' 'Desktop target does not compile ScreenCastItem.'
Assert-Contains $mainCpp 'qmlRegisterType<ScreenCastItem>' 'main.cpp does not register ScreenCastItem.'
Assert-Contains $mainCpp 'qmlRegisterType<ScreenCastController>' 'main.cpp does not register ScreenCastController.'
Assert-Contains $mainCpp 'setApplicationName\(QStringLiteral\("VisionTouch"\)\)' 'Application name must use the repository name.'
Assert-Contains $mainCpp 'loadFromModule\("VisionTouch", "Main"\)' 'main.cpp must load the VisionTouch QML module.'
Assert-NotContains $mainCpp 'VisionTouch Qt Demo' 'main.cpp must not use the old demo application name.'
Assert-NotContains $mainCpp 'VisionTouchDemo' 'main.cpp must not load the old demo QML module.'
Assert-Contains $mainQml 'ScreenCastItem' 'QML does not use the screencast item.'
Assert-Contains $mainQml 'phoneConfigModel' 'QML must keep five phone screencast configuration slots.'
Assert-Contains $mainQml 'phoneConfigTabs' 'QML must expose phone configuration tabs next to the screencast settings title.'
Assert-Contains $mainQml 'currentPhoneIndex' 'QML must track the currently selected phone configuration.'
Assert-Contains $mainQml 'title:\s*".*5"' 'QML must provide five phone configuration tabs.'
Assert-Contains $mainQml 'syncCurrentConfigFromController' 'QML must save controller settings back to the active phone configuration.'
Assert-Contains $mainQml 'applyPhoneConfig' 'QML must apply the selected phone configuration to the shared ScreenCastController.'
Assert-Contains $mainQml 'castView\.serial = screenCastController\.activeSerial' 'The visible screencast item must keep showing only the selected active serial.'
Assert-Contains $mainQml 'GridLayout\s*\{' 'QML does not use the 2x2 grid layout.'
Assert-Contains $mainQml 'columns:\s*2' 'QML grid must use two columns.'
Assert-Contains $mainQml 'USB' 'QML is missing the USB connect entry.'
Assert-Contains $mainQml 'WiFi' 'QML is missing the WiFi connect entry.'
Assert-Contains $mainQml 'resolutionCombo' 'QML is missing the resolution setting.'
Assert-Contains $mainQml 'reservedPanel' 'QML is missing reserved feature placeholders.'
Assert-Contains $mainQml 'MouseArea\s*\{' 'QML screencast area must capture pointer input explicitly.'
Assert-Contains $mainQml 'handlePointerEvent' 'QML pointer input must be forwarded to ScreenCastItem.'
Assert-Contains $mainQml 'mouse\.buttons\s*===\s*Qt\.NoButton' 'QML hover movement must not be forwarded as touch input.'
Assert-Contains $mainQml 'castOrientationMenu' 'QML screencast area must provide a right-click orientation menu.'
Assert-Contains $mainQml 'setPortraitOrientation' 'QML orientation menu must call portrait orientation action.'
Assert-Contains $mainQml 'setLandscapeOrientation' 'QML orientation menu must call landscape orientation action.'
Assert-Contains $mainQml 'captureOrientation === 270' 'QML landscape menu state must use counterclockwise 90-degree orientation.'
Assert-NotContains $mainQml 'captureOrientation === 90' 'QML landscape menu state must not use clockwise 90-degree orientation.'
Assert-Contains $mainQml 'logTextArea' 'QML log view must use a copyable text area.'
Assert-Contains $mainQml 'selectByMouse:\s*true' 'QML log view must support mouse selection.'
Assert-Contains $mainQml 'persistentSelection:\s*true' 'QML log view must keep selected text available for copy.'
Assert-Contains $mainQml 'logContextMenu' 'QML log view must provide a right-click copy menu.'
Assert-Contains $mainQml 'logTextArea\.copy\(\)' 'QML log view must copy the selected log text.'
Assert-Contains $mainQml 'cursorPosition\s*=\s*length' 'QML log view must keep focus at latest log entry.'
Assert-Contains $screenCastControllerCpp 'yyyy/M/d H:mm:ss' 'Logs must include timestamps like 2026/6/23 20:34:05.'
Assert-Contains $screenCastControllerCpp 'qInstallMessageHandler' 'ScreenCastController must capture QtScrcpyCore control channel logs.'
Assert-Contains $screenCastControllerCpp 'AdbProcessImpl::out:' 'ScreenCastController must forward scrcpy server stdout to the UI log.'
Assert-Contains $screenCastControllerCpp 'AdbProcessImpl::error:' 'ScreenCastController must forward scrcpy server stderr to the UI log.'
Assert-Contains $screenCastControllerCpp 'logLevel = QStringLiteral\("verbose"\)' 'ScreenCastController must start scrcpy-server with verbose logs while diagnosing control input.'
Assert-Contains $screenCastControllerCpp 'INJECT_EVENTS' 'ScreenCastController must detect Android input injection permission failures.'
Assert-Contains $screenCastControllerCpp 'USB debugging \(Security Settings\)' 'ScreenCastController must show the actionable Android security debugging setting.'
Assert-Contains $screenCastControllerH 'captureOrientation' 'ScreenCastController must expose current capture orientation.'
Assert-Contains $screenCastControllerH 'setPortraitOrientation' 'ScreenCastController must expose portrait orientation action.'
Assert-Contains $screenCastControllerH 'setLandscapeOrientation' 'ScreenCastController must expose landscape orientation action.'
Assert-Contains $screenCastControllerCpp 'restartMirrorForOrientation' 'ScreenCastController must restart active mirroring after orientation changes.'
Assert-Contains $screenCastControllerCpp 'setCaptureOrientation\(270' 'Landscape orientation must use counterclockwise 90-degree capture orientation.'
Assert-NotContains $screenCastControllerCpp 'setCaptureOrientation\(90' 'Landscape orientation must not use clockwise 90-degree capture orientation.'
Assert-Contains $screenCastControllerCpp 'isWifiSerial\(serial\)' 'USB connection must not reuse a selected WiFi ADB serial.'
Assert-Contains $screenCastControllerCpp 'USB.*WiFi ADB' 'USB connection should log when it ignores a WiFi ADB serial.'
Assert-Contains $screenCastControllerH 'selectedUsbSerialForAdb' 'USB-only ADB actions must share a helper that rejects WiFi ADB serials.'
Assert-Contains $screenCastControllerCpp 'selectedUsbSerialForAdb\(QStringLiteral\(".*WiFi IP"\)\)' 'Get WiFi IP must run through a USB serial.'
Assert-Contains $screenCastControllerCpp 'selectedUsbSerialForAdb\(QStringLiteral\(".*adbd"\)\)' 'Start adbd must run through a USB serial.'
Assert-Contains $screenCastControllerCpp 'getStdOut\(\)\.trimmed\(\)' 'WiFi ADB connect must inspect adb connect stdout.'
Assert-Contains $screenCastControllerCpp 'WiFi ADB.*connectText' 'WiFi ADB connect failure must stop before starting mirroring.'
Assert-Contains $screenCastControllerCpp 'connected to' 'WiFi ADB connect should only continue after adb reports a connected device.'
Assert-Contains $screenCastControllerCpp 'captureOrientationLock = 1' 'ScreenCastController must lock scrcpy capture orientation for portrait/landscape modes.'
Assert-Contains $screenCastControllerCpp 'captureOrientation = m_captureOrientation' 'ScreenCastController must pass selected orientation to QtScrcpyCore.'
Assert-Contains $screenCastControllerCpp 'useReverse = !isWifiSerial\(serial\)' 'WiFi ADB mirroring must use forward mode instead of reverse mode.'
Assert-Contains $screenCastItemH 'handlePointerEvent' 'ScreenCastItem must expose a QML pointer forwarding method.'
Assert-Contains $screenCastItemH 'm_activeButtons' 'ScreenCastItem must normalize QML pointer button state for QtScrcpyCore.'
Assert-Contains $screenCastItemCpp 'm_activeButtons = buttons \\| button' 'Pointer press must keep the active button state.'
Assert-Contains $screenCastItemCpp 'swipeForwarded' 'ScreenCastItem must report swipe forwarding in logs.'
Assert-Contains $inputConvertNormalCpp 'POINTER_ID_GENERIC_FINGER' 'Normal touch control must stay aligned with QtScrcpy upstream pointer id semantics.'
Assert-Contains $inputConvertNormalCpp 'convertMouseButton\(from->button\(\)\)' 'Normal touch control must keep upstream action button conversion.'
Assert-Contains $inputConvertNormalCpp 'touch packet' 'Normal touch control must log final touch packet fields.'
Assert-Contains $inputConvertNormalCpp 'AMOTION_EVENT_ACTION_UP == action' 'Touch move events must keep pressed pressure until release.'
Assert-Contains $inputConvertNormalCpp '0\.0f : 1\.0f' 'Touch move events must keep pressed pressure until release.'
Assert-Contains $qtScrcpyControllerCpp '\[QtScrcpyCore\]' 'QtScrcpyCore must log control packet write results.'

Write-Host 'QtScrcpy integration structure check passed.'

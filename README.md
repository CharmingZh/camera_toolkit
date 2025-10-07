# camera_toolkit
通用相机访问基础设施。

Project: AlviumControllerQt (Qt 6 + Vimba X C++ API)
说明
- 这是一个“通用 GenICam 参数面板 + 取流显示”的 Qt Widgets 程序，并额外提供手动调焦辅助工具 **FocusTuner**。
- 通过 Vimba X SDK 的 C++ 封装访问 USB3 Vision 相机（Alvium 1800 U 系列）。
- 特点：**自动枚举全部可调参数**（整数/浮点/枚举/布尔/命令/字符串），无需手写每个特性名。
- 支持：取流/停止、ROI、像素格式、曝光/增益、帧率、触发模式、白平衡、保存快照、录像（MJPG/FFmpeg 外部管道可选）、实时对焦评分与指导。
- 若你使用老版 Vimba（非 Vimba X），可将 `#define USE_VIMBAX 1` 改为 0，然后替换对应包含与 API（留有 TODO）。
- 运行前**务必**安装并配置 Allied Vision Vimba X（含 GenTL Producer），并在 CMake 中设置 `VIMBAX_SDK_DIR`。

## 构建与运行

1. 安装依赖：
	- Qt 6（组件至少包含 Widgets 与 MSVC 对应的二进制包）。
	- Allied Vision Vimba X SDK，并记下安装根目录（缺省为 `C:/Program Files/Allied Vision/Vimba X`）。
2. 准备环境变量 / CMake 变量：确保 `VIMBAX_SDK_DIR` 指向 Vimba X SDK 根目录。

### Windows（PowerShell）

如果使用 vcpkg（推荐，仓库根目录已提供 `vcpkg.json`），可按下列步骤：

```powershell
$env:VIMBAX_SDK_DIR = "C:/Program Files/Allied Vision/Vimba X"

cmake -S . -B build -G "Visual Studio 17 2022" `
	-DVIMBAX_SDK_DIR="$env:VIMBAX_SDK_DIR" `
	-DCMAKE_TOOLCHAIN_FILE="D:/vcpkg/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
cmake --build build --config Release --target FocusTuner

# 运行主控制程序
& "build/Release/AlviumControllerQt.exe"

# 运行调焦辅助程序
& "build/Release/FocusTuner.exe"
```

> 如需通过 vcpkg 安装 Qt：
> ```powershell
> git clone https://github.com/microsoft/vcpkg.git C:/vcpkg
> & "C:/vcpkg/bootstrap-vcpkg.bat"
> & "C:/vcpkg/vcpkg.exe" integrate install
> & "C:/vcpkg/vcpkg.exe" install --triplet x64-windows
> ```
> 其中最后一条会读取 `vcpkg.json` 自动拉取 `qtbase` 等依赖。

> 如果使用 Ninja，请选用 `-G "Ninja"` 并在 `cmake --build` 时省略 `--config`。

#### 完整编译命令速查

将以上命令整理为单段脚本，方便复制粘贴：

```powershell
$env:VIMBAX_SDK_DIR = "C:/Program Files/Allied Vision/Vimba X"
$toolchain = "D:/vcpkg/scripts/buildsystems/vcpkg.cmake"  # 如路径不同请调整

if (Test-Path $toolchain) {
	cmake -S . -B build -G "Visual Studio 17 2022" `
		-DVIMBAX_SDK_DIR="$env:VIMBAX_SDK_DIR" `
		-DCMAKE_TOOLCHAIN_FILE="$toolchain"
} else {
	Write-Warning "未找到 $toolchain，改为使用系统已安装的 Qt。"
	$qtPrefix = "C:/Qt/6.7.2/msvc2019_64"  # 按实际 Qt 安装目录调整

	cmake -S . -B build -G "Visual Studio 17 2022" `
		-DVIMBAX_SDK_DIR="$env:VIMBAX_SDK_DIR" `
		-DCMAKE_TOOLCHAIN_FILE="" `
		-DQt6_DIR="$qtPrefix/lib/cmake/Qt6"
}

cmake --build build --config Release --target ALL_BUILD
cmake --build build --config Release --target FocusTuner

# 如需调试版本
cmake --build build --config Debug --target ALL_BUILD

# 运行应用
& "build/Release/AlviumControllerQt.exe"
& "build/Release/FocusTuner.exe"
```

> 若想部署 Qt 运行时，可在构建后调用：
> ```powershell
> & "${env:QT_DEV_BIN}\windeployqt.exe" "build/Release/AlviumControllerQt.exe"
> & "${env:QT_DEV_BIN}\windeployqt.exe" "build/Release/FocusTuner.exe"
> ```

运行程序后：

1. 选择工具栏上的“打开相机”，程序会自动枚举第一个已连接的 Vimba 相机并建立连接。
2. 点击“开始取流”即可开始抓取图像；帧率与带宽会显示在窗口状态栏。
3. 右侧的参数面板会自动构建所有可读写的 GenICam 特性，可以实时调整；命令型特性以按钮形式呈现。
4. “保存快照”会将当前显示图像保存为 PNG 文件。
5. 需要停止时点击“停止取流”，结束后记得“关闭相机”。

FocusTuner：

1. 在同一套硬件配置下运行 `FocusTuner.exe`，连接相机并开始取流后，框选 ROI 以评估对焦。
2. 实时查看 Laplacian/Tenengrad 等指标与综合评分，根据提示调整焦距与光圈。
3. 可使用“标记最佳”记录当前峰值评分，完成后锁定镜头。
4. 若标定靶为实心圆或圆点阵，请确保 ROI 覆盖完整的圆周边缘；新增加的高频能量与方向均衡提示会帮助判断圆边缘是否清晰、覆盖是否充分。

```
目录结构（单文件清单下方分别给出完整源码）：
├─ CMakeLists.txt
├─ main.cpp
├─ src/
│   ├─ CameraWindow.h / .cpp
│   ├─ VimbaController.h / .cpp
│   ├─ FeaturePanel.h / .cpp # GenICam 自动表单工厂
│   ├─ ImageView.h / .cpp # 实时显示 + ROI 交互层
│   └─ Utils.h / .cpp
└─ third_party/
└─ (可选) img_convert.h/.cpp # 简单 Bayer/Mono → QImage 转换（也可用 VmbImageTransform）
```
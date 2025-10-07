cmake_minimum_required(VERSION 3.20)
project(AlviumControllerQt LANGUAGES CXX)


set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)


# === Qt ===
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(OpenCV CONFIG REQUIRED COMPONENTS core imgproc)


# === Vimba X SDK ===
# 手动设置 SDK 根目录，例如：-DVIMBAX_SDK_DIR=C:/Program Files/Allied Vision/Vimba X
if(NOT DEFINED VIMBAX_SDK_DIR)
message(FATAL_ERROR "Please set VIMBAX_SDK_DIR to your Vimba X SDK root.")
endif()


# 头文件与库（Windows/MSVC 路径示例；Linux/Mac 请按安装位置调整）
set(VIMBAX_INCLUDE
${VIMBAX_SDK_DIR}/api/include
${VIMBAX_SDK_DIR}/api/include/VmbCPP
${VIMBAX_SDK_DIR}/api/include/VmbImageTransform
)


# 库目录（根据平台选择 Debug/Release 子目录）
if(WIN32)
set(VIMBAX_LIB_DIR ${VIMBAX_SDK_DIR}/api/lib)
if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND EXISTS "${VIMBAX_SDK_DIR}/api/lib/Win64")
set(VIMBAX_LIB_DIR ${VIMBAX_SDK_DIR}/api/lib/Win64)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4 AND EXISTS "${VIMBAX_SDK_DIR}/api/lib/Win32")
set(VIMBAX_LIB_DIR ${VIMBAX_SDK_DIR}/api/lib/Win32)
endif()
elseif(APPLE)
set(VIMBAX_LIB_DIR ${VIMBAX_SDK_DIR}/api/lib/MacOSX)
else()
set(VIMBAX_LIB_DIR ${VIMBAX_SDK_DIR}/api/lib/Linux64)
endif()


add_library(camera_core STATIC
	src/FeaturePanel.cpp
	src/ImageView.cpp
	src/StatusDashboard.cpp
	src/Utils.cpp
	src/VimbaController.cpp
)

target_include_directories(camera_core
	PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}/src
		${VIMBAX_INCLUDE}
)

target_link_directories(camera_core PUBLIC ${VIMBAX_LIB_DIR})

target_link_libraries(camera_core
	PUBLIC
		Qt6::Widgets
		VmbCPP
		VmbC
		VmbImageTransform
)


add_executable(${PROJECT_NAME}
	main.cpp
	src/CameraWindow.cpp
	resources/resources.qrc
)

target_link_libraries(${PROJECT_NAME} PRIVATE camera_core)


add_executable(FocusTuner
	focus_main.cpp
	src/focus/FocusAssistWindow.cpp
	src/focus/FocusEvaluator.cpp
	resources/resources.qrc
)

target_include_directories(FocusTuner PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(FocusTuner
	PRIVATE
		camera_core
		Qt6::Widgets
		opencv_core
		opencv_imgproc
)


add_executable(ExportCameraFeatures
	tools/ExportCameraFeatures.cpp
)

target_include_directories(ExportCameraFeatures PRIVATE ${VIMBAX_INCLUDE})
target_link_directories(ExportCameraFeatures PRIVATE ${VIMBAX_LIB_DIR})

target_link_libraries(ExportCameraFeatures
	PRIVATE
		VmbCPP
		VmbC
		VmbImageTransform
)


if(WIN32)
	file(GLOB VIMBAX_RUNTIME_DLLS "${VIMBAX_SDK_DIR}/api/bin/*.dll")
	foreach(_target ${PROJECT_NAME} FocusTuner ExportCameraFeatures)
		foreach(dll ${VIMBAX_RUNTIME_DLLS})
			add_custom_command(TARGET ${_target} POST_BUILD
				COMMAND ${CMAKE_COMMAND} -E copy_if_different
					"${dll}"
					"$<TARGET_FILE_DIR:${_target}>")
		endforeach()
	endforeach()

	if(NOT DEFINED VCPKG_TARGET_TRIPLET)
		if(CMAKE_SIZEOF_VOID_P EQUAL 8)
			set(VCPKG_TARGET_TRIPLET x64-windows)
		else()
			set(VCPKG_TARGET_TRIPLET x86-windows)
		endif()
	endif()

	set(_qt_deploy_hints)
	if(DEFINED ENV{VCPKG_ROOT})
		list(APPEND _qt_deploy_hints "$ENV{VCPKG_ROOT}/installed/${VCPKG_TARGET_TRIPLET}/tools/Qt6/bin")
	endif()
	list(APPEND _qt_deploy_hints "${CMAKE_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/tools/Qt6/bin")

	find_program(QT_WINDEPLOYQT_EXECUTABLE windeployqt HINTS ${_qt_deploy_hints})
	if(NOT QT_WINDEPLOYQT_EXECUTABLE)
		find_program(QT_WINDEPLOYQT_EXECUTABLE windeployqt)
	endif()

	if(QT_WINDEPLOYQT_EXECUTABLE)
		foreach(_qt_target ${PROJECT_NAME} FocusTuner)
			add_custom_command(TARGET ${_qt_target} POST_BUILD
				COMMAND "${QT_WINDEPLOYQT_EXECUTABLE}"
					$<$<CONFIG:Debug>:--debug>
					$<$<NOT:$<CONFIG:Debug>>:--release>
					--no-compiler-runtime
					--no-translations
					--dir "$<TARGET_FILE_DIR:${_qt_target}>"
					"$<TARGET_FILE:${_qt_target}>"
				COMMENT "Deploying Qt runtime with windeployqt for ${_qt_target}")
		endforeach()
	else()
		message(WARNING "windeployqt not found; Qt runtime dependencies will not be copied automatically.")
	endif()
endif()
cmake_minimum_required(VERSION 3.26)
project(Ruby VERSION 1.1.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(RUBY_ENGINE_DIR "${CMAKE_SOURCE_DIR}/c" CACHE PATH "BoardSight detection engine")
set(OpenCV_DIR "${RUBY_ENGINE_DIR}/.deps/opencv/build/x64/vc16/lib" CACHE PATH "OpenCV config directory")
set(RUBY_ORT_DIR "${RUBY_ENGINE_DIR}/.deps/ort" CACHE PATH "Extracted Microsoft.ML.OnnxRuntime package")
set(RUBY_DEPS_DIR "${CMAKE_SOURCE_DIR}/.deps" CACHE PATH "Downloaded packages")
option(RUBY_TESTS "Build advisor_check, which tests everything behind the advisor" OFF)
list(APPEND CMAKE_PREFIX_PATH "C:/Qt/6.12.1/msvc2022_64")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

add_subdirectory(ruby_engine)
set_target_properties(ruby_core ruby PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set_target_properties(ruby PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:RubyApp>/engines")

function(fetch file hash url)
  file(DOWNLOAD "${url}" "${RUBY_DEPS_DIR}/${file}" TLS_VERIFY ON EXPECTED_HASH SHA256=${hash})
endfunction()
fetch(maia3-5m.pt ba14208b2992d85502f5fb501934abf6aaaeb355e9f3fdf90e326911f562524f
  "https://huggingface.co/UofTCSSLab/Maia3-5M/resolve/b6559de2398d7140b985f28fd2c19fb5e47ddabe/maia3-5m.pt")
fetch(maia3-23m.pt bce6cd1af5f0399ac7eed33fabb7a6a2ef6193662c2740f262bf93af7bfb3569
  "https://huggingface.co/UofTCSSLab/Maia3-23M/resolve/51a0145a8178046f7de23119160b136672deeb2b/maia3-23m.pt")
fetch(maia3-79m.pt 3fc6181d5db789b45a15305732148757ae74efa3e0028e81ba335b462dac45c2
  "https://huggingface.co/UofTCSSLab/Maia3-79M/resolve/a107d6ceb7b298cb04ae1da4edffe2939858b894/maia3-79m.pt")
fetch(onnxruntime-directml-1.23.0.zip a33ec2382b3c440bab74042a135733bb6e5085f293b908d3997688a58fe307e7
  "https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime.directml/1.23.0/microsoft.ml.onnxruntime.directml.1.23.0.nupkg")
fetch(directml-1.15.4.zip 4e7cb7ddce8cf837a7a75dc029209b520ca0101470fcdf275c1f49736a3615b9
  "https://api.nuget.org/v3-flatcontainer/microsoft.ai.directml/1.15.4/microsoft.ai.directml.1.15.4.nupkg")
set(MAIA_RUNTIME_DIR "${RUBY_DEPS_DIR}/onnxruntime-directml" CACHE PATH "The unpacked package Microsoft.ML.OnnxRuntime.DirectML")
set(MAIA_DIRECTML_DIR "${RUBY_DEPS_DIR}/directml" CACHE PATH "The unpacked package Microsoft.AI.DirectML")
if(NOT EXISTS "${MAIA_RUNTIME_DIR}")
  file(ARCHIVE_EXTRACT INPUT "${RUBY_DEPS_DIR}/onnxruntime-directml-1.23.0.zip" DESTINATION "${MAIA_RUNTIME_DIR}")
endif()
if(NOT EXISTS "${MAIA_DIRECTML_DIR}")
  file(ARCHIVE_EXTRACT INPUT "${RUBY_DEPS_DIR}/directml-1.15.4.zip" DESTINATION "${MAIA_DIRECTML_DIR}"
    PATTERNS bin/x64-win/DirectML.dll include/* LICENSE* ThirdPartyNotices.txt)
endif()
set(MAIA_MODELS_DIR "${RUBY_DEPS_DIR}" CACHE PATH "The folder with the published models")
add_subdirectory(maia)
set_target_properties(maia PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:RubyApp>/engines")

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Svg)
find_package(OpenCV 4.12 REQUIRED COMPONENTS core imgproc imgcodecs calib3d)
qt_standard_project_setup(REQUIRES 6.8)

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}" SOURCE_DIR)
add_compile_options(/utf-8 /EHsc /permissive- /MP "/d1trimfile:${SOURCE_DIR}" "/d1trimfile:${CMAKE_SOURCE_DIR}")

file(GLOB RULES CONFIGURE_DEPENDS ruby_engine/src/chess/*.cpp)
add_library(ruby_rules STATIC ${RULES} ruby_engine/src/engine/evaluation.cpp ruby_engine/src/engine/personality.cpp
  ruby_engine/src/engine/situation.cpp ruby_engine/src/engine/lapses.cpp ruby_engine/src/endgame/endgame.cpp ruby_engine/src/opening/book.cpp)
set_target_properties(ruby_rules PROPERTIES AUTOMOC OFF)
target_include_directories(ruby_rules PUBLIC ruby_engine/src)

set(ORT_BIN "${RUBY_ORT_DIR}/runtimes/win-x64/native")
add_library(engine STATIC
  "${RUBY_ENGINE_DIR}/src/BoardGeometry.cpp" "${RUBY_ENGINE_DIR}/src/ChessboardDetector.cpp"
  "${RUBY_ENGINE_DIR}/src/ChessPieceRecognizer.cpp" "${RUBY_ENGINE_DIR}/src/DetectionTracker.cpp"
  "${RUBY_ENGINE_DIR}/src/ScreenCapture.cpp" "${RUBY_ENGINE_DIR}/src/ApplicationController.cpp")
set_target_properties(engine PROPERTIES AUTOMOC OFF)
target_include_directories(engine PUBLIC "${RUBY_ENGINE_DIR}/src")
target_include_directories(engine SYSTEM PRIVATE "${RUBY_ORT_DIR}/build/native/include")
target_link_libraries(engine PUBLIC ${OpenCV_LIBS} "${ORT_BIN}/onnxruntime.lib" d3d11 dxgi magnification dwmapi)

set(STOCKFISH_FILE stockfish-windows-x86-64-universal)
set(STOCKFISH_PACKAGE "${RUBY_DEPS_DIR}/stockfish-19-windows-x86-64-universal.zip")
file(DOWNLOAD "https://github.com/official-stockfish/Stockfish/releases/download/sf_19/${STOCKFISH_FILE}.zip"
  "${STOCKFISH_PACKAGE}" TLS_VERIFY ON
  EXPECTED_HASH SHA256=3c8bf1f9ea66a09350a40df4f632288285ac206d99f33ab5842c408fc30b48a7)
if(NOT EXISTS "${CMAKE_BINARY_DIR}/stockfish/${STOCKFISH_FILE}.exe")
  file(ARCHIVE_EXTRACT INPUT "${STOCKFISH_PACKAGE}" DESTINATION "${CMAKE_BINARY_DIR}")
endif()
function(pack archive folder)
  if(NOT EXISTS "${archive}")
    execute_process(COMMAND ${CMAKE_COMMAND} -E tar cf "${archive}" --format=zip -- ${ARGN}
      WORKING_DIRECTORY "${folder}" COMMAND_ERROR_IS_FATAL ANY)
  endif()
endfunction()
file(GLOB STOCKFISH_REST RELATIVE "${CMAKE_BINARY_DIR}/stockfish" "${CMAKE_BINARY_DIR}/stockfish/*")
list(REMOVE_ITEM STOCKFISH_REST ${STOCKFISH_FILE}.exe)
pack("${CMAKE_BINARY_DIR}/stockfish-19-source.zip" "${CMAKE_BINARY_DIR}/stockfish" ${STOCKFISH_REST})

qt_add_executable(RubyApp WIN32
  src/main.cpp
  src/Displays.cpp src/Displays.h
  src/Detector.cpp src/Detector.h
  src/Chess.cpp src/Chess.h
  src/GameTracker.cpp src/GameTracker.h
  src/UciEngine.cpp src/UciEngine.h
  src/Persona.cpp src/Persona.h
  src/FloatingStrength.cpp src/FloatingStrength.h
  src/Moment.cpp src/Moment.h
  src/Engines.cpp src/Engines.h
  src/MoveChooser.cpp src/MoveChooser.h
  src/MoveTiming.cpp src/MoveTiming.h
  src/MoveStudy.cpp src/MoveStudy.h
  src/MoveIdeas.cpp src/MoveIdeas.h
  src/Tactics.cpp src/Strategy.cpp
  src/Explanation.cpp src/Explanation.h
  src/Explainer.cpp src/Explainer.h
  src/EngineConfig.cpp src/EngineConfig.h
  assets/ruby.rc)
set_target_properties(RubyApp PROPERTIES OUTPUT_NAME Ruby)

set(QML
  qml/Main.qml qml/Theme.qml qml/Preferences.qml qml/Engines.qml qml/EngineSettings.qml qml/Personalities.qml qml/Effects.qml
  qml/controls/Facet.qml qml/controls/RubyButton.qml qml/controls/RubySwitch.qml
  qml/controls/RubySelect.qml qml/controls/RubySlider.qml qml/controls/RubyField.qml
  qml/controls/RubyToolTip.qml qml/controls/RubyScrollBar.qml qml/controls/RubyFilter.qml
  qml/controls/Rule.qml qml/controls/Words.qml qml/controls/Figure.qml
  qml/parts/TitleBar.qml qml/parts/TabStrip.qml qml/parts/CaptionButton.qml
  qml/parts/BoardView.qml qml/parts/BoardPicker.qml qml/parts/Reading.qml qml/parts/ConfidenceBar.qml
  qml/parts/StatusMark.qml qml/parts/Notices.qml qml/parts/BoardOverlay.qml
  qml/parts/SettingRow.qml qml/parts/SettingsColumns.qml qml/parts/SettingsGroup.qml qml/parts/MoreSettings.qml qml/parts/DetectionSwitch.qml
  qml/parts/MoveArrows.qml qml/parts/MoveRow.qml qml/parts/MoveReasons.qml qml/parts/Reason.qml qml/parts/Countdown.qml
  qml/parts/EnginePicker.qml qml/parts/ConfigGroup.qml
  qml/parts/SliderGrid.qml qml/parts/StyleGroup.qml qml/parts/HumanizationGroup.qml qml/parts/VariationGroup.qml
  qml/parts/TimingGroup.qml qml/parts/Casing.qml qml/parts/TrayMenu.qml
  qml/parts/FloatingWindow.qml qml/parts/SettingBlock.qml qml/parts/FloatingStrengthWindow.qml qml/parts/RangeRow.qml
  qml/parts/InstantGroup.qml qml/parts/InstantWindow.qml qml/parts/InstantControls.qml qml/parts/FluidControls.qml
  qml/pages/OverviewPage.qml qml/pages/AdvisorPage.qml qml/pages/EnginePage.qml qml/pages/DetectionPage.qml qml/pages/PiecesPage.qml
  qml/pages/ActivityPage.qml qml/pages/SettingsPage.qml)
foreach(file ${QML})
  get_filename_component(name ${file} NAME)
  set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
set_source_files_properties(qml/Theme.qml qml/Preferences.qml qml/Engines.qml qml/Personalities.qml qml/Effects.qml
  PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
file(GLOB PIECES RELATIVE "${CMAKE_SOURCE_DIR}" assets/pieces/*.svg)

qt_add_qml_module(RubyApp
  URI Ruby
  NO_IMPORT_SCAN
  QML_FILES ${QML}
  RESOURCES assets/ruby.svg assets/ruby-small.svg assets/ruby.ico ${PIECES}
  SOURCES
    src/Session.cpp src/Session.h
    src/Advisor.cpp src/Advisor.h
    src/ConfigStore.cpp src/ConfigStore.h
    src/BoardModel.cpp src/BoardModel.h
    src/ActivityModel.cpp src/ActivityModel.h
    src/FrameView.cpp src/FrameView.h
    src/FrameMask.cpp src/FrameMask.h
    src/PieceMarks.cpp src/PieceMarks.h
    src/CaptureShield.cpp src/CaptureShield.h
    src/TrayIcon.cpp src/TrayIcon.h
    src/WindowChrome.cpp src/WindowChrome.h)

add_dependencies(RubyApp ruby maia)
target_include_directories(RubyApp PRIVATE src)
target_link_libraries(RubyApp PRIVATE engine ruby_rules Qt6::Quick Qt6::QuickControls2 Qt6::Svg dwmapi)

set(QT_QML_DIR "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_QML}")
foreach(module QtCore QtQuick/Templates QtQuick/Shapes QtQuick/Layouts QtQuick/Controls/Basic QtQuick/Controls/Basic/impl
    QtQuick/Controls/impl QtQuick/Dialogs QtQuick/Dialogs/quickimpl)
  file(STRINGS "${QT_QML_DIR}/${module}/qmldir" plugin REGEX "^(optional )?plugin ")
  string(REGEX REPLACE ".* " "" plugin "${plugin}")
  list(APPEND QML_MODULES "${QT_QML_DIR}/${module}/qmldir")
  list(APPEND QML_PLUGINS "${QT_QML_DIR}/${module}/${plugin}$<$<CONFIG:Debug>:d>.dll")
endforeach()
qt_add_resources(RubyApp qml_modules PREFIX "/qt-project.org/imports" BASE "${QT_QML_DIR}" FILES ${QML_MODULES})
qt_add_resources(RubyApp qt_conf PREFIX "/qt/etc" BASE assets FILES assets/qt.conf)

target_link_options(RubyApp PRIVATE
  "/MANIFESTDEPENDENCY:type='win32' name='runtime' version='1.0.0.0' processorArchitecture='amd64'")

set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
include(InstallRequiredSystemLibraries)
if(NOT CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
  message(FATAL_ERROR "The redistributable libraries of Visual C++ were not found.")
endif()
install(TARGETS RubyApp RUNTIME DESTINATION .)
install(FILES "$<TARGET_FILE:opencv_world>" "${ORT_BIN}/onnxruntime.dll" "${RUBY_ENGINE_DIR}/assets/chess-tiles-v2.onnx"
  ${QML_PLUGINS} ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION runtime)
install(CODE "set(plugins \"${QML_PLUGINS}\")")
install(CODE [[
  set(runtime "${CMAKE_INSTALL_PREFIX}/runtime")
  execute_process(COMMAND "$<TARGET_FILE:Qt6::windeployqt>" --verbose 0 --dir "${runtime}" --no-quick-import
      --no-translations --no-compiler-runtime --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw
      --skip-plugin-types generic,iconengines,networkinformation,qmltooling,tls --exclude-plugins qgif,qjpeg
      "$<TARGET_FILE:RubyApp>" ${plugins}
    COMMAND_ERROR_IS_FATAL ANY)
  file(GLOB libraries RELATIVE "${runtime}" "${runtime}/*.dll")
  list(TRANSFORM libraries REPLACE "(.+)" "  <file name=\"\\1\"/>\n")
  list(JOIN libraries "" libraries)
  file(CONFIGURE OUTPUT "${runtime}/runtime.manifest" @ONLY CONTENT
[=[<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
  <assemblyIdentity type="win32" name="runtime" version="1.0.0.0" processorArchitecture="amd64"/>
@libraries@</assembly>
]=])
]])

set(MAIA_CRT ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS})
list(FILTER MAIA_CRT INCLUDE REGEX "/(msvcp140|msvcp140_1|vcruntime140|vcruntime140_1)\\.dll$")
install(FILES "${CMAKE_BINARY_DIR}/stockfish/${STOCKFISH_FILE}.exe" ${MAIA_CRT} DESTINATION engines)
install(TARGETS ruby maia RUNTIME DESTINATION engines)
install(FILES ruby_engine/books/ruby.bin "${MAIA_RUNTIME_DIR}/runtimes/win-x64/native/onnxruntime.dll"
  "${MAIA_DIRECTML_DIR}/bin/x64-win/DirectML.dll" DESTINATION engines)
install(FILES "${MAIA_MODELS_DIR}/maia3-5m.pt" "${MAIA_MODELS_DIR}/maia3-23m.pt" "${MAIA_MODELS_DIR}/maia3-79m.pt"
  DESTINATION engines/models)

function(join file)
  file(WRITE "${file}" "")
  foreach(part ${ARGN})
    file(READ "${part}" text)
    file(APPEND "${file}" "${text}\n\n")
  endforeach()
endfunction()
set(LICENSES "${CMAKE_BINARY_DIR}/licenses")
get_filename_component(OPENCV_ROOT "${OpenCV_DIR}/../../.." ABSOLUTE)
file(GLOB OPENCV_NOTICES RELATIVE "${OPENCV_ROOT}/etc/licenses" "${OPENCV_ROOT}/etc/licenses/*")
file(MAKE_DIRECTORY "${LICENSES}")
pack("${LICENSES}/OpenCV-notices.zip" "${OPENCV_ROOT}/etc/licenses" ${OPENCV_NOTICES})
join("${LICENSES}/ONNX-Runtime.txt" "${MAIA_RUNTIME_DIR}/LICENSE" "${MAIA_RUNTIME_DIR}/ThirdPartyNotices.txt")
join("${LICENSES}/DirectML.txt" "${MAIA_DIRECTML_DIR}/LICENSE.txt" "${MAIA_DIRECTML_DIR}/ThirdPartyNotices.txt")
install(DIRECTORY "${LICENSES}/" DESTINATION licenses)
install(FILES THIRD-PARTY.txt assets/licenses/Qt.txt "${RUBY_ENGINE_DIR}/licenses/Fenshot.txt"
  "${CMAKE_BINARY_DIR}/stockfish-19-source.zip" "${CMAKE_BINARY_DIR}/maia/maia-3-source.zip" DESTINATION licenses)
install(FILES "${OPENCV_ROOT}/LICENSE" DESTINATION licenses RENAME OpenCV.txt)
install(FILES "${CMAKE_BINARY_DIR}/stockfish/Copying.txt" DESTINATION licenses RENAME Stockfish.txt)
install(FILES maia/LICENSE.txt DESTINATION licenses RENAME Maia-3.txt)
install(FILES LICENSE DESTINATION licenses RENAME Ruby.txt)

add_custom_command(TARGET RubyApp POST_BUILD
  COMMAND ${CMAKE_COMMAND} --install "${CMAKE_BINARY_DIR}" --config $<CONFIG> --prefix "$<TARGET_FILE_DIR:RubyApp>"
  VERBATIM)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_FILE_NAME "Ruby-${PROJECT_VERSION}-windows-x64")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/package")
include(CPack)

if(RUBY_TESTS)
  add_executable(advisor_check tests/advisor_check.cpp
    src/Chess.cpp src/GameTracker.cpp src/UciEngine.cpp src/UciEngine.h src/Persona.cpp src/Moment.cpp
    src/FloatingStrength.cpp src/Engines.cpp
    src/MoveChooser.cpp src/MoveTiming.cpp src/EngineConfig.cpp src/MoveStudy.cpp src/MoveIdeas.cpp src/Tactics.cpp
    src/Strategy.cpp src/Explanation.cpp src/Explainer.cpp src/Explainer.h)
  target_include_directories(advisor_check PRIVATE src)
  target_link_libraries(advisor_check PRIVATE ruby_rules Qt6::Gui)
endif()

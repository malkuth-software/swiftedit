cmake_minimum_required(VERSION 3.25)
project(SwiftEdit VERSION 0.4.0 LANGUAGES C CXX)
# Every shipped program imports only system DLLs (tools/Package-Desktop.py): link
# libc++, libunwind, compiler-rt and winpthreads statically, as GUI.Forms does for
# its own programs (gui_forms/CMakeLists.txt, add_link_options(-static) under MINGW).
if(MINGW)
  add_link_options(-static)
endif()
set(SWIFTEDIT_RELEASE_VERSION "${PROJECT_VERSION}" CACHE STRING "Tested publication version")
if(NOT SWIFTEDIT_RELEASE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
  message(FATAL_ERROR "SWIFTEDIT_RELEASE_VERSION must be numeric major.minor.patch")
endif()
set(PROJECT_VERSION "${SWIFTEDIT_RELEASE_VERSION}")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_NO_SYSTEM_FROM_IMPORTED ON)
find_package(Threads REQUIRED)
find_package(GUIForms 1.0 CONFIG REQUIRED COMPONENTS Application)
# The standalone RTF/markdown package, built from the pinned GUI.Forms
# checkout beside the SDK (pin_note in ci/dependencies.json).
find_package(stx_rtf2md 1.0 CONFIG REQUIRED)
# The PNG encoder every GUI.Forms host uses, for the screenshot run.
find_package(stx_png CONFIG REQUIRED)
# x86_64-pc-windows-msvc: the GUI.Forms SDK's archives hold ThinLTO bitcode
# (GUI_FORMS_LTO in its release build), so every program reaching
# GUIForms::Application runs ThinLTO code generation over the toolkit at its
# link (cmake/TestRunners.cmake). lld-link's ThinLTO cache keeps each
# module's generated object by the hash of its inputs, so a module another
# program of this tree already generated identically, or a relink after an
# unrelated change, is read back instead of compiled again. The output is
# unchanged. Added before any target, so every target's link options equal
# the directory's (cmake/TestRunners.cmake compares them).
if((MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC") AND CMAKE_LINKER_TYPE STREQUAL "LLD")
  add_link_options("LINKER:/lldltocache:${CMAKE_BINARY_DIR}/thinlto-cache")
endif()
add_library(swiftedit_md4c STATIC third_party/md4c/md4c.c third_party/md4c/entity.c)
target_include_directories(swiftedit_md4c PUBLIC third_party/md4c)
# The highlighter and the embeddable code editor (cmake/SwiftEditCodeEditor.cmake,
# shared with consumers of a pinned checkout such as the theme editor).
include(cmake/SwiftEditCodeEditor.cmake)
add_executable(swiftedit-highlight-tests tests/highlight_tests.cpp)
target_link_libraries(swiftedit-highlight-tests PRIVATE swiftedit_highlight)
add_test(NAME highlight COMMAND swiftedit-highlight-tests)
add_executable(swiftedit-decoration-tests tests/decoration_tests.cpp)
target_link_libraries(swiftedit-decoration-tests PRIVATE swiftedit_highlight)
add_test(NAME decorations COMMAND swiftedit-decoration-tests)
add_executable(swiftedit-code-document-tests tests/code_document_tests.cpp)
target_link_libraries(swiftedit-code-document-tests PRIVATE swiftedit_highlight)
add_test(NAME code-document COMMAND swiftedit-code-document-tests)
add_executable(swiftedit-code-editor-tests tests/code_editor_tests.cpp)
target_link_libraries(swiftedit-code-editor-tests PRIVATE swiftedit_code_editor)
add_test(NAME code-editor COMMAND swiftedit-code-editor-tests)
if(WIN32)
  set(SWIFTEDIT_FILE_SOURCES src/file_windows.cpp src/paged_windows.cpp)
elseif(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(SWIFTEDIT_FILE_SOURCES src/file_posix.cpp src/paged_posix.cpp)
else()
  message(FATAL_ERROR "SwiftEdit has no file adapter for this platform.")
endif()
add_library(notepad_document src/document.cpp src/newlines.cpp ${SWIFTEDIT_FILE_SOURCES} src/session.cpp src/csv.cpp src/display.cpp src/search.cpp src/markdown.cpp src/characters.cpp src/save_review.cpp src/context.cpp src/terminal_buffer.cpp src/terminal_cells.cpp src/terminal_row.cpp src/terminal_page.cpp src/terminal_search.cpp src/terminal_query.cpp src/session_replace.cpp)
target_include_directories(notepad_document PUBLIC src)
target_sources(notepad_document PRIVATE src/decoded_paged_file.cpp)
add_executable(swiftedit-decoded-paged-tests tests/decoded_paged_tests.cpp)
target_link_libraries(swiftedit-decoded-paged-tests PRIVATE notepad_document)
add_test(NAME decoded-paged-file COMMAND swiftedit-decoded-paged-tests)
target_sources(notepad_document PRIVATE src/terminal_wrap_view.cpp src/date_time.cpp src/word_count.cpp src/session_word_count.cpp)
target_sources(notepad_document PRIVATE src/session_copy.cpp src/session_search.cpp src/text_copy_stream.cpp src/session_text_copy.cpp)
target_sources(notepad_document PRIVATE src/selection_set.cpp)
target_sources(notepad_document PRIVATE src/document_projection.cpp)
target_sources(notepad_document PRIVATE src/terminal_logical_page.cpp)
target_sources(notepad_document PRIVATE src/terminal_horizontal.cpp)
target_sources(notepad_document PRIVATE src/terminal_reveal.cpp)
add_executable(swiftedit-terminal-reveal-bench tests/terminal_reveal_bench.cpp)
target_link_libraries(swiftedit-terminal-reveal-bench PRIVATE notepad_document)
# Application owns the shared Core used by the GUI and document model. Linking
# static Core here would put two incompatible Core instances in the editor.
target_link_libraries(notepad_document PUBLIC GUIForms::Application PRIVATE swiftedit_md4c Threads::Threads)
target_sources(notepad_document PRIVATE src/rtf_import.cpp)
target_link_libraries(notepad_document PRIVATE stx_rtf2md::stx_rtf2md)
add_executable(swiftedit-rtf-import-tests tests/rtf_import_tests.cpp)
target_link_libraries(swiftedit-rtf-import-tests PRIVATE notepad_document)
add_test(NAME rtf-import COMMAND swiftedit-rtf-import-tests)
target_compile_definitions(notepad_document PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
enable_testing()
if(WIN32)
  set(SWIFTEDIT_FILE_ADAPTER_SOURCE src/file_windows.cpp)
else()
  set(SWIFTEDIT_FILE_ADAPTER_SOURCE src/file_posix.cpp)
endif()
add_executable(swiftedit-file-tests tests/file_adapter_tests.cpp ${SWIFTEDIT_FILE_ADAPTER_SOURCE})
target_include_directories(swiftedit-file-tests PRIVATE src)
target_compile_definitions(swiftedit-file-tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN SWIFTEDIT_FILE_TESTING)
add_test(NAME file-adapter COMMAND swiftedit-file-tests)
set_tests_properties(file-adapter PROPERTIES TIMEOUT 15)
target_sources(notepad_document PRIVATE src/markdown_preparation.cpp)
add_executable(swiftedit-markdown-preparation-tests tests/markdown_preparation_tests.cpp)
target_link_libraries(swiftedit-markdown-preparation-tests PRIVATE notepad_document)
add_test(NAME markdown-preparation COMMAND swiftedit-markdown-preparation-tests)
target_sources(notepad_document PRIVATE src/csv_calculator.cpp)
add_executable(swiftedit-csv-calculator-tests tests/csv_calculator_tests.cpp)
target_link_libraries(swiftedit-csv-calculator-tests PRIVATE notepad_document)
add_test(NAME csv-calculator COMMAND swiftedit-csv-calculator-tests)
add_executable(swiftedit-csv-cancel-bench tests/csv_cancel_bench.cpp)
# Threads::Threads reaches it through notepad_document; naming only
# notepad_document lets it share that group's runner (cmake/TestRunners.cmake).
target_link_libraries(swiftedit-csv-cancel-bench PRIVATE notepad_document)
target_sources(notepad_document PRIVATE src/source_snapshot.cpp)
add_executable(swiftedit-source-snapshot-tests tests/source_snapshot_tests.cpp)
target_link_libraries(swiftedit-source-snapshot-tests PRIVATE notepad_document)
add_test(NAME source-snapshot COMMAND swiftedit-source-snapshot-tests)
add_library(swiftedit_window_launch src/new_window.cpp)
target_include_directories(swiftedit_window_launch PUBLIC src)
target_compile_definitions(swiftedit_window_launch PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
add_executable(swiftedit-window-tests tests/new_window_tests.cpp)
target_link_libraries(swiftedit-window-tests PRIVATE swiftedit_window_launch)
add_executable(swiftedit-newline-tests tests/newline_tests.cpp)
target_link_libraries(swiftedit-newline-tests PRIVATE notepad_document)
add_test(NAME newlines COMMAND swiftedit-newline-tests)
add_executable(swiftedit-paged-tests tests/paged_tests.cpp)
target_link_libraries(swiftedit-paged-tests PRIVATE notepad_document)
add_test(NAME paged-file COMMAND swiftedit-paged-tests)
add_executable(notepad-tests tests/document_tests.cpp)
target_link_libraries(notepad-tests PRIVATE notepad_document)
add_test(NAME document COMMAND notepad-tests)
add_executable(swiftedit-session-tests tests/session_tests.cpp)
target_link_libraries(swiftedit-session-tests PRIVATE notepad_document)
add_test(NAME session COMMAND swiftedit-session-tests)
add_executable(swiftedit-word-count-tests tests/session_word_count_tests.cpp)
target_link_libraries(swiftedit-word-count-tests PRIVATE notepad_document)
add_test(NAME session-word-count COMMAND swiftedit-word-count-tests)
add_executable(swiftedit-copy-tests tests/session_copy_tests.cpp)
target_link_libraries(swiftedit-copy-tests PRIVATE notepad_document)
add_test(NAME session-copy COMMAND swiftedit-copy-tests)
add_executable(swiftedit-search-tests tests/session_search_tests.cpp)
target_link_libraries(swiftedit-search-tests PRIVATE notepad_document)
add_test(NAME session-search COMMAND swiftedit-search-tests)
add_executable(swiftedit-search-bench tests/session_search_bench.cpp)
target_link_libraries(swiftedit-search-bench PRIVATE notepad_document)
add_executable(swiftedit-selection-tests tests/selection_tests.cpp)
target_link_libraries(swiftedit-selection-tests PRIVATE notepad_document)
add_test(NAME selections COMMAND swiftedit-selection-tests)
add_executable(swiftedit-selection-bench tests/selection_bench.cpp)
target_link_libraries(swiftedit-selection-bench PRIVATE notepad_document)
add_executable(swiftedit-word-count-bench tests/word_count_bench.cpp)
target_link_libraries(swiftedit-word-count-bench PRIVATE notepad_document)
add_executable(swiftedit-csv-tests tests/csv_tests.cpp)
target_link_libraries(swiftedit-csv-tests PRIVATE notepad_document)
add_test(NAME csv COMMAND swiftedit-csv-tests)
add_executable(swiftedit-csv-clear-bench tests/csv_clear_bench.cpp)
target_link_libraries(swiftedit-csv-clear-bench PRIVATE notepad_document)
add_executable(swiftedit-display-tests tests/display_tests.cpp)
target_link_libraries(swiftedit-display-tests PRIVATE notepad_document)
add_test(NAME display COMMAND swiftedit-display-tests)
add_executable(swiftedit-document-projection-tests tests/document_projection_tests.cpp)
target_link_libraries(swiftedit-document-projection-tests PRIVATE notepad_document)
add_test(NAME document-projection COMMAND swiftedit-document-projection-tests)
add_executable(swiftedit-document-projection-bench tests/document_projection_bench.cpp)
target_link_libraries(swiftedit-document-projection-bench PRIVATE notepad_document)
add_executable(swiftedit-markdown-tests tests/markdown_tests.cpp)
target_link_libraries(swiftedit-markdown-tests PRIVATE notepad_document)
add_test(NAME markdown COMMAND swiftedit-markdown-tests)
add_executable(swiftedit-character-tests tests/character_tests.cpp)
target_link_libraries(swiftedit-character-tests PRIVATE notepad_document)
add_test(NAME characters COMMAND swiftedit-character-tests)
add_executable(swiftedit-save-review-tests tests/save_review_tests.cpp)
target_link_libraries(swiftedit-save-review-tests PRIVATE notepad_document)
add_test(NAME save-review COMMAND swiftedit-save-review-tests)
add_executable(swiftedit-context-tests tests/context_tests.cpp)
target_link_libraries(swiftedit-context-tests PRIVATE notepad_document)
add_test(NAME context COMMAND swiftedit-context-tests)
add_executable(swiftedit-terminal-tests tests/terminal_tests.cpp)
target_link_libraries(swiftedit-terminal-tests PRIVATE notepad_document)
add_test(NAME terminal COMMAND swiftedit-terminal-tests)
add_executable(swiftedit-terminal-app-tests tests/terminal_app_tests.cpp)
target_link_libraries(swiftedit-terminal-app-tests PRIVATE notepad_document)
add_test(NAME terminal-app COMMAND swiftedit-terminal-app-tests)
target_sources(notepad_document PRIVATE src/terminal_input.cpp)
add_executable(swiftedit-terminal-input-tests tests/terminal_input_tests.cpp)
target_link_libraries(swiftedit-terminal-input-tests PRIVATE notepad_document)
add_test(NAME terminal-input COMMAND swiftedit-terminal-input-tests)
add_executable(swiftedit-terminal-row-tests tests/terminal_row_tests.cpp)
target_link_libraries(swiftedit-terminal-row-tests PRIVATE notepad_document)
add_test(NAME terminal-row COMMAND swiftedit-terminal-row-tests)
add_executable(swiftedit-terminal-wrap-tests tests/terminal_wrap_tests.cpp)
target_link_libraries(swiftedit-terminal-wrap-tests PRIVATE notepad_document)
add_test(NAME terminal-wrap COMMAND swiftedit-terminal-wrap-tests)
add_executable(swiftedit-terminal-logical-tests tests/terminal_logical_tests.cpp)
target_link_libraries(swiftedit-terminal-logical-tests PRIVATE notepad_document)
add_test(NAME terminal-logical COMMAND swiftedit-terminal-logical-tests)
add_executable(swiftedit-terminal-horizontal-tests tests/terminal_horizontal_tests.cpp)
target_link_libraries(swiftedit-terminal-horizontal-tests PRIVATE notepad_document)
add_test(NAME terminal-horizontal COMMAND swiftedit-terminal-horizontal-tests)
add_executable(swiftedit-terminal-bench tests/terminal_bench.cpp)
add_executable(swiftedit-terminal-wrap-bench tests/terminal_wrap_bench.cpp)
add_executable(swiftedit-terminal-end-bench tests/terminal_end_bench.cpp)
target_link_libraries(swiftedit-terminal-end-bench PRIVATE notepad_document)
target_link_libraries(swiftedit-terminal-wrap-bench PRIVATE notepad_document)
target_link_libraries(swiftedit-terminal-bench PRIVATE notepad_document)
# Opt-in measurement; timings are evidence, not portable pass/fail thresholds.
if(WIN32)
add_executable(swiftedit-terminal src/terminal_windows.cpp)
target_link_libraries(swiftedit-terminal PRIVATE notepad_document)
if(MINGW)
  target_link_options(swiftedit-terminal PRIVATE -municode)
endif()
add_test(NAME terminal-help COMMAND swiftedit-terminal --help)
add_executable(swiftedit-terminal-smoke src/terminal_windows.cpp)
target_compile_definitions(swiftedit-terminal-smoke PRIVATE SWIFTEDIT_TERMINAL_SMOKE)
target_link_libraries(swiftedit-terminal-smoke PRIVATE notepad_document)
if(MINGW)
  target_link_options(swiftedit-terminal-smoke PRIVATE -municode)
endif()
endif()
add_executable(swiftedit-cli src/cli.cpp)
if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(swiftedit-terminal src/terminal_posix.cpp)
  target_link_libraries(swiftedit-terminal PRIVATE notepad_document)
  add_test(NAME terminal-help COMMAND swiftedit-terminal --help)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_test(NAME terminal-posix COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/terminal_posix_smoke.py"
    --executable "$<TARGET_FILE:swiftedit-terminal>")
  set_tests_properties(terminal-posix PROPERTIES TIMEOUT 30)
endif()
target_link_libraries(swiftedit-cli PRIVATE notepad_document)
find_program(POWERSHELL_EXECUTABLE NAMES pwsh powershell)
if(POWERSHELL_EXECUTABLE)
  add_test(NAME cli COMMAND "${POWERSHELL_EXECUTABLE}" -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_tests.ps1" -Executable "$<TARGET_FILE:swiftedit-cli>")
  set_tests_properties(cli PROPERTIES TIMEOUT 90)
endif()

option(NOTEPAD_BUILD_UI "Build the native editor" ON)
if(NOTEPAD_BUILD_UI)
  add_library(notepad_ui src/editor.cpp src/windows.cpp src/csv_view.cpp src/markdown_view.cpp src/query_field.cpp src/character_picker.cpp src/conflict.cpp src/user_paths.cpp src/screenshots.cpp)
  target_compile_definitions(notepad_ui PRIVATE SWIFTEDIT_VERSION="${PROJECT_VERSION}")
  target_link_libraries(notepad_ui PUBLIC notepad_document swiftedit_code_editor GUIForms::Application)
  target_link_libraries(notepad_ui PRIVATE stx_png::stx_png)
  # The query field is a composite control: its document is checked and its
  # class (notepad::QueryFieldControl) generated at build time. The header is
  # public, because query_field.hpp, which the tests include, derives from it.
  gui_forms_add_control(notepad_ui controls/query-field.control CLASS QueryFieldControl NAMESPACE notepad
                        OUTPUT gui_forms_controls/query_field_control.hpp)
  target_include_directories(notepad_ui PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/gui_forms_controls")
  if(APPLE)
    add_executable(notepad MACOSX_BUNDLE src/main.cpp)
    set_target_properties(notepad PROPERTIES
      BUILD_RPATH "@executable_path/../Frameworks"
      INSTALL_RPATH "@executable_path/../Frameworks"
      BUILD_WITH_INSTALL_RPATH TRUE)
  else()
    add_executable(notepad WIN32 src/main.cpp)
  endif()
  set_target_properties(notepad PROPERTIES OUTPUT_NAME SwiftEdit)
  # SwiftEdit's identity (GUI.Forms application identity) from the one icon
  # file: on Windows the ICON, VERSIONINFO and manifest resources, on macOS
  # the .icns and the Info.plist keys, on Linux the .desktop file and icon
  # sizes, and the icon every window shows. Registers
  # notepad_application_identity.
  gui_forms_application_identity(notepad
    NAME "SwiftEdit" ID com.malkuthsoft.swiftedit VERSION ${PROJECT_VERSION} VENDOR "Malkuth Software"
    ICON assets/app-icon.svg ICNS assets/app-icon.icns DESCRIPTION "Text editor" CATEGORIES "Utility;TextEditor;")
  # The main window is a form document, generated into swiftedit::MainWindow;
  # the editor control it holds is an application type. The theme package is
  # embedded and checked against the form.
  gui_forms_add_form(notepad forms/main_window.form CLASS MainWindow NAMESPACE swiftedit DERIVED
                     TYPES "swiftedit_editor,notepad::Editor,user_control,editor.hpp")
  gui_forms_add_theme(notepad themes/swiftedit FUNCTION swiftedit_theme NAMESPACE swiftedit
                      FORMS forms/main_window.form)
  target_link_libraries(notepad PRIVATE notepad_ui swiftedit_window_launch)
  if(WIN32)
    target_link_libraries(notepad PRIVATE shell32)
  endif()
  add_executable(notepad-editor-tests tests/editor_tests.cpp)
  target_link_libraries(notepad-editor-tests PRIVATE notepad_ui)
  # The tests compile the shipped theme package as main does.
  gui_forms_add_theme(notepad-editor-tests themes/swiftedit FUNCTION swiftedit_theme NAMESPACE swiftedit
                      FORMS forms/main_window.form)
  add_test(NAME editor COMMAND notepad-editor-tests)
  add_executable(swiftedit-editor-navigation-bench tests/editor_navigation_bench.cpp)
  target_link_libraries(swiftedit-editor-navigation-bench PRIVATE notepad_ui)
  add_executable(swiftedit-query-edit-bench tests/query_edit_bench.cpp)
  target_link_libraries(swiftedit-query-edit-bench PRIVATE notepad_ui)
  add_executable(swiftedit-csv-view-bench tests/csv_view_bench.cpp)
  target_link_libraries(swiftedit-csv-view-bench PRIVATE notepad_ui)
  add_executable(swiftedit-view-tests tests/view_tests.cpp)
  target_link_libraries(swiftedit-view-tests PRIVATE notepad_ui)
  add_test(NAME views COMMAND swiftedit-view-tests)
  add_executable(notepad-native-tests tests/native_tests.cpp)
  target_link_libraries(notepad-native-tests PRIVATE notepad_ui)
  add_executable(swiftedit-csv-native-tests tests/csv_native_tests.cpp)
  target_link_libraries(swiftedit-csv-native-tests PRIVATE notepad_ui)
  add_executable(swiftedit-markdown-native-tests tests/markdown_native_tests.cpp)
  target_link_libraries(swiftedit-markdown-native-tests PRIVATE notepad_ui)
  if(APPLE)
    enable_language(OBJCXX)
    target_sources(notepad-native-tests PRIVATE tests/mac_view_snapshot.mm)
    set_target_properties(notepad-native-tests PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED TRUE OBJCXX_EXTENSIONS OFF)
    target_compile_options(notepad-native-tests PRIVATE "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
    target_link_libraries(notepad-native-tests PRIVATE "-framework AppKit")
    target_sources(swiftedit-csv-native-tests PRIVATE tests/mac_view_snapshot.mm)
    set_target_properties(swiftedit-csv-native-tests PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED TRUE OBJCXX_EXTENSIONS OFF)
    target_compile_options(swiftedit-csv-native-tests PRIVATE "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
    target_link_libraries(swiftedit-csv-native-tests PRIVATE "-framework AppKit")
    target_sources(swiftedit-markdown-native-tests PRIVATE tests/mac_view_snapshot.mm)
    set_target_properties(swiftedit-markdown-native-tests PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED TRUE OBJCXX_EXTENSIONS OFF)
    target_compile_options(swiftedit-markdown-native-tests PRIVATE "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
    target_link_libraries(swiftedit-markdown-native-tests PRIVATE "-framework AppKit")
  endif()
  add_executable(swiftedit-window-native-tests tests/new_window_native_tests.cpp)
  target_link_libraries(swiftedit-window-native-tests PRIVATE notepad_ui swiftedit_window_launch)
  add_executable(swiftedit-idle-probe tests/idle_probe.cpp)
  target_link_libraries(swiftedit-idle-probe PRIVATE notepad_ui)
  if(APPLE)
    # Native fixtures run as bundles, as the packaged application does. The
    # faces come from GUI.Forms' embedded font pack (font pack stage 4), so a
    # bundle carries no face files.
    foreach(native_target IN ITEMS notepad-native-tests swiftedit-csv-native-tests swiftedit-markdown-native-tests swiftedit-window-native-tests swiftedit-idle-probe)
      set_target_properties(${native_target} PROPERTIES MACOSX_BUNDLE TRUE)
    endforeach()
  endif()
  # Opt-in because this creates self-closing owned native dialogs.
  option(NOTEPAD_NATIVE_TESTS "Run coordinated native window smoke" OFF)
  if(NOTEPAD_NATIVE_TESTS)
    add_test(NAME independent-window-launch COMMAND swiftedit-window-tests --parent)
    set_tests_properties(independent-window-launch PROPERTIES TIMEOUT 20)
    add_test(NAME independent-window-native COMMAND swiftedit-window-native-tests --parent)
    set_tests_properties(independent-window-native PROPERTIES TIMEOUT 30)
    add_test(NAME native COMMAND notepad-native-tests)
    add_test(NAME csv-native COMMAND swiftedit-csv-native-tests)
    add_test(NAME markdown-native COMMAND swiftedit-markdown-native-tests)
    add_test(NAME markdown-distinct-native COMMAND swiftedit-markdown-native-tests --distinct-words)
    set_tests_properties(markdown-distinct-native PROPERTIES TIMEOUT 30)
    set_tests_properties(markdown-native PROPERTIES TIMEOUT 60)
    set_tests_properties(csv-native PROPERTIES TIMEOUT 15)
    set_tests_properties(native PROPERTIES TIMEOUT 30)
    if(WIN32)
      add_test(NAME terminal-native COMMAND swiftedit-terminal-smoke)
      set_tests_properties(terminal-native PROPERTIES TIMEOUT 30)
    endif()
    if(APPLE)
      # std::clock measures process CPU on this POSIX host. This reports
      # diagnostics; completing the probe is not an idle-performance pass.
      add_test(NAME mac-idle-probe COMMAND swiftedit-idle-probe)
      set_tests_properties(mac-idle-probe PROPERTIES TIMEOUT 45)
    endif()
  endif()
  # x86_64-pc-windows-msvc (GUI.Forms 1.0.6, STXlib's own runtime): a WIN32
  # program that defines main enters at mainCRTStartup.
  if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
    target_link_options(notepad PRIVATE "LINKER:/ENTRY:mainCRTStartup")
  endif()
  # One module (GUI.Forms 66f82629b): GUI.Forms links statically into the
  # executable, so nothing is copied beside it. The bundle carries only the
  # bundled faces' licences.
  if(APPLE)
    add_custom_command(TARGET notepad POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${GUIForms_FONT_DIR}"
        "$<TARGET_BUNDLE_DIR:notepad>/Contents/Resources/licenses/fonts"
      VERBATIM)
  endif()
  install(TARGETS notepad BUNDLE DESTINATION . RUNTIME DESTINATION .)
  # GUIForms_FONT_DIR holds the bundled faces' licences and attribution only:
  # the faces are compiled into GUI.Forms (font pack stage 4), and the program
  # carries their licences.
  install(DIRECTORY "${GUIForms_FONT_DIR}/" DESTINATION licenses/fonts)
  install(FILES third_party/unicode/LICENSE.txt DESTINATION licenses RENAME Unicode.txt)
  install(FILES third_party/md4c/LICENSE.md DESTINATION licenses RENAME MD4C.md)
  # macOS runtime bundling at install. Under a runtime tree without the
  # static archives, the toolchain (template_harness harness/cmake/llvm.cmake)
  # links libc++, libc++abi and libunwind shared, reached through an rpath into
  # that tree, which the copy on another Mac lacks. Install puts the terminal
  # and command-session programs into the bundle (as tools/Package-Mac.py
  # does), copies the runtime libraries into Contents/Frameworks with
  # fixup_bundle, which points every load path there and drops the rpath into
  # the build machine's tree, and signs the bundle ad hoc, since fixup_bundle's
  # edits void the linker's signature. Under a static runtime fixup_bundle
  # finds nothing to copy, and only the signing remains.
  if(APPLE)
    if(DEFINED _harness_runtime)
      set(swiftedit_runtime_default "${_harness_runtime}/lib")
    elseif(DEFINED ENV{GUI_FORMS_LLVM_RUNTIME})
      set(swiftedit_runtime_default "$ENV{GUI_FORMS_LLVM_RUNTIME}/lib")
    elseif(DEFINED ENV{HARNESS_LLVM_RUNTIME})
      set(swiftedit_runtime_default "$ENV{HARNESS_LLVM_RUNTIME}/lib")
    else()
      set(swiftedit_runtime_default "")
    endif()
    set(SWIFTEDIT_MACOS_RUNTIME_LIB_DIR "${swiftedit_runtime_default}"
        CACHE PATH "Directory holding the shared libc++ runtime that install copies into SwiftEdit.app")
    install(PROGRAMS "$<TARGET_FILE:swiftedit-terminal>" DESTINATION SwiftEdit.app/Contents/MacOS
            RENAME SwiftEdit-terminal)
    install(PROGRAMS "$<TARGET_FILE:swiftedit-cli>" DESTINATION SwiftEdit.app/Contents/MacOS)
    install(CODE "
      set(swiftedit_app \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/SwiftEdit.app\")
      # fixup_bundle compares absolute paths; cmake --install --prefix may be relative.
      get_filename_component(swiftedit_app \"\${swiftedit_app}\" ABSOLUTE)
      set(swiftedit_helpers \"\${swiftedit_app}/Contents/MacOS/SwiftEdit-terminal;\${swiftedit_app}/Contents/MacOS/swiftedit-cli\")
      include(BundleUtilities)
      fixup_bundle(\"\${swiftedit_app}\" \"\${swiftedit_helpers}\" \"${SWIFTEDIT_MACOS_RUNTIME_LIB_DIR}\")
      # fixup_bundle deletes every rpath, the target's own INSTALL_RPATH too;
      # the load paths it wrote already name the bundle, and the rpath is
      # restored for anything reached through @rpath.
      foreach(swiftedit_program IN ITEMS \"\${swiftedit_app}/Contents/MacOS/SwiftEdit\" LISTS swiftedit_helpers)
        execute_process(COMMAND install_name_tool -add_rpath @executable_path/../Frameworks \"\${swiftedit_program}\"
                        COMMAND_ERROR_IS_FATAL ANY)
      endforeach()
      file(GLOB swiftedit_frameworks \"\${swiftedit_app}/Contents/Frameworks/*.dylib\")
      foreach(swiftedit_code IN LISTS swiftedit_frameworks swiftedit_helpers)
        execute_process(COMMAND codesign --force --sign - \"\${swiftedit_code}\" COMMAND_ERROR_IS_FATAL ANY)
      endforeach()
      execute_process(COMMAND codesign --force --sign - \"\${swiftedit_app}\" COMMAND_ERROR_IS_FATAL ANY)
      execute_process(COMMAND codesign --verify --deep --strict \"\${swiftedit_app}\" COMMAND_ERROR_IS_FATAL ANY)
    ")
  endif()
endif()

add_executable(swiftedit-text-copy-bench tests/text_copy_bench.cpp)
target_link_libraries(swiftedit-text-copy-bench PRIVATE notepad_document)
add_executable(swiftedit-terminal-navigation-bench tests/terminal_navigation_bench.cpp)
target_link_libraries(swiftedit-terminal-navigation-bench PRIVATE notepad_document)

# Every test and bench program is defined: the ones that may share a runner
# program become launchers of it (cmake/TestRunners.cmake; on by default on
# Windows, where each program's link repeats the SDK's ThinLTO code generation).
include(cmake/TestRunners.cmake)
swiftedit_merge_test_programs()

# Stable consumer entry points, independent of internal historical target names.
if(NOTEPAD_BUILD_UI)
  add_custom_target(swiftedit-app DEPENDS notepad swiftedit-terminal swiftedit-cli)
  find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
  if(WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$")
    # aarch64-pc-windows-msvc: GUI.Forms' toolchain file sets the processor from its target.
    set(swiftedit_platform windows-arm64)
  elseif(WIN32)
    set(swiftedit_platform windows-x64)
  elseif(APPLE)
    set(swiftedit_platform macos-arm64)
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(swiftedit_platform linux-arm64)
  else()
    set(swiftedit_platform linux-x64)
  endif()
  set(SWIFTEDIT_SDK_DIR "${CMAKE_SOURCE_DIR}/.build/native-${swiftedit_platform}/sdk"
      CACHE PATH "Matching public packages and dependency manifest for packaging")
  if(APPLE)
    set(swiftedit_package_tool tools/Package-Mac.py)
    set(swiftedit_package_options)
  else()
    set(swiftedit_package_tool tools/Package-Desktop.py)
    set(swiftedit_package_options --platform ${swiftedit_platform})
  endif()
  add_custom_target(swiftedit-package
    COMMAND ${CMAKE_COMMAND} -E env "SWIFTEDIT_RELEASE_VERSION=${PROJECT_VERSION}"
      ${Python3_EXECUTABLE} -B ${swiftedit_package_tool}
      --build "${CMAKE_BINARY_DIR}" --sdk "${SWIFTEDIT_SDK_DIR}" ${swiftedit_package_options}
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    DEPENDS swiftedit-app
    USES_TERMINAL)
endif()
get_property(swiftedit_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
set(swiftedit_test_targets)
foreach(swiftedit_target IN LISTS swiftedit_targets)
  if(swiftedit_target MATCHES "tests$|smoke$")
    list(APPEND swiftedit_test_targets ${swiftedit_target})
  endif()
endforeach()
add_custom_target(swiftedit-check
  COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure --timeout 60
  DEPENDS ${swiftedit_test_targets} swiftedit-cli swiftedit-terminal
  USES_TERMINAL)
if(NOTEPAD_BUILD_UI)
  add_dependencies(swiftedit-check swiftedit-app swiftedit-idle-probe)
endif()

include(FetchContent)
set(BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(BUILD_XAUDIO_WIN8 OFF CACHE BOOL "" FORCE)
set(BUILD_XINPUT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(directxtk
  URL https://codeload.github.com/microsoft/DirectXTK/zip/861f3e7df437b50d1f28c964769329e9b23a50fb
  URL_HASH SHA256=668158a4235e97f4fe2f49ea7a41532c11a094f706b76732e0a114b0ee2f9ade)
FetchContent_MakeAvailable(directxtk)
target_link_libraries(paper_render PRIVATE DirectXTK)
target_compile_definitions(paper_render PRIVATE PAPER_WITH_TK)
# Generate the benchmark atlas locally from the installed Windows font.
file(GLOB font_sources "${directxtk_SOURCE_DIR}/MakeSpriteFont/*.cs")
set(generator "${CMAKE_CURRENT_BINARY_DIR}/MakeSpriteFont.exe")
set(atlas "${CMAKE_CURRENT_BINARY_DIR}/wave.spritefont")
file(TO_NATIVE_PATH "${generator}" native_generator)
add_custom_command(OUTPUT "${generator}" COMMAND
  "$ENV{WINDIR}/Microsoft.NET/Framework64/v4.0.30319/csc.exe" /nologo /optimize+
  /r:System.Drawing.dll "/out:${native_generator}" "*.cs" DEPENDS ${font_sources}
  WORKING_DIRECTORY "${directxtk_SOURCE_DIR}/MakeSpriteFont" VERBATIM)
add_custom_command(OUTPUT "${atlas}" COMMAND "${generator}" Consolas "${atlas}" /FontSize:12
  DEPENDS "${generator}" VERBATIM)
add_custom_target(wave_font DEPENDS "${atlas}")
add_dependencies(PaperEngine wave_font)
add_custom_command(TARGET PaperEngine POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${directxtk_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:PaperEngine>/DirectXTK-LICENSE.txt")
if(CMAKE_CONFIGURATION_TYPES)
  add_custom_command(TARGET PaperEngine POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${atlas}" "$<TARGET_FILE_DIR:PaperEngine>/wave.spritefont")
endif()

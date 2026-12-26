add_library(velqi SHARED
    VelqiPlatform.h VelqiPlatform.cpp
    VelqiPerformance.h VelqiPerformance.cpp
    VelqiTheme.h VelqiTheme.cpp
    VelqiIcon.h VelqiIcon.cpp
    VelqiIpc.h VelqiIpc.cpp
    VelqiWidgets.h VelqiWidgets.cpp
    VelqiWindow.h VelqiWindow.cpp
)

target_include_directories(velqi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(velqi PRIVATE VELQI_ASSET_FALLBACK="${CMAKE_SOURCE_DIR}/assets")
target_link_libraries(velqi PUBLIC
    Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Svg Qt5::Network Qt5::X11Extras
    ${X11_LIBRARIES}
)
target_include_directories(velqi PUBLIC ${X11_INCLUDE_DIRS})

install(TARGETS velqi LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})

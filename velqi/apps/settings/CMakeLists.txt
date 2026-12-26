add_executable(velqi-settings
    SettingsWindow.h
    main.cpp
    PagesAppearanceDesktop.cpp
    PagesHardwareNet.cpp
    PagesSystemUsers.cpp
    PagesAndroid.cpp
    PageAbout.cpp
)
target_link_libraries(velqi-settings PRIVATE velqi)
install(TARGETS velqi-settings DESTINATION bin)

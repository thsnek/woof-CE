add_executable(velqi-shell
    main.cpp
    X11Helper.h X11Helper.cpp
    ShellWidgets.h ShellWidgets.cpp
)
target_link_libraries(velqi-shell PRIVATE velqi)
install(TARGETS velqi-shell DESTINATION bin)

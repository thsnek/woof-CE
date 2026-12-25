add_executable(velqi-settings main.cpp)
target_link_libraries(velqi-settings PRIVATE velqi)
install(TARGETS velqi-settings DESTINATION bin)

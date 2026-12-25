add_executable(velqi-notify main.cpp)
target_link_libraries(velqi-notify PRIVATE velqi)
install(TARGETS velqi-notify DESTINATION bin)

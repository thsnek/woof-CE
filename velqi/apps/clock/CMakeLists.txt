add_executable(velqi-clock main.cpp)
target_link_libraries(velqi-clock PRIVATE velqi m)
install(TARGETS velqi-clock DESTINATION bin)

add_executable(velqi-archive main.cpp)
target_link_libraries(velqi-archive PRIVATE velqi)
install(TARGETS velqi-archive DESTINATION bin)

add_executable(velqi-calc main.cpp)
target_link_libraries(velqi-calc PRIVATE velqi m)
install(TARGETS velqi-calc DESTINATION bin)

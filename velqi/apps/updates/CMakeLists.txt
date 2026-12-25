add_executable(velqi-updates main.cpp)
target_link_libraries(velqi-updates PRIVATE velqi)
install(TARGETS velqi-updates DESTINATION bin)

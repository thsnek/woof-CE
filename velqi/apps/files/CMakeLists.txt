add_executable(velqi-files main.cpp)
target_link_libraries(velqi-files PRIVATE velqi)
install(TARGETS velqi-files DESTINATION bin)

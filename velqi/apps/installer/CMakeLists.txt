add_executable(velqi-installer main.cpp)
target_link_libraries(velqi-installer PRIVATE velqi)
install(TARGETS velqi-installer DESTINATION bin)

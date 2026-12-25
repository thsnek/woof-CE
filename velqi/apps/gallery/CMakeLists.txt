add_executable(velqi-gallery main.cpp)
target_link_libraries(velqi-gallery PRIVATE velqi)
install(TARGETS velqi-gallery DESTINATION bin)

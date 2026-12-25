add_executable(velqi-notes main.cpp)
target_link_libraries(velqi-notes PRIVATE velqi)
install(TARGETS velqi-notes DESTINATION bin)

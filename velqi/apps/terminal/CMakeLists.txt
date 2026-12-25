add_executable(velqi-terminal main.cpp)
target_link_libraries(velqi-terminal PRIVATE velqi util)
install(TARGETS velqi-terminal DESTINATION bin)

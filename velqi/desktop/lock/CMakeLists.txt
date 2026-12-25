add_executable(velqi-lock main.cpp)
target_link_libraries(velqi-lock PRIVATE velqi crypt)
install(TARGETS velqi-lock DESTINATION bin)

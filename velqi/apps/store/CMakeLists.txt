add_executable(velqi-store main.cpp)
target_link_libraries(velqi-store PRIVATE velqi)
install(TARGETS velqi-store DESTINATION bin)

add_executable(velqi-sysmon main.cpp)
target_link_libraries(velqi-sysmon PRIVATE velqi)
install(TARGETS velqi-sysmon DESTINATION bin)

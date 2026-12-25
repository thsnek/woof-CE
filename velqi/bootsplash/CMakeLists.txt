add_executable(velqi-bootsplash bootsplash.c)
target_link_libraries(velqi-bootsplash PRIVATE m)
install(TARGETS velqi-bootsplash DESTINATION bin)

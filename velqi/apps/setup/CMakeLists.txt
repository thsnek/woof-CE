add_executable(velqi-setup main.cpp AndroidSetupWizard.h AndroidSetupWizard.cpp)
target_link_libraries(velqi-setup PRIVATE velqi)
install(TARGETS velqi-setup DESTINATION bin)

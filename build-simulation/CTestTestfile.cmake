# CMake generated Testfile for 
# Source directory: /home/florian/Desktop/DAUPHINS/dauphins-acoustique
# Build directory: /home/florian/Desktop/DAUPHINS/dauphins-acoustique/build-simulation
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(analyse_signal_8khz "/usr/bin/python3" "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/tests/test_pipeline.py" "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/build-simulation/dauphins-live")
set_tests_properties(analyse_signal_8khz PROPERTIES  _BACKTRACE_TRIPLES "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;25;add_test;/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;0;")
add_test(spectrogramme_direct "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/build-simulation/test-live")
set_tests_properties(spectrogramme_direct PROPERTIES  _BACKTRACE_TRIPLES "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;29;add_test;/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;0;")
add_test(detection_impulsions "/usr/bin/python3" "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/tests/test_click_detector.py" "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/build-simulation/dauphins-live")
set_tests_properties(detection_impulsions PROPERTIES  _BACKTRACE_TRIPLES "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;30;add_test;/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;0;")
add_test(transmission_multicouche "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/build-simulation/test-transmission")
set_tests_properties(transmission_multicouche PROPERTIES  _BACKTRACE_TRIPLES "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;49;add_test;/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;0;")
add_test(simulation_wav "/usr/bin/python3" "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/tests/test_simulation.py" "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/build-simulation/dauphins-simulate")
set_tests_properties(simulation_wav PROPERTIES  _BACKTRACE_TRIPLES "/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;50;add_test;/home/florian/Desktop/DAUPHINS/dauphins-acoustique/CMakeLists.txt;0;")

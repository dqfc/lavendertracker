# Makes the Windows installer from a folder with the finished program:
#   cmake -DFOLDER=LavenderTracker-1.0.0-windows-x64 -DVERSION=1.0.0 -P packaging/installer.cmake
# Needs NSIS (https://nsis.sourceforge.io), which also exists for Linux.
cmake_minimum_required(VERSION 3.16)
get_filename_component(FOLDER "${FOLDER}" ABSOLUTE)
if(NOT VERSION OR NOT EXISTS "${FOLDER}/lavendertracker.exe")
  message(FATAL_ERROR "Give the VERSION, and the FOLDER with lavendertracker.exe")
endif()
if(NOT OUTPUT)
  set(OUTPUT "${FOLDER}-setup.exe")
endif()
find_program(MAKENSIS makensis PATHS "$ENV{ProgramFiles\(x86\)}/NSIS" "$ENV{ProgramFiles}/NSIS" REQUIRED)
if(NOT MAKENSIS)
  message(FATAL_ERROR "NSIS was not found")
endif()

# The uninstaller deletes exactly the files that were installed. Deleting the
# whole folder could take files of the user with it.
file(GLOB_RECURSE entries LIST_DIRECTORIES true RELATIVE "${FOLDER}" "${FOLDER}/*")
list(SORT entries)
list(REVERSE entries)                      # what is in a folder comes before the folder
set(remove "!macro REMOVE_FILES\n")
foreach(entry IN LISTS entries)
  string(REPLACE "/" "\\" path "${entry}")
  if(IS_DIRECTORY "${FOLDER}/${entry}")
    string(APPEND remove "  RMDir \"$INSTDIR\\${path}\"\n")
  else()
    string(APPEND remove "  Delete \"$INSTDIR\\${path}\"\n")
  endif()
endforeach()
file(TO_NATIVE_PATH "${FOLDER}-files.nsh" list_file)
file(WRITE "${list_file}" "${remove}!macroend\n")

file(TO_NATIVE_PATH "${FOLDER}/*" files)
file(TO_NATIVE_PATH "${CMAKE_CURRENT_LIST_DIR}/lavendertracker.ico" icon)
file(TO_NATIVE_PATH "${CMAKE_CURRENT_LIST_DIR}/installer.bmp" picture)
file(TO_NATIVE_PATH "${OUTPUT}" output)
execute_process(COMMAND "${MAKENSIS}" -V2 -WX "-DVERSION=${VERSION}" "-DFILES=${files}" "-DICON=${icon}"
  "-DPICTURE=${picture}" "-DOUTPUT=${output}" "-DREMOVE_LIST=${list_file}" "${CMAKE_CURRENT_LIST_DIR}/installer.nsi" RESULT_VARIABLE result)
file(REMOVE "${list_file}")
if(NOT result EQUAL 0)
  message(FATAL_ERROR "makensis failed")
endif()
message(STATUS "Made ${OUTPUT}")

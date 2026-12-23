# cmake -DOUT=<file> -DROOT=<dir> -DDIRS=<dir>|<dir>... -P list_files.cmake
#
# Writes every file under DIRS with its time and size to OUT, and leaves OUT
# alone if that is what it says already. A build step that depends on OUT then
# runs when a file is changed, added or deleted.
#
# file(GLOB CONFIGURE_DEPENDS) would notice as much, but answers by configuring
# again, which runs `vcpkg install`: minutes, for a new C# file.

string(REPLACE "|" ";" DIRS "${DIRS}")
set(text "")
foreach(dir IN LISTS DIRS)
    file(GLOB_RECURSE files LIST_DIRECTORIES false RELATIVE "${ROOT}" "${ROOT}/${dir}/*")
    foreach(file IN LISTS files)
        # What an IDE writes beside the projects, and C++.
        if(file MATCHES "/(bin|obj)/|\\.user$|\\.cpp$")
            continue()
        endif()
        file(TIMESTAMP "${ROOT}/${file}" time "%s.%f" UTC)
        file(SIZE "${ROOT}/${file}" size)
        string(APPEND text "${file} ${time} ${size}\n")
    endforeach()
endforeach()

set(before "")
if(EXISTS "${OUT}")
    file(READ "${OUT}" before)
endif()
if(NOT text STREQUAL before)
    file(WRITE "${OUT}" "${text}")
endif()

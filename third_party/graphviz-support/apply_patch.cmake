# cmake -DSOURCE=<checkout> -DPATCH_DIR=<dir> -DPATCHES=a,b,... -P apply_patch.cmake
# Makes the checkout's files "pinned commit + <dir>/a.patch, b.patch, ... in this order"; does nothing if they
# already are. Patches may change the same code, so they are applied together in a scratch index, never one by one
# to the working tree. ("ignore = dirty" in .gitmodules hides the result from BitSimulator's git status)

find_package(Git REQUIRED)

# A Windows checkout may have CRLF
set(apply_options --ignore-whitespace --whitespace=nowarn)
string(REPLACE "," ";" patches "${PATCHES}")

execute_process(
    COMMAND ${GIT_EXECUTABLE} rev-parse --path-format=absolute --git-path bitsimulator-patches.index
    WORKING_DIRECTORY ${SOURCE}
    OUTPUT_VARIABLE index
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
set(git ${CMAKE_COMMAND} -E env GIT_INDEX_FILE=${index} ${GIT_EXECUTABLE})
file(REMOVE ${index})

execute_process(COMMAND ${git} read-tree HEAD WORKING_DIRECTORY ${SOURCE} COMMAND_ERROR_IS_FATAL ANY)
foreach(patch IN LISTS patches)
    execute_process(
        COMMAND ${git} apply --cached ${apply_options} ${PATCH_DIR}/${patch}.patch
        WORKING_DIRECTORY ${SOURCE}
        RESULT_VARIABLE failed
        ERROR_VARIABLE errors)
    if(failed)
        file(REMOVE ${index})
        message(FATAL_ERROR "Graphviz: could not apply ${patch}.patch after the ones before it in (${PATCHES}):\n"
                            "${errors}\nIs third_party/graphviz checked out at the commit the patches were made for?")
    endif()
endforeach()

execute_process(
    COMMAND ${git} diff --cached --name-only HEAD
    WORKING_DIRECTORY ${SOURCE}
    OUTPUT_VARIABLE paths
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE "\n" ";" paths "${paths}")

execute_process(COMMAND ${git} diff --quiet -- ${paths} WORKING_DIRECTORY ${SOURCE} RESULT_VARIABLE differs)
if(differs)
    execute_process(COMMAND ${git} checkout-index -f -- ${paths} WORKING_DIRECTORY ${SOURCE} COMMAND_ERROR_IS_FATAL ANY)
    message(STATUS "Graphviz: applied ${PATCHES}")
else()
    message(STATUS "Graphviz: ${PATCHES} already applied")
endif()
file(REMOVE ${index})

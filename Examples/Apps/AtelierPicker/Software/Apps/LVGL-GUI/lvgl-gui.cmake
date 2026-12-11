# The picker draws the real faces, so it builds the clockface's face code and assets in place
# rather than copying them.
set(ATELIER_GUI ${CMAKE_CURRENT_LIST_DIR}/../../../../Atelier/Software/Apps/LVGL-GUI)
set(ATELIER_LIBS ${CMAKE_CURRENT_LIST_DIR}/../../../../Atelier/Software/Libs/Header)

file(GLOB_RECURSE GUI_APP_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_LIST_DIR}/gui/src/*.cpp
    ${CMAKE_CURRENT_LIST_DIR}/assets/images/*.cpp
    ${ATELIER_GUI}/gui/src/faces/*.cpp
    ${ATELIER_GUI}/assets/images/*.cpp
)
list(APPEND GUI_APP_SOURCES ${ATELIER_GUI}/gui/src/screens/MainScreen.cpp)

set(GUI_APP_INCLUDE_DIRS
    ${CMAKE_CURRENT_LIST_DIR}/gui/include
    ${ATELIER_GUI}/gui/include
    ${ATELIER_LIBS}
)

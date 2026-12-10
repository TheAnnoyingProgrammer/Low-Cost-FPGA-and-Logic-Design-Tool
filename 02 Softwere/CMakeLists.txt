cmake_minimum_required(VERSION 3.16)

project(BuddyBoard_v1 VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_USE_RESPONSE_FILE_FOR_OBJECTS ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)

set(PROJECT_SOURCES
    01_FrontEnd/main.cpp
    01_FrontEnd/00_MainWindow/mainwindow.cpp
    01_FrontEnd/00_MainWindow/mainwindow.h
    01_FrontEnd/00_MainWindow/01_Workspace.h
    01_FrontEnd/00_MainWindow/01_Workspace.cpp
    01_FrontEnd/01_MenuBar/00_MenuBar.cpp
    01_FrontEnd/01_MenuBar/00_MenuBar.h
    01_FrontEnd/01_MenuBar/01_File.cpp
    01_FrontEnd/01_MenuBar/02_Edit.cpp
    01_FrontEnd/01_MenuBar/03_Tools.cpp
    01_FrontEnd/01_MenuBar/04_Help.cpp
    01_FrontEnd/02_Canvas/00_Canvas.h
    01_FrontEnd/02_Canvas/00_Canvas.cpp
    01_FrontEnd/02_Canvas/01_GateItem.h
    01_FrontEnd/02_Canvas/01_GateItem.cpp
    01_FrontEnd/02_Canvas/02_WireItem.h
    01_FrontEnd/02_Canvas/02_WireItem.cpp
    01_FrontEnd/02_Canvas/03_PortItem.h
    01_FrontEnd/02_Canvas/03_PortItem.cpp
    01_FrontEnd/02_Canvas/04_StateItem.h
    01_FrontEnd/02_Canvas/04_StateItem.cpp
    01_FrontEnd/02_Canvas/05_TransitionItem.h
    01_FrontEnd/02_Canvas/05_TransitionItem.cpp
    01_FrontEnd/02_Canvas/06_StateDialogs.h
    01_FrontEnd/02_Canvas/06_StateDialogs.cpp
    01_FrontEnd/02_Canvas/07_PeripheralItem.h
    01_FrontEnd/02_Canvas/07_PeripheralItem.cpp
    01_FrontEnd/02_Canvas/08_SignalDialog.h
    01_FrontEnd/02_Canvas/08_SignalDialog.cpp
    01_FrontEnd/03_ComponentBar/00_ComponentBar.h
    01_FrontEnd/03_ComponentBar/00_ComponentBar.cpp
    02_BackEnd/01_VerilogProcessing/00_Pipeline.h
    02_BackEnd/01_VerilogProcessing/00_Pipeline.cpp
    01_FrontEnd/04_PipelineBar/00_PipelineBar.h
    01_FrontEnd/04_PipelineBar/00_PipelineBar.cpp
    01_FrontEnd/04_PipelineBar/01_StageProgressBar.h
    01_FrontEnd/04_PipelineBar/01_StageProgressBar.cpp
    01_FrontEnd/05_SimulationBar/00_SimulationBar.h
    01_FrontEnd/05_SimulationBar/00_SimulationBar.cpp
    01_FrontEnd/09_Icons/00_Icons.qrc
    02_BackEnd/00_ClassStructures/00_Project.h
    02_BackEnd/00_ClassStructures/00_Project.cpp
    02_BackEnd/00_ClassStructures/01_Library.h
    02_BackEnd/00_ClassStructures/01_Library.cpp
    02_BackEnd/00_ClassStructures/02_Definition.h
    02_BackEnd/00_ClassStructures/02_Definition.cpp
    02_BackEnd/00_ClassStructures/03_Instance.h
    02_BackEnd/00_ClassStructures/03_Instance.cpp
    02_BackEnd/00_ClassStructures/04_Wire.h
    02_BackEnd/00_ClassStructures/04_Wire.cpp
    02_BackEnd/00_ClassStructures/05_Support.h
    02_BackEnd/00_ClassStructures/05_Support.cpp
    02_BackEnd/00_ClassStructures/06_Node.h
    02_BackEnd/00_ClassStructures/06_Node.cpp
    02_BackEnd/00_ClassStructures/07_StateMachine.h
    02_BackEnd/00_ClassStructures/07_StateMachine.cpp
    02_BackEnd/00_ClassStructures/08_Peripheral.h
    02_BackEnd/00_ClassStructures/08_Peripheral.cpp
    02_BackEnd/02_Simulation/00_Simulator.h
    02_BackEnd/02_Simulation/00_Simulator.cpp
    02_BackEnd/04_JSONStructure/json.hpp
    02_BackEnd/04_JSONStructure/00_JsonConvert.h
    02_BackEnd/04_JSONStructure/00_JsonConvert.cpp
    02_BackEnd/04_JSONStructure/01_JsonFile.h
    02_BackEnd/04_JSONStructure/01_JsonFile.cpp
    02_BackEnd/04_JSONStructure/02_LibraryFile.h
    02_BackEnd/04_JSONStructure/02_LibraryFile.cpp
    02_BackEnd/04_JSONStructure/03_ProjectFile.h
    02_BackEnd/04_JSONStructure/03_ProjectFile.cpp
)

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(BuddyBoard_v1
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
    )
else()
    if(ANDROID)
        add_library(BuddyBoard_v1 SHARED
            ${PROJECT_SOURCES}
        )
    else()
        add_executable(BuddyBoard_v1
            ${PROJECT_SOURCES}
        )
    endif()
endif()

target_include_directories(BuddyBoard_v1 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(BuddyBoard_v1 PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)

if(${QT_VERSION} VERSION_LESS 6.1.0)
    set(BUNDLE_ID_OPTION MACOSX_BUNDLE_GUI_IDENTIFIER com.example.BuddyBoard_v1)
endif()

set_target_properties(BuddyBoard_v1 PROPERTIES
    ${BUNDLE_ID_OPTION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

include(GNUInstallDirs)
install(TARGETS BuddyBoard_v1
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(BuddyBoard_v1)
endif()
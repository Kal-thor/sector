if(BUILD_TESTING)
   add_definitions(-DBUILD_TESTING)
endif(BUILD_TESTING)

ecm_add_qml_module(sectorfolderplugin URI local.sector.folder GENERATE_PLUGIN_SOURCE DEPENDENCIES "QtCore" "QtQuick" "org.kde.plasma.core")

target_sources(sectorfolderplugin PRIVATE
    ${CMAKE_SOURCE_DIR}/src/assignmentbridge.cpp
    ${CMAKE_SOURCE_DIR}/src/assignmentbridge.h
    applauncher.cpp
    desktopschemehelper.cpp
    directorypicker.cpp
    foldermodel.cpp
    itemviewadapter.cpp
    labelgenerator.cpp
    menuhelper.cpp
    mimetypesmodel.cpp
    placesmodel.cpp
    positioner.cpp
    previewpluginsmodel.cpp
    subdialog.cpp
    viewpropertiesmenu.cpp
    wheelinterceptor.cpp
    shortcut.cpp
    screenmapper.cpp
    removeaction.cpp
    eventgenerator.cpp
    types.h
)

target_include_directories(sectorfolderplugin PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(sectorfolderplugin PUBLIC
                      Qt::DBus
                      Qt::Core
                      Qt::Qml
                      Qt::Quick
                      Plasma::Activities
                      KF6::CoreAddons
                      KF6::KIOCore
                      KF6::KIOWidgets
                      KF6::KIOFileWidgets
                      KF6::I18n
                      Plasma::PlasmaQuick
                      KF6::ConfigGui
                      KF6::Notifications
                      KF6::XmlGui)

ecm_qt_declare_logging_category(sectorfolderplugin
    HEADER debug.h
    IDENTIFIER FOLDER
    CATEGORY_NAME org.kde.plasma.folder
)

ecm_finalize_qml_module(sectorfolderplugin)

if(BUILD_TESTING)
    add_subdirectory(autotests)
endif(BUILD_TESTING)
